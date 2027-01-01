// ============================================================================
//  蛇蛇大作战 · Snake Battle —— 基于 aino 0.5.8 + endfield-theme
//
//  玩法：像《贪吃蛇大作战》一样的自由转向贪吃蛇 —— 吃光点变长，按住加速
//        消耗长度，头撞到别人身体或边界就出局；六种模式 + 整套道具系统；
//        支持离线（AI 蛇）与局域网创建/加入房间联机（TCP，房主权威模拟）；
//        桌面（鼠标 + 键盘）与 Android 手机（触屏摇杆 + 按钮）共用同一份逻辑。
//
//  构建（Windows）：python build.py            -> SnakeBattle.exe（GUI 无控制台）
//                   python build.py --console  -> 调试版，保留控制台
//  构建（Android）：python android/build_apk.py
//  自检：          SnakeBattle.exe --selftest  （无窗口回环自检：模拟 + 联机 + 六种模式）
// ============================================================================
#define AINO_IMPLEMENTATION
#include "endfield-theme.hpp"
#include "game.hpp"
#include "net.hpp"

#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstdio>
#include <cstdarg>
#include <cstdlib>
#include <cstring>
#include <ctime>
#include <memory>
#include <string>
#include <thread>
#include <vector>

using namespace aino;
namespace ef = aino::endfield;
namespace sn = snake;

namespace {

// ---------------------------------------------------------------------------
//  基础工具
// ---------------------------------------------------------------------------
uint64_t HID(const char* s) { return ef::detail::hash_id(s); }

uint64_t now_ms() {
#ifdef _WIN32
    return (uint64_t)::GetTickCount64();
#else
    return (uint64_t)std::chrono::duration_cast<std::chrono::milliseconds>(
        std::chrono::steady_clock::now().time_since_epoch()).count();
#endif
}

void sleep_ms(int ms) {
#ifdef _WIN32
    ::Sleep((DWORD)ms);
#else
    std::this_thread::sleep_for(std::chrono::milliseconds(ms));
#endif
}

// 调试跟踪：设置环境变量 SNAKE_TRACE=<文件路径> 时把关键事件写入文件（正常使用不产生文件）
void trace(const char* fmt, ...) {
    static FILE* fp = []() -> FILE* {
        const char* pth = std::getenv("SNAKE_TRACE");
        if (!pth || !*pth) return nullptr;
        return std::fopen(pth, "a");
    }();
    if (!fp) return;
    va_list ap;
    va_start(ap, fmt);
    std::vfprintf(fp, fmt, ap);
    va_end(ap);
    std::fputc('\n', fp);
    std::fflush(fp);
}

constexpr float kWinW = 1200.0f, kWinH = 780.0f;
constexpr int   kMaxAi = 40;      ///< AI 蛇数量上限
constexpr int   kMaxPeers = 8;    ///< 局域网联机人数上限
constexpr float kAiDefault = 24.0f;
constexpr float kTouchW = 900.0f, kTouchH = 420.0f;   ///< 桌面预览触屏布局时的窗口尺寸

Color snake_color(int idx) {
    const int n = sn::kColorCount;
    idx = ((idx % n) + n) % n;
    return Color::hex(sn::kColorHex[idx]);
}

Color team_color(int t) {
    t = ((t % 3) + 3) % 3;
    return Color::hex(sn::kTeamHex[t]);
}

Color fade(Color c, float a01) { return ef::detail::alpha(c, ef::detail::clamp01(a01)); }

const char* difficulty_label(sn::Difficulty d) {
    switch (d) {
        case sn::Difficulty::Easy: return "简单";
        case sn::Difficulty::Hard: return "困难";
        default: return "普通";
    }
}

const char* team_name(int t) {
    switch (((t % 3) + 3) % 3) {
        case 0: return "红队";
        case 1: return "黄队";
        default: return "蓝队";
    }
}

std::string fmt_time(float sec) {
    int s = (int)std::ceil(std::max(0.0f, sec));
    char buf[16];
    std::snprintf(buf, sizeof(buf), "%02d:%02d", s / 60, s % 60);
    return buf;
}

std::string trim_copy(const std::string& s) {
    size_t a = 0, b = s.size();
    while (a < b && (unsigned char)s[a] <= ' ') ++a;
    while (b > a && (unsigned char)s[b - 1] <= ' ') --b;
    return s.substr(a, b - a);
}

/** @brief 清洗昵称：去控制字符、限制 24 字节、空则回退 PLAYER。 */
std::string clean_name(const std::string& raw) {
    std::string s;
    for (unsigned char ch : raw) {
        if (ch < 32 || ch == 127) continue;
        s.push_back((char)ch);
    }
    s = trim_copy(s);
    if (s.size() > 24) {
        size_t cut = 24;
        while (cut > 0 && ((unsigned char)s[cut] & 0xC0) == 0x80) --cut;   // 不切断 UTF-8 序列
        s.resize(cut);
    }
    if (s.empty()) s = "PLAYER";
    return s;
}

// ---------------------------------------------------------------------------
//  小控件：难度 / 模式选择 / 数量步进 / 配色 / 标签
// ---------------------------------------------------------------------------
bool difficulty_selector(Ui& ui, uint64_t id_base, const Rect& box, sn::Difficulty* cur,
                         const ef::Palette& p, float gap = 6.0f, float font_size = 13.5f) {
    (void)p;
    const float w_ = (box.w - gap * 2.0f) / 3.0f;
    bool changed = false;
    for (int i = 0; i < 3; ++i) {
        const sn::Difficulty d = (sn::Difficulty)i;
        const bool on = *cur == d;
        const Rect r(box.x + i * (w_ + gap), box.y, w_, box.h);
        if (ef::button(ui, id_base + (uint64_t)i, difficulty_label(d), r,
                       on ? ef::ButtonVariant::Action : ef::ButtonVariant::Control, false, font_size)) {
            if (!on) { *cur = d; changed = true; }
        }
    }
    return changed;
}

bool mode_selector(Ui& ui, uint64_t id_base, const Rect& box, sn::Mode* cur,
                   const ef::Palette& p, float gap = 6.0f, float font_size = 13.5f) {
    (void)p;
    const int n = 6;
    const float w_ = (box.w - gap * (n - 1)) / (float)n;
    bool changed = false;
    for (int i = 0; i < n; ++i) {
        const sn::Mode m = (sn::Mode)i;
        const bool on = *cur == m;
        const Rect r(box.x + i * (w_ + gap), box.y, w_, box.h);
        if (ef::button(ui, id_base + (uint64_t)i, sn::mode_short(m), r,
                       on ? ef::ButtonVariant::Action : ef::ButtonVariant::Control, false, font_size)) {
            if (!on) { *cur = m; changed = true; }
        }
    }
    return changed;
}

/** @brief 「− 数值 +」步进器。 */
bool stepper(Ui& ui, uint64_t id, int* v, int lo, int hi, const Rect& box, float font = 15.0f) {
    bool ch = false;
    const float bw = box.h;
    if (ef::button(ui, id, "-", Rect(box.x, box.y, bw, box.h), ef::ButtonVariant::Control, *v <= lo, font)) {
        *v = std::max(lo, *v - 1);
        ch = true;
    }
    const Rect mid(box.x + bw + 4, box.y, box.w - 2.0f * bw - 8.0f, box.h);
    Style st;
    st.font_size = font + 1.0f;
    st.font_weight = 700;
    st.align = Align::Center;
    st.valign = VAlign::Middle;
    ui.draw_text(std::to_string(*v), mid, ui.theme().label, st);
    if (ef::button(ui, id + 1000, "+", Rect(box.right() - bw, box.y, bw, box.h), ef::ButtonVariant::Control, *v >= hi, font)) {
        *v = std::min(hi, *v + 1);
        ch = true;
    }
    return ch;
}

/** @brief 蛇皮配色选择：8 个色块。 */
bool color_swatches(Ui& ui, uint64_t id, const Rect& box, int* cur, const ef::Palette& p) {
    (void)id;
    const float s = box.h;
    const float gap = 5.0f;
    bool ch = false;
    for (int i = 0; i < sn::kColorCount; ++i) {
        const Rect r(box.x + i * (s + gap), box.y, s, s);
        const bool on = *cur == i;
        const ef::Press ps = ef::press_state(ui, r, true);
        if (ps.hovered) ui.set_cursor(Cursor::Hand);
        ui.fill_rect(r.inset(-2.0f), on ? p.ink : p.line, s * 0.5f + 2.0f);
        ui.fill_rect(r, snake_color(i), s * 0.5f);
        if (on) ui.fill_circle(r.cx(), r.cy(), s * 0.22f, p.surface);   // 选中标记：中心小孔
        if (ps.clicked && !on) { *cur = i; ch = true; }
    }
    return ch;
}

void chip(Ui& ui, const Rect& r, const std::string& text, Color bg, Color fg, float font = 10.5f) {
    ui.fill_rect(r, bg, 3.0f);
    Style st;
    st.font_size = font;
    st.font_weight = 700;
    st.align = Align::Center;
    st.valign = VAlign::Middle;
    ui.draw_text(text, r, fg, st);
}

// ---------------------------------------------------------------------------
//  联机协议（房主 ⇄ 客户端）—— v2
//    C→H: HELLO(名字) / INPUT(方向 + 加速 + 动作位)
//    H→C: WELCOME(id, 颜色) / ROSTER(玩家与 AI 名单) / START(难度, 模式) / SNAPSHOT(全场状态)
// ---------------------------------------------------------------------------
enum : uint8_t {
    MSG_HELLO = 1,      // str name
    MSG_INPUT = 2,      // f32 dx, f32 dy, u8 boost, u8 action
    MSG_WELCOME = 10,   // u16 id, u8 color
    MSG_ROSTER = 11,    // u8 n; [u16 id, u8 color, u8 flags, str name]
    MSG_START = 12,     // u8 difficulty, u8 mode
    MSG_SNAPSHOT = 13,  // 见 build_snapshot()
};
enum : uint8_t { RF_HOST = 1, RF_BOT = 2 };
enum : uint8_t {
    SF_ALIVE = 1, SF_BOOST = 2, SF_BOT = 4, SF_SHIELD = 8,
    SF_INVULN = 16, SF_MAGNET = 32, SF_ROCKET = 64, SF_BOUNTY = 128,
};
enum : uint8_t { AF_MINION = 1, AF_OUT = 2, AF_MUSH = 4, AF_HELMET = 8 };

enum Screen { SCR_MENU = 0, SCR_HOST, SCR_JOIN, SCR_GAME };

struct RosterEntry {
    int id = 0;
    int color = 0;
    std::string name;
    bool is_host = false;
    bool is_bot = false;
};

struct Peer {
    std::unique_ptr<net::Conn> conn;
    int id = 0;          // 同时作为这条连接的蛇 id（1..99）
    int color = 0;
    std::string name;
    bool ready = false;  // 已收到 HELLO
    sn::V2 dir{1.0f, 0.0f};
    bool boost = false;
    uint8_t action = 0;
};

/** @brief 客户端本地的平滑视图节点：快照给目标值，每帧插值蛇头并用自己的轨迹重建身体。 */
struct ViewSnake {
    int id = 0;
    int color = 0;
    uint8_t flags = 0, aux = 0, team = 0;
    float radius = 10.0f, length = 0.0f, score = 0.0f;
    int kills = 0;
    int hearts = 1, shield_held = 0, revives = 0, missiles = 0, helmets = 0, coins = 0;
    sn::V2 cur_pos, tgt_pos;
    float cur_angle = 0.0f, tgt_angle = 0.0f;
    std::deque<sn::V2> trail;      ///< 插值后的蛇头轨迹（与权威模拟同一套重建算法）
    std::vector<sn::V2> body;      ///< 由轨迹重建出来的身体节点
    bool was_alive = false;
    bool has = false;
};

struct FeedLine {
    std::string text;
    float t = 0.0f;
    int kind = 0;   // 0 普通 1 好事件 2 我受伤 / 阵亡
};

struct Particle {
    sn::V2 p, v;
    float life = 0.0f, max = 1.0f, r = 3.0f;
    Color c;
};

/** @brief 渲染统一用的蛇描述（离线/房主来自 World，客户端来自平滑视图）。 */
struct FrameSnake {
    int id = 0, color = 0;
    uint8_t flags = 0, aux = 0, team = 0;
    bool alive = false, boosting = false, bot = false;
    sn::V2 head;
    float angle = 0.0f, radius = 10.0f, length = 0.0f, score = 0.0f, invuln = 0.0f;
    int kills = 0;
    int hearts = 1, shield_held = 0, revives = 0, missiles = 0, helmets = 0, coins = 0;
    const std::vector<sn::V2>* body = nullptr;
};

struct App {
    Window* win = nullptr;
    bool dark = true;
    int screen = SCR_MENU;
    bool touch = false;            ///< 触屏模式（Android / 桌面预览）

    std::string name = "ENDFIELD-08";
    std::string addr = "127.0.0.1:47610";
    float ai_slider = kAiDefault;
    sn::Difficulty difficulty = sn::Difficulty::Normal;
    sn::Mode mode = sn::Mode::Endless;
    int color_pick = 0;
    std::string status;
    float status_t = 0.0f;

    // ---- 联机 ----
    bool online = false;
    bool is_host = false;
    net::Server server;
    net::Client client;
    std::vector<Peer> peers;
    int next_peer_id = 1;
    bool hello_sent = false;
    std::vector<RosterEntry> roster;
    bool roster_dirty = false;
    std::vector<sn::Event> snap_events;
    std::vector<std::string> snap_news;
    float snap_timer = 0.0f;
    float send_timer = 0.0f;

    // ---- 游戏 ----
    sn::World world;
    int local_id = 0;
    float cam_x = 0.0f, cam_y = 0.0f, cam_zoom = 0.8f;
    bool cam_init = false;
    std::vector<FeedLine> feed;
    std::vector<Particle> parts;
    float part_timer = 0.0f;
    std::string last_killer;
    bool last_killer_wall = false;

    // ---- 输入（触屏 + 桌面共用）----
    sn::V2 last_dir{1.0f, 0.0f};
    bool touch_boost = false;
    /// 每根手指各用一个浮动虚拟摇杆：按下点为圆心，拖动向量决定蛇的朝向（天然支持多指）
    struct SteerFinger {
        bool active = false;
        sn::V2 anchor;
    };
    SteerFinger steer[4];
    uint8_t pending_action = 0;

    // ---- 客户端视图 ----
    std::vector<ViewSnake> view;
    std::vector<sn::Food> view_foods;
    std::vector<sn::Item> view_items;
    std::vector<sn::Missile> view_missiles;
    bool have_snap = false;
    bool view_finished = false;
    int view_mode = 0;
    float view_time_left = 0.0f, view_time_limit = 0.0f;
    float view_zone[4] = {0.0f, 0.0f, 0.0f, 0.0f};
    int view_winner_id = -1, view_winner_team = -1;
    float view_team_score[3] = {0.0f, 0.0f, 0.0f};

    bool is_client() const { return online && !is_host; }
    int port() const { return (int)server.port(); }
};

void set_status(App& app, const std::string& msg, float t = 6.0f) {
    app.status = msg;
    app.status_t = t;
}

std::string roster_name(const App& app, int id) {
    for (const auto& e : app.roster) if (e.id == id) return e.name;
    return "???";
}

// ---- 当前对局信息（离线 / 房主读 world，客户端读快照）----
sn::Mode cur_mode(const App& app) { return app.is_client() ? (sn::Mode)app.view_mode : app.world.mode; }
bool cur_finished(const App& app) { return app.is_client() ? app.view_finished : app.world.finished; }
float cur_time_left(const App& app) { return app.is_client() ? app.view_time_left : app.world.time_left; }
float cur_time_limit(const App& app) { return app.is_client() ? app.view_time_limit : app.world.time_limit; }
int cur_winner(const App& app) { return app.is_client() ? app.view_winner_id : app.world.winner_id; }
int cur_winner_team(const App& app) { return app.is_client() ? app.view_winner_team : app.world.winner_team; }
float cur_team_score(const App& app, int t) { return app.is_client() ? app.view_team_score[t] : app.world.team_score[t]; }
const std::vector<sn::Item>& cur_items(const App& app) { return app.is_client() ? app.view_items : app.world.items; }
const std::vector<sn::Missile>& cur_missiles(const App& app) { return app.is_client() ? app.view_missiles : app.world.missiles; }
void cur_zone(const App& app, float& x, float& y, float& w, float& h) {
    if (app.is_client()) {
        x = app.view_zone[0]; y = app.view_zone[1]; w = app.view_zone[2]; h = app.view_zone[3];
    } else {
        x = app.world.zx; y = app.world.zy; w = app.world.zw; h = app.world.zh;
    }
}

// ---------------------------------------------------------------------------
//  名单 / 房间流程
// ---------------------------------------------------------------------------
const char* kBotNames[40] = {
    "天使信使", "企鹅物流", "巡查终端", "协议核心", "帝江号", "灰烬小队", "终端-07", "终端-12",
    "测绘无人机", "信号中继", "O.M.V.-03", "回收小组", "龙门近卫", "罗德岛-04", "黑钢-11", "莱茵生命",
    "企鹅-09", "喀兰贸易", "深海猎人", "白面鸮-2", "夜莺-06", "星熊-07", "能天使-3", "德克萨斯",
    "拉普兰德", "银灰-01", "塞雷娅", "伊芙利特", "赫默-05", "麦哲伦", "斯卡蒂", "幽灵鲨-9",
    "w-终端", "阿米娅-1", "凯尔希", "陈-02", "煌-08", "迷迭香", "泥岩-04", "山-05",
};

void send_roster_to_peers(App& app) {
    net::Writer w;
    w.u8((uint8_t)std::min<size_t>(app.roster.size(), 255));
    for (const auto& e : app.roster) {
        w.u16((uint16_t)e.id);
        w.u8((uint8_t)e.color);
        w.u8((uint8_t)((e.is_host ? RF_HOST : 0) | (e.is_bot ? RF_BOT : 0)));
        w.str(e.name);
    }
    for (auto& pr : app.peers)
        if (pr.ready && pr.conn && !pr.conn->dead) pr.conn->queue(MSG_ROSTER, w.b);
}

void build_lobby_roster(App& app) {
    app.roster.clear();
    app.roster.push_back(RosterEntry{0, app.color_pick, clean_name(app.name), true, false});
    for (const auto& pr : app.peers)
        if (pr.ready) app.roster.push_back(RosterEntry{pr.id, pr.color, pr.name, false, false});
    app.roster_dirty = false;
    send_roster_to_peers(app);
}

void build_world_roster(App& app) {
    app.roster.clear();
    for (const auto& s : app.world.snakes)
        app.roster.push_back(RosterEntry{s.id, s.color, s.name, s.id == 0, s.kind == sn::Kind::Bot});
}

void parse_roster(App& app, const std::string& data) {
    net::Reader r(data.data(), data.size());
    app.roster.clear();
    const uint8_t n = r.u8();
    for (int i = 0; i < (int)n && r.ok(); ++i) {
        RosterEntry e;
        e.id = r.u16();
        e.color = r.u8();
        const uint8_t fl = r.u8();
        e.name = r.str();
        e.is_host = (fl & RF_HOST) != 0;
        e.is_bot = (fl & RF_BOT) != 0;
        app.roster.push_back(e);
    }
}

/** @brief 清空触屏输入状态（返回菜单 / 开局时调用）：松开加速开关与所有摇杆手指。 */
void reset_touch_state(App& app) {
    app.touch_boost = false;
    for (auto& sf : app.steer) sf.active = false;
}

void leave_to_menu(App& app, const std::string& msg = std::string()) {
    if (app.is_host) app.server.stop();
    if (app.online && !app.is_host) app.client.stop();
    for (auto& pr : app.peers) if (pr.conn) pr.conn->release();
    app.peers.clear();
    app.roster.clear();
    app.online = false;
    app.is_host = false;
    app.hello_sent = false;
    app.view.clear();
    app.view_foods.clear();
    app.view_items.clear();
    app.view_missiles.clear();
    app.have_snap = false;
    app.screen = SCR_MENU;
    reset_touch_state(app);
    app.pending_action = 0;
    if (!msg.empty()) set_status(app, msg, 5.0f);
}

int ai_count_for(const App& app, sn::Mode m) {
    int ai = std::clamp((int)std::lround(app.ai_slider), 0, kMaxAi);
    if (m == sn::Mode::Escape) ai = std::min(ai, 19);   // 太空逃亡最多 20 人
    return ai;
}

/** @brief 离线模式：1 条玩家蛇 + N 条 AI 蛇。 */
void start_offline(App& app) {
    const sn::Mode m = app.mode;
    app.world = sn::World();
    app.world.seed((uint32_t)now_ms() ^ 0x51ED270Bu);
    app.world.set_mode(m);
    app.world.set_difficulty(app.difficulty);
    app.world.snakes.clear();
    app.world.foods.clear();
    app.world.events.clear();
    app.online = false;
    app.is_host = false;
    app.local_id = 0;
    app.world.add_snake(0, clean_name(app.name), app.color_pick, sn::Kind::Player, 0);
    const int ai = ai_count_for(app, m);
    int seq = 1;
    for (int i = 0; i < ai; ++i) {
        const int team = (m == sn::Mode::Teams) ? (seq++ % 3) : 0;
        app.world.add_snake(100 + i, kBotNames[i % 40], 1 + ((i + app.color_pick) % 7), sn::Kind::Bot, team);
    }
    app.world.reset_food();
    build_world_roster(app);
    app.screen = SCR_GAME;
    app.feed.clear();
    app.parts.clear();
    app.cam_init = false;
    app.last_killer.clear();
    app.last_killer_wall = false;
    reset_touch_state(app);
    app.pending_action = 0;
    app.last_dir = sn::V2(1.0f, 0.0f);
    trace("[game] offline mode=%d ai=%d", (int)m, ai);
}

/** @brief 创建房间：绑定端口（默认 47610 起自动顺延最多 8 个端口），进入大厅。 */
void start_host(App& app) {
    const uint16_t base_port = 47610;
    bool ok = false;
    std::string err;
    for (int i = 0; i < 8 && !ok; ++i) {
        ok = app.server.start((uint16_t)(base_port + i), &err);
    }
    if (!ok) {
        set_status(app, "无法监听端口（47610-47617 均被占用）：" + err);
        return;
    }
    for (auto& pr : app.peers) if (pr.conn) pr.conn->release();
    app.peers.clear();
    app.next_peer_id = 1;
    app.online = true;
    app.is_host = true;
    app.hello_sent = false;
    app.roster.clear();
    app.roster.push_back(RosterEntry{0, app.color_pick, clean_name(app.name), true, false});
    app.roster_dirty = false;
    app.status.clear();
    app.screen = SCR_HOST;
}

/** @brief 解析 "ip:port" 并发起非阻塞连接，进入加入房间界面。 */
void begin_join(App& app) {
    std::string a = trim_copy(app.addr);
    std::string ip = a;
    int port = 47610;
    const size_t colon = a.rfind(':');
    if (colon != std::string::npos) {
        ip = trim_copy(a.substr(0, colon));
        port = atoi(a.substr(colon + 1).c_str());
    }
    if (ip.empty()) ip = "127.0.0.1";
    if (port <= 0 || port > 65535) { set_status(app, "端口无效，示例：192.168.1.20:47610"); return; }
    std::string err;
    if (!app.client.begin(ip, (uint16_t)port, &err)) { set_status(app, err); return; }
    app.online = true;
    app.is_host = false;
    app.hello_sent = false;
    app.roster.clear();
    app.view.clear();
    app.view_foods.clear();
    app.view_items.clear();
    app.view_missiles.clear();
    app.have_snap = false;
    app.status.clear();
    app.local_id = -1;
    app.send_timer = 0.0f;
    app.screen = SCR_JOIN;
    trace("[cli] begin_join addr=%s", app.addr.c_str());
}

/** @brief 收到 START：清理视图并进入游戏（客户端）。 */
void start_client_game(App& app) {
    trace("[cli] start_client_game mode=%d", app.view_mode);
    app.view.clear();
    app.view_foods.clear();
    app.view_items.clear();
    app.view_missiles.clear();
    app.have_snap = false;
    app.feed.clear();
    app.parts.clear();
    app.cam_init = false;
    app.send_timer = 0.0f;
    app.last_killer.clear();
    app.last_killer_wall = false;
    reset_touch_state(app);
    app.pending_action = 0;
    app.last_dir = sn::V2(1.0f, 0.0f);
    app.screen = SCR_GAME;
}

/** @brief 房主开始游戏：建立世界（本机 + 已就绪远端玩家 + AI），广播名单与 START。 */
void host_start_game(App& app) {
    trace("[host] host_start_game peers=%d mode=%d", (int)app.peers.size(), (int)app.mode);
    const sn::Mode m = app.mode;
    app.world = sn::World();
    app.world.seed((uint32_t)now_ms() ^ 0x9E3779B9u);
    app.world.set_mode(m);
    app.world.set_difficulty(app.difficulty);
    app.world.snakes.clear();
    app.world.foods.clear();
    app.world.events.clear();
    app.local_id = 0;
    app.world.add_snake(0, clean_name(app.name), app.color_pick, sn::Kind::Player, 0);
    int peer_n = 0;
    int seq = 1;
    for (const auto& pr : app.peers) {
        if (!pr.ready) continue;
        const int team = (m == sn::Mode::Teams) ? (seq++ % 3) : 0;
        app.world.add_snake(pr.id, pr.name, pr.color, sn::Kind::Remote, team);
        ++peer_n;
    }
    const int ai = ai_count_for(app, m);
    for (int i = 0; i < ai; ++i) {
        const int team = (m == sn::Mode::Teams) ? (seq++ % 3) : 0;
        app.world.add_snake(100 + i, kBotNames[i % 40], 1 + ((peer_n + i + app.color_pick) % 7), sn::Kind::Bot, team);
    }
    app.world.reset_food();

    build_world_roster(app);
    send_roster_to_peers(app);
    {
        net::Writer w;
        w.u8((uint8_t)app.world.difficulty);
        w.u8((uint8_t)app.world.mode);
        for (auto& pr : app.peers)
            if (pr.ready && pr.conn && !pr.conn->dead) pr.conn->queue(MSG_START, w.b);
    }

    app.feed.clear();
    app.parts.clear();
    app.snap_events.clear();
    app.snap_news.clear();
    app.snap_timer = 0.0f;
    app.cam_init = false;
    app.last_killer.clear();
    app.last_killer_wall = false;
    reset_touch_state(app);
    app.pending_action = 0;
    app.last_dir = sn::V2(1.0f, 0.0f);
    app.screen = SCR_GAME;
}

// ---------------------------------------------------------------------------
//  房主网络轮询 / 客户端轮询
// ---------------------------------------------------------------------------
void host_net_poll(App& app) {
    // 1) 接受新连接
    for (auto& c : app.server.accept()) {
        trace("[host] accepted peer, peers=%d", (int)app.peers.size() + 1);
        if ((int)app.peers.size() >= kMaxPeers) { c->queue(MSG_WELCOME); c->release(); continue; }
        Peer p;
        p.conn = std::move(c);
        p.id = app.next_peer_id++;
        p.color = 1 + ((p.id - 1) % 7);
        app.peers.push_back(std::move(p));
    }

    // 2) 读取消息
    std::vector<net::Frame> frames;
    for (auto& pr : app.peers) {
        if (!pr.conn || pr.conn->dead) continue;
        frames.clear();
        pr.conn->pump(frames);
        for (const auto& f : frames) {
            if (f.type == MSG_HELLO && !pr.ready) {
                net::Reader r(f.data.data(), f.data.size());
                std::string nm = clean_name(r.str());
                pr.name = nm.empty() ? ("PLAYER-" + std::to_string(pr.id)) : nm;
                pr.ready = true;
                net::Writer w;
                w.u16((uint16_t)pr.id);
                w.u8((uint8_t)pr.color);
                pr.conn->queue(MSG_WELCOME, w.b);
                trace("[host] hello id=%d name=%s", pr.id, pr.name.c_str());
                app.roster_dirty = true;
            } else if (f.type == MSG_INPUT) {
                net::Reader r(f.data.data(), f.data.size());
                const float dx = r.f32(), dy = r.f32();
                const uint8_t b = r.u8();
                const uint8_t act = r.u8();
                if (r.ok()) { pr.dir = sn::V2(dx, dy); pr.boost = b != 0; pr.action |= act; }
            }
        }
    }

    // 3) 清理断线
    bool changed = false;
    for (size_t i = 0; i < app.peers.size();) {
        if (!app.peers[i].conn || app.peers[i].conn->dead) {
            const int pid = app.peers[i].id;
            app.peers.erase(app.peers.begin() + (std::ptrdiff_t)i);
            changed = true;
            if (app.screen == SCR_GAME) {
                if (sn::Snake* s = app.world.find(pid)) {
                    s->kind = sn::Kind::Bot;
                    s->name += "(AI)";
                    app.roster_dirty = true;
                }
            }
        } else {
            ++i;
        }
    }

    // 4) 同步名单
    if (app.screen != SCR_GAME) {
        if (changed || app.roster_dirty) build_lobby_roster(app);
    } else if (changed || app.roster_dirty) {
        build_world_roster(app);
        app.roster_dirty = false;
        send_roster_to_peers(app);
    }
}

// 前向声明：客户端轮询里收到快照时调用
void apply_snapshot(App& app, const std::string& data);

void client_pump(App& app) {
    const net::Client::State st = app.client.poll_state();
    static int last_st = -1;
    if ((int)st != last_st) { trace("[cli] poll state=%d screen=%d", (int)st, app.screen); last_st = (int)st; }
    if (st == net::Client::State::Failed) {
        trace("[cli] FAILED");
        leave_to_menu(app, "无法连接到房主：对方未开房或地址错误");
        return;
    }
    if (st != net::Client::State::Connected) return;

    net::Conn& c = app.client.conn();
    if (!app.hello_sent) {
        net::Writer w;
        w.str(clean_name(app.name));
        c.queue(MSG_HELLO, w.b);
        app.hello_sent = true;
    }
    std::vector<net::Frame> frames;
    c.pump(frames);
    for (const auto& f : frames) {
        if (f.type == MSG_WELCOME) {
            net::Reader r(f.data.data(), f.data.size());
            app.local_id = r.u16();
            const int col = r.u8();
            app.color_pick = col;   // 房主分配的配色（房主自己用所选色）
            (void)col;
        } else if (f.type == MSG_ROSTER) {
            parse_roster(app, f.data);
        } else if (f.type == MSG_START) {
            if (app.screen == SCR_JOIN || app.screen == SCR_GAME) {
                if (!f.data.empty()) {
                    net::Reader r(f.data.data(), f.data.size());
                    const uint8_t dv = r.u8();
                    const uint8_t mv = r.u8();
                    if (r.ok() && dv <= (uint8_t)sn::Difficulty::Hard) app.difficulty = (sn::Difficulty)dv;
                    if (r.ok() && mv <= (uint8_t)sn::Mode::Challenge) { app.mode = (sn::Mode)mv; app.view_mode = mv; }
                }
                start_client_game(app);
            }
        } else if (f.type == MSG_SNAPSHOT) {
            if (app.screen == SCR_GAME) apply_snapshot(app, f.data);
        }
    }
    if (c.dead) leave_to_menu(app, "与房主的连接已断开");
}

// ---------------------------------------------------------------------------
//  快照编解码
// ---------------------------------------------------------------------------
inline uint8_t snake_flags(const sn::Snake& s) {
    return (uint8_t)((s.alive ? SF_ALIVE : 0) | (s.boosting ? SF_BOOST : 0) |
                     (s.kind == sn::Kind::Bot ? SF_BOT : 0) | (s.shield_t > 0.0f ? SF_SHIELD : 0) |
                     (s.invuln > 0.0f ? SF_INVULN : 0) | (s.magnet_t > 0.0f ? SF_MAGNET : 0) |
                     (s.rocket_t > 0.0f ? SF_ROCKET : 0) | (s.is_bounty ? SF_BOUNTY : 0));
}
inline uint8_t snake_aux(const sn::Snake& s) {
    return (uint8_t)((s.minion ? AF_MINION : 0) | (s.out ? AF_OUT : 0) | (s.mush_t > 0.0f ? AF_MUSH : 0) |
                     (s.helmets > 0 ? AF_HELMET : 0));
}

std::string build_snapshot(const App& app, const std::vector<sn::Event>& evs) {
    const sn::World& w = app.world;
    net::Writer wr;
    wr.u8((uint8_t)w.mode);
    wr.u8((uint8_t)(w.finished ? 1 : 0));
    wr.f32(w.time_left);
    wr.f32(w.time_limit);
    wr.f32(w.zx); wr.f32(w.zy); wr.f32(w.zw); wr.f32(w.zh);
    wr.u16((uint16_t)(w.winner_id < 0 ? 0xFFFF : w.winner_id));
    wr.u8((uint8_t)(w.winner_team < 0 ? 0xFF : w.winner_team));
    for (int t = 0; t < 3; ++t) wr.f32(w.team_score[t]);

    wr.u16((uint16_t)std::min<size_t>(w.snakes.size(), 65535));
    for (const auto& s : w.snakes) {
        wr.u16((uint16_t)s.id);
        wr.u8((uint8_t)s.color);
        wr.u8(snake_flags(s));
        wr.f32(s.pos.x); wr.f32(s.pos.y); wr.f32(s.angle); wr.f32(s.radius);
        wr.f32(s.length); wr.f32(s.score);
        wr.u16((uint16_t)std::min(s.kills, 65535));
        wr.u8((uint8_t)s.team);
        wr.u8((uint8_t)std::clamp(s.hearts, 0, 255));
        wr.u8((uint8_t)std::clamp(s.shield_held, 0, 255));
        wr.u8((uint8_t)std::clamp(s.revives, 0, 255));
        wr.u8((uint8_t)std::clamp(s.missiles, 0, 255));
        wr.u8((uint8_t)std::clamp(s.helmets, 0, 255));
        wr.u16((uint16_t)std::clamp(s.coins, 0, 65535));
        wr.u8(snake_aux(s));
        // 身体不再随快照下发：客户端用插值后的蛇头轨迹按同一算法重建
    }

    const auto& foods = w.foods;
    wr.u16((uint16_t)std::min<size_t>(foods.size(), 65535));
    for (const auto& f : foods) {
        wr.f32(f.p.x); wr.f32(f.p.y);
        wr.u16((uint16_t)std::clamp((int)std::lround(f.r * 10.0f), 0, 65535));
        wr.u8(f.color);
        wr.u8(f.kind);
    }

    const size_t item_n = std::min<size_t>(w.items.size(), 255);
    wr.u8((uint8_t)item_n);
    for (size_t i = 0; i < item_n; ++i) {
        const sn::Item& it = w.items[i];
        wr.u8((uint8_t)it.type);
        wr.f32(it.p.x); wr.f32(it.p.y); wr.f32(it.r);
        wr.f32(it.ttl); wr.f32(it.age);
        wr.u8(it.color);
    }

    const size_t mis_n = std::min<size_t>(w.missiles.size(), 255);
    wr.u8((uint8_t)mis_n);
    for (size_t i = 0; i < mis_n; ++i) {
        const sn::Missile& m = w.missiles[i];
        wr.u16((uint16_t)m.owner);
        wr.u8(m.color);
        wr.f32(m.p.x); wr.f32(m.p.y);
        wr.f32(m.dir.x); wr.f32(m.dir.y);
    }

    const size_t ev_n = std::min<size_t>(evs.size(), 12);
    wr.u8((uint8_t)ev_n);
    for (size_t i = 0; i < ev_n; ++i) {
        wr.u16((uint16_t)evs[i].victim);
        wr.u16((uint16_t)(evs[i].killer < 0 ? 0xFFFF : evs[i].killer));
        wr.u8(evs[i].kind);
        wr.u16(evs[i].value);
    }

    const size_t news_n = std::min<size_t>(app.snap_news.size(), 4);
    wr.u8((uint8_t)news_n);
    for (size_t i = 0; i < news_n; ++i) wr.str(app.snap_news[i].substr(0, 120));
    return wr.b;
}

// 战报（kill feed）
void push_feed(App& app, const std::string& text, int kind = 0, float t = 4.5f) {
    if (text.empty()) return;
    FeedLine fl;
    fl.text = text;
    fl.kind = kind;
    fl.t = t;
    app.feed.insert(app.feed.begin(), fl);
    if (app.feed.size() > 5) app.feed.resize(5);
}

void push_event(App& app, int victim, int killer, int local_id, uint8_t kind, uint16_t value) {
    const std::string vn = roster_name(app, victim);
    const std::string kn = killer >= 0 ? roster_name(app, killer) : std::string();
    switch (kind) {
        case sn::EV_REVIVE:
            push_feed(app, victim == local_id ? "你消耗复活卡，保留 50% 长度复活" : vn + " 用复活卡复活",
                      victim == local_id ? 1 : 0);
            break;
        case sn::EV_BOUNTY:
            if (killer == local_id) push_feed(app, "你击杀了盗宝蛇  +" + std::to_string(value) + " 欢乐币", 1);
            else push_feed(app, kn + " 击杀了盗宝蛇  +" + std::to_string(value) + " 欢乐币", 0);
            break;
        case sn::EV_MISSILE:
            if (victim == local_id) push_feed(app, "你被 " + kn + " 的导弹击中，失去 1 颗生命之心", 2);
            else if (killer == local_id) push_feed(app, "你的导弹命中 " + vn + "，打掉 1 颗生命之心", 1);
            else push_feed(app, kn + " 的导弹命中 " + vn, 0);
            break;
        case sn::EV_HEART:
            if (victim == local_id)
                push_feed(app, "你失去 1 颗生命之心（剩余 " + std::to_string(value) + "）", 2);
            else if (value > 0)
                push_feed(app, vn + " 失去 1 颗生命之心", 0);
            break;
        case sn::EV_ZONE:
            if (victim == local_id)
                push_feed(app, value > 0 ? "辐射区侵蚀：失去 1 颗生命之心" : "辐射区侵蚀：生命之心耗尽", 2);
            else if (value > 0)
                push_feed(app, vn + " 被辐射区侵蚀", 0);
            break;
        case sn::EV_CRATE:
            if (victim == local_id) push_feed(app, "你撞开神秘宝箱  +1000", 1);
            break;
        case sn::EV_SHIELD:
            if (victim == local_id) push_feed(app, "护盾 / 头盔挡下一次攻击", 1);
            break;
        case sn::EV_WALL:
            if (victim == local_id) {
                app.last_killer_wall = true;
                app.last_killer.clear();
                push_feed(app, "你撞上了战区边界", 2);
            } else if (killer < 0) {
                push_feed(app, vn + " 撞上了边界", 0);
            } else {
                push_feed(app, vn + " 被 " + kn + " 吞噬", 0);
            }
            break;
        default:
            if (victim == local_id) {
                if (killer < 0) {
                    app.last_killer_wall = true;
                    app.last_killer.clear();
                    push_feed(app, "你撞上了战区边界", 2);
                } else {
                    app.last_killer = kn;
                    app.last_killer_wall = false;
                    push_feed(app, "你被 " + kn + " 吞噬了", 2);
                }
            } else if (killer == local_id) {
                push_feed(app, "你吞噬了 " + vn, 1);
            } else if (killer < 0) {
                push_feed(app, vn + " 撞上了边界", 0);
            } else {
                push_feed(app, kn + " 吞噬了 " + vn, 0);
            }
            break;
    }
}

void apply_snapshot(App& app, const std::string& data) {
    net::Reader r(data.data(), data.size());
    app.view_mode = r.u8();
    app.view_finished = r.u8() != 0;
    app.view_time_left = r.f32();
    app.view_time_limit = r.f32();
    app.view_zone[0] = r.f32(); app.view_zone[1] = r.f32();
    app.view_zone[2] = r.f32(); app.view_zone[3] = r.f32();
    const uint16_t wid = r.u16();
    app.view_winner_id = (wid == 0xFFFF) ? -1 : (int)wid;
    const uint8_t wt = r.u8();
    app.view_winner_team = (wt == 0xFF) ? -1 : (int)wt;
    for (int t = 0; t < 3; ++t) app.view_team_score[t] = r.f32();
    if (!r.ok()) return;

    const uint16_t snake_n = r.u16();
    std::vector<int> seen;
    seen.reserve(snake_n);
    for (uint16_t i = 0; i < snake_n && r.ok(); ++i) {
        ViewSnake tmp;
        tmp.id = r.u16();
        tmp.color = r.u8();
        tmp.flags = r.u8();
        tmp.tgt_pos.x = r.f32(); tmp.tgt_pos.y = r.f32();
        tmp.tgt_angle = r.f32();
        tmp.radius = r.f32();
        tmp.length = r.f32();
        tmp.score = r.f32();
        tmp.kills = r.u16();
        tmp.team = r.u8();
        tmp.hearts = r.u8();
        tmp.shield_held = r.u8();
        tmp.revives = r.u8();
        tmp.missiles = r.u8();
        tmp.helmets = r.u8();
        tmp.coins = r.u16();
        tmp.aux = r.u8();
        if (!r.ok()) break;
        seen.push_back(tmp.id);

        const bool alive_now = (tmp.flags & SF_ALIVE) != 0;
        ViewSnake* dst = nullptr;
        for (auto& vs : app.view) if (vs.id == tmp.id) { dst = &vs; break; }
        if (!dst) {
            app.view.push_back(ViewSnake{});
            dst = &app.view.back();
            dst->id = tmp.id;
            dst->color = tmp.color;
            dst->flags = tmp.flags;
            dst->aux = tmp.aux;
            dst->team = tmp.team;
            dst->radius = tmp.radius;
            dst->length = tmp.length;
            dst->score = tmp.score;
            dst->kills = tmp.kills;
            dst->hearts = tmp.hearts;
            dst->shield_held = tmp.shield_held;
            dst->revives = tmp.revives;
            dst->missiles = tmp.missiles;
            dst->helmets = tmp.helmets;
            dst->coins = tmp.coins;
            dst->cur_pos = tmp.tgt_pos;
            dst->cur_angle = tmp.tgt_angle;
            dst->tgt_pos = tmp.tgt_pos;
            dst->tgt_angle = tmp.tgt_angle;
            dst->trail.clear();
            dst->body.clear();
            if (alive_now) dst->trail.push_back(tmp.tgt_pos);
            dst->was_alive = alive_now;
            dst->has = true;
        } else {
            const float jump = sn::dist(dst->cur_pos, tmp.tgt_pos);
            dst->color = tmp.color;
            dst->flags = tmp.flags;
            dst->aux = tmp.aux;
            dst->team = tmp.team;
            dst->radius = tmp.radius;
            dst->length = tmp.length;
            dst->score = tmp.score;
            dst->kills = tmp.kills;
            dst->hearts = tmp.hearts;
            dst->shield_held = tmp.shield_held;
            dst->revives = tmp.revives;
            dst->missiles = tmp.missiles;
            dst->helmets = tmp.helmets;
            dst->coins = tmp.coins;
            dst->tgt_pos = tmp.tgt_pos;
            dst->tgt_angle = tmp.tgt_angle;
            // 重生 / 瞬移：把视觉状态直接拉过去，避免拉出一条横跨场地的身体
            if (jump > 160.0f || (alive_now && !dst->was_alive)) {
                dst->cur_pos = tmp.tgt_pos;
                dst->cur_angle = tmp.tgt_angle;
                dst->trail.clear();
                dst->body.clear();
                if (alive_now) dst->trail.push_back(tmp.tgt_pos);
            }
            dst->was_alive = alive_now;
        }
    }
    // 移除本快照里不存在的蛇
    for (size_t i = 0; i < app.view.size();) {
        if (std::find(seen.begin(), seen.end(), app.view[i].id) == seen.end())
            app.view.erase(app.view.begin() + (std::ptrdiff_t)i);
        else
            ++i;
    }

    const uint16_t food_n = r.u16();
    app.view_foods.clear();
    app.view_foods.reserve(food_n);
    for (uint16_t i = 0; i < food_n && r.ok(); ++i) {
        sn::Food f;
        f.p.x = r.f32();
        f.p.y = r.f32();
        f.r = r.u16() / 10.0f;
        f.color = r.u8();
        f.kind = r.u8();
        app.view_foods.push_back(f);
    }

    const uint8_t item_n = r.u8();
    app.view_items.clear();
    app.view_items.reserve(item_n);
    for (int i = 0; i < (int)item_n && r.ok(); ++i) {
        sn::Item it;
        it.type = (sn::ItemType)r.u8();
        it.p.x = r.f32(); it.p.y = r.f32(); it.r = r.f32();
        it.ttl = r.f32(); it.age = r.f32();
        it.color = r.u8();
        app.view_items.push_back(it);
    }

    const uint8_t mis_n = r.u8();
    app.view_missiles.clear();
    app.view_missiles.reserve(mis_n);
    for (int i = 0; i < (int)mis_n && r.ok(); ++i) {
        sn::Missile m;
        m.owner = r.u16();
        m.color = r.u8();
        m.p.x = r.f32(); m.p.y = r.f32();
        m.dir.x = r.f32(); m.dir.y = r.f32();
        app.view_missiles.push_back(m);
    }

    const uint8_t ev_n = r.u8();
    for (int i = 0; i < (int)ev_n && r.ok(); ++i) {
        const int victim = r.u16();
        const uint16_t k = r.u16();
        const uint8_t kind = r.u8();
        const uint16_t val = r.u16();
        const int killer = (k == 0xFFFF) ? -1 : (int)k;
        push_event(app, victim, killer, app.local_id, kind, val);
    }
    const uint8_t news_n = r.u8();
    for (int i = 0; i < (int)news_n && r.ok(); ++i) {
        push_feed(app, r.str(), 0, 5.0f);
    }
    app.have_snap = true;
}

void smooth_view(App& app, float dt) {
    const float k = 1.0f - std::exp(-dt * 18.0f);
    for (auto& vs : app.view) {
        vs.cur_pos += (vs.tgt_pos - vs.cur_pos) * k;
        vs.cur_angle += sn::wrap_angle(vs.tgt_angle - vs.cur_angle) * k;
        if (!(vs.flags & SF_ALIVE)) {
            vs.trail.clear();
            vs.body.clear();
            vs.was_alive = false;
            continue;
        }
        if (vs.trail.empty() || sn::dist(vs.cur_pos, vs.trail.back()) >= sn::trail_step_for(vs.radius))
            vs.trail.push_back(vs.cur_pos);
        sn::rebuild_body_from_trail(vs.trail, vs.cur_pos, vs.radius, vs.length, vs.body);
        vs.was_alive = true;
    }
}

void send_client_input(App& app, sn::V2 dir, bool boost, uint8_t action) {
    if (app.client.state() != net::Client::State::Connected) return;
    net::Writer w;
    const sn::V2 d = sn::norm(dir);
    w.f32(d.x);
    w.f32(d.y);
    w.u8(boost ? 1 : 0);
    w.u8(action);
    app.client.conn().queue(MSG_INPUT, w.b);
}

void gather_snakes(const App& app, std::vector<FrameSnake>& out) {
    out.clear();
    if (app.is_client()) {
        out.reserve(app.view.size());
        for (const auto& vs : app.view) {
            FrameSnake f;
            f.id = vs.id;
            f.color = vs.color;
            f.flags = vs.flags;
            f.aux = vs.aux;
            f.team = vs.team;
            f.alive = (vs.flags & SF_ALIVE) != 0;
            f.boosting = (vs.flags & SF_BOOST) != 0;
            f.bot = (vs.flags & SF_BOT) != 0;
            f.head = vs.cur_pos;
            f.angle = vs.cur_angle;
            f.radius = vs.radius;
            f.length = vs.length;
            f.score = vs.score;
            f.kills = vs.kills;
            f.hearts = vs.hearts;
            f.shield_held = vs.shield_held;
            f.revives = vs.revives;
            f.missiles = vs.missiles;
            f.helmets = vs.helmets;
            f.coins = vs.coins;
            f.invuln = (vs.flags & SF_INVULN) ? 1.0f : 0.0f;
            f.body = &vs.body;
            out.push_back(f);
        }
    } else {
        out.reserve(app.world.snakes.size());
        for (const auto& s : app.world.snakes) {
            FrameSnake f;
            f.id = s.id;
            f.color = s.color;
            f.flags = snake_flags(s);
            f.aux = snake_aux(s);
            f.team = (uint8_t)s.team;
            f.alive = s.alive;
            f.boosting = s.boosting;
            f.bot = s.kind == sn::Kind::Bot;
            f.head = s.pos;
            f.angle = s.angle;
            f.radius = s.radius;
            f.length = s.length;
            f.score = s.score;
            f.kills = s.kills;
            f.hearts = s.hearts;
            f.shield_held = s.shield_held;
            f.revives = s.revives;
            f.missiles = s.missiles;
            f.helmets = s.helmets;
            f.coins = s.coins;
            f.invuln = s.invuln;
            f.body = &s.body;
            out.push_back(f);
        }
    }
}

void update_camera(App& app, const std::vector<FrameSnake>& fs, float dt, float W, float H) {
    const FrameSnake* me = nullptr;
    for (const auto& s : fs) if (s.id == app.local_id) { me = &s; break; }
    if (!me || !me->alive) return;
    if (!app.cam_init) {
        app.cam_x = me->head.x;
        app.cam_y = me->head.y;
        app.cam_zoom = 0.82f;
        app.cam_init = true;
    }
    const float k = 1.0f - std::exp(-dt * 12.0f);
    app.cam_x += (me->head.x - app.cam_x) * k;
    app.cam_y += (me->head.y - app.cam_y) * k;
    // 小屏（手机横屏）自动拉远一点，看到更大范围
    const float screen_k = std::clamp(std::min(W, H) / 780.0f, 0.68f, 1.0f);
    const float zoom_t = std::clamp(0.92f * std::pow(13.0f / std::max(me->radius, 9.0f), 0.42f), 0.50f, 0.92f) * screen_k;
    app.cam_zoom += (zoom_t - app.cam_zoom) * (1.0f - std::exp(-dt * 3.0f));
}

Vec2 world_to_screen(const App& app, sn::V2 p, float W, float H) {
    return Vec2((p.x - app.cam_x) * app.cam_zoom + W * 0.5f,
                (p.y - app.cam_y) * app.cam_zoom + H * 0.5f);
}

// ---------------------------------------------------------------------------
//  模式说明（菜单右侧 / 触屏菜单 / 结算共用）
// ---------------------------------------------------------------------------
std::string mode_rules(sn::Mode m) {
    switch (m) {
        case sn::Mode::Endless:
            return "不设时限，死亡 2.6 秒后重生。\n吃掉光点与残骸变长，让对手撞上\n你的身体得分。\n\n· 撞墙或撞到别人身体出局\n· 击杀 +60 分\n· 适合熟悉操作与刷高分";
        case sn::Mode::Timed:
            return "限时 3 分钟，时间到按分数结算。\n\n· 死亡会重生，分数保留\n· 击杀 +60，光点 +3，大光点 +15\n· 结算面板显示前五名";
        case sn::Mode::Teams:
            return "红 / 黄 / 蓝三队混战，同队不会\n互相伤害。\n\n· 吃光点、击杀敌队都给队伍加分\n· 先到 4000 分的队伍获胜\n· 5 分钟内无人达标按分数判定";
        case sn::Mode::Bounty:
            return "限时 3 分钟，击杀「盗宝蛇」或捡\n「欢乐币」拿大量欢乐币。\n\n· 盗宝蛇头顶金色皇冠，击杀 +500\n· 欢乐币 +50，并计入分数\n· 分数（欢乐币）最高者获胜";
        case sn::Mode::Escape:
            return "20 人大逃杀，每人 3 颗生命之心；\n心耗尽出局，最后一人获胜。\n\n· 安全区不断收缩，待在红色辐射\n  区会持续掉心\n· 进食可以回心\n· 撞开神秘宝箱 +1 心 +1000 分，\n  并开出磁铁 / 蘑菇 / 生命 / 导弹\n· 拿到导弹后按 E（手机点按钮）\n  发射，命中打掉对方 1 颗心";
        case sn::Mode::Challenge:
            return "限时 3 分 30 秒，分阶段加压。\n\n· 62 秒与 112 秒各有一波增援\n· 最后 45 秒 BONUS TIME：\n  所有得分翻倍，并刷新星星（+90）\n· 头盔会替你挡下一次伤害";
        default:
            return "";
    }
}

struct LegendRow {
    sn::ItemType type;
    const char* desc;
};

const LegendRow kLegend[10] = {
    {sn::ItemType::BoostRing, "圈内加速不耗长度、不掉豆"},
    {sn::ItemType::Shield, "手动开启 5 秒无敌（不防撞墙）"},
    {sn::ItemType::Magnet, "自动吸附周围光点 8 秒"},
    {sn::ItemType::Rocket, "20 秒内加速速度提升"},
    {sn::ItemType::Mushroom, "长度临时涨到 500，10 秒后回落"},
    {sn::ItemType::Revive, "阵亡时消耗，保留 50% 长度复活"},
    {sn::ItemType::Volume, "分出两条小蛇，自己扣 200 长度"},
    {sn::ItemType::Coin, "欢乐币 +50"},
    {sn::ItemType::Helmet, "自动挡下一次伤害"},
    {sn::ItemType::Crate, "逃亡模式：+1 心 +1000 并开出道具"},
};


std::string mode_rules_compact(sn::Mode m) {
    switch (m) {
        case sn::Mode::Endless:
            return "不设时限，阵亡 2.6 秒后重生；撞墙或撞到别人身体出局。\n吃光点与残骸变长，让对手撞上你的身体得分，击杀 +60。";
        case sn::Mode::Timed:
            return "限时 3 分钟，时间到按分数结算。\n阵亡会重生但分数保留；吃光点 +3，击杀 +60。";
        case sn::Mode::Teams:
            return "红 / 黄 / 蓝三队混战，同队不会互相伤害。\n吃光点、击杀敌队都给队伍加分，先到 4000 分的队伍获胜。";
        case sn::Mode::Bounty:
            return "限时 3 分钟：击杀金冠「盗宝蛇」+500 欢乐币，捡「欢乐币」+50。\n分数（欢乐币）最高者获胜。";
        case sn::Mode::Escape:
            return "20 人逃杀，每人 3 颗生命之心，心耗尽出局，最后一人获胜。\n安全区不断收缩，辐射区持续掉心，进食可以回心。\n撞开神秘宝箱 +1 心 +1000 分并开出道具；拿到导弹点右下「导弹」发射。";
        case sn::Mode::Challenge:
            return "限时 3 分 30 秒：62 秒 / 112 秒各有一波增援。\n最后 45 秒 BONUS TIME 全部得分翻倍并刷新星星。\n头盔会自动挡下一次伤害。";
        default:
            return "";
    }
}

// ---------------------------------------------------------------------------
//  绘制：模式卡片
// ---------------------------------------------------------------------------
bool mode_card(Ui& ui, uint64_t id, const Rect& r, const char* num, const std::string& title,
               const std::string& desc, bool primary, const ef::Palette& p) {
    const ef::Press ps = ef::press_state(ui, r, true);
    if (ps.hovered) ui.set_cursor(Cursor::Hand);
    const float hov = ps.hovered ? 1.0f : 0.0f;

    Color bg;
    Color fg, dim;
    if (primary) {
        bg = ps.pressed ? p.action_pressed : (ps.hovered ? p.action.mix(Color::white(), 0.16f) : p.action);
        fg = p.on_action;
        dim = fade(p.on_action, 0.72f);
    } else {
        bg = ps.pressed ? p.button_pressed : (ps.hovered ? p.button_hover : p.surface_raised);
        fg = p.ink;
        dim = p.ink_secondary;
    }
    ef::fill_cut_rect(ui, r, bg, ef::kCutLg, ef::Cut::TopRight);
    if (primary) {
        ef::stroke_cut_rect(ui, r, Color::white().with_alpha(46), ef::kCutLg, ef::Cut::TopRight, 1.0f);
        ef::hazard_stripe(ui, Rect(r.x, r.bottom() - 4.0f, r.w - ef::kCutLg, 4.0f), 4.0f);
    } else {
        ef::stroke_cut_rect(ui, r, ps.hovered ? p.action.with_alpha(190) : p.line_strong, ef::kCutLg,
                            ef::Cut::TopRight, 1.0f);
    }

    const float th = r.h < 80.0f ? 19.0f : 22.0f;
    ef::tracked_text(ui, num, Rect(r.x + 20, r.y + 9, 60, 12), dim, 9.5f, 700, 1.6f, Align::Left);
    Style ts;
    ts.font_size = th;
    ts.font_weight = 700;
    ts.align = Align::Left;
    ts.valign = VAlign::Middle;
    ui.draw_text(title, Rect(r.x + 20, r.y + 18, r.w - 84, 26), fg, ts);
    Style ds;
    ds.font_size = 12.0f;
    ds.align = Align::Left;
    ds.valign = VAlign::Middle;
    ui.draw_text(desc, Rect(r.x + 20, r.y + 44, r.w - 80, 17), dim, ds);
    ef::diag_arrow(ui, r.right() - 36.0f + hov * 4.0f, r.cy(), 14.0f, fg, hov * 45.0f, 2.2f);
    return ps.clicked;
}

// ---------------------------------------------------------------------------
//  绘制：主菜单（桌面）
// ---------------------------------------------------------------------------
void draw_menu(Ui& ui, App& app, const ef::Palette& p) {
    const float W = ui.width(), H = ui.height();
    ui.clear(p.surface);

    // 背景装饰
    ef::grid(ui, Rect(W * 0.56f, 0, W * 0.44f, H), p.ink.with_alpha(9), 26.0f);
    ef::ghost_text(ui, "SNAKE", Rect(W * 0.38f, H - 206.0f, W * 0.60f, 176.0f), p.ink.with_alpha(13), 150.0f, Align::Right);
    ef::hazard_stripe(ui, Rect(0, 0, W, 5.0f), 5.0f);

    // 右上：主题切换
    if (ef::button(ui, HID("menu-theme"), app.dark ? "切换亮色" : "切换暗色", Rect(W - 72 - 128, 22, 128, 34),
                   ef::ButtonVariant::Control, false, 13.5f)) {
        app.dark = !app.dark;
        if (app.win) ef::apply(*app.win, app.dark);
        ef::reset_intro();
    }

    const float x = 64.0f;
    ef::tracked_text(ui, "ARKNIGHTS: ENDFIELD  //  ARCADE PROTOCOL", Rect(x, 24, 560, 14), p.ink_tertiary,
                     10.0f, 600, 1.6f, Align::Left);
    ef::bracket_title(ui, Rect(x, 40, 560, 52), "蛇蛇大作战", 44.0f);

    ef::tag(ui, Rect(x, 98, 62, 21), "V2.0", p.action, p.on_action, ef::kCutSm);
    ef::tag(ui, Rect(x + 68, 98, 96, 21), "离线 + 联机", p.control, p.on_control, 0.0f);
    ef::tag(ui, Rect(x + 170, 98, 74, 21), "6 种模式", p.control, p.on_control, 0.0f);
    ef::tag(ui, Rect(x + 250, 98, 92, 21), "最多 40 条 AI", p.control, p.on_control, 0.0f);

    Style ds;
    ds.font_size = 13.5f;
    ds.align = Align::Left;
    ds.valign = VAlign::Middle;
    ui.draw_text("鼠标控制方向，按住左键 / 空格加速，Q 开护盾，E 发导弹；",
                 Rect(x, 128, 600, 20), p.ink_secondary, ds);
    ui.draw_text("撞上别人身体或边界就出局 —— 用走位和道具把对手逼进死角。",
                 Rect(x, 148, 600, 20), p.ink_secondary, ds);

    // 第一行：呼号 / 难度 / AI 数量
    ef::tracked_text(ui, "呼号  //  CALLSIGN", Rect(x, 178, 200, 12), p.ink_tertiary, 9.5f, 600, 1.4f, Align::Left);
    ui.input(&app.name, Rect(x, 194, 226, 38), Style().hint("输入昵称").corner(4.0f));

    ef::tracked_text(ui, "AI 难度  //  DIFFICULTY", Rect(x + 242, 178, 200, 12), p.ink_tertiary, 9.5f, 600, 1.4f, Align::Left);
    difficulty_selector(ui, HID("diff-menu"), Rect(x + 242, 194, 156, 38), &app.difficulty, p, 4.0f, 13.0f);

    ef::tracked_text(ui, "AI 蛇数量  //  0-40", Rect(x + 414, 178, 160, 12), p.ink_tertiary, 9.5f, 600, 1.4f, Align::Left);
    {
        int ai = (int)std::lround(app.ai_slider);
        if (stepper(ui, HID("menu-ai"), &ai, 0, kMaxAi, Rect(x + 414, 194, 142, 38), 14.0f))
            app.ai_slider = (float)ai;
    }

    // 第二行：模式
    ef::tracked_text(ui, "对局模式  //  MODE", Rect(x, 244, 300, 12), p.ink_tertiary, 9.5f, 600, 1.4f, Align::Left);
    mode_selector(ui, HID("mode-menu"), Rect(x, 260, 560, 34), &app.mode, p, 5.0f, 13.0f);

    // 第三行：蛇皮配色
    ef::tracked_text(ui, "蛇皮  //  COLOR", Rect(x, 304, 110, 14), p.ink_tertiary, 9.5f, 600, 1.4f, Align::Left);
    color_swatches(ui, HID("skin-menu"), Rect(x + 112, 301, 176, 22), &app.color_pick, p);
    {
        Style hs;
        hs.font_size = 12.0f;
        hs.align = Align::Left;
        hs.valign = VAlign::Middle;
        ui.draw_text(std::string("当前：") + sn::mode_name(app.mode) + "  ·  " + std::to_string(ai_count_for(app, app.mode)) + " 条 AI",
                     Rect(x + 344, 301, 220, 22), p.ink_secondary, hs);
    }

    // 三个模式卡片
    const float cw = 560.0f, ch = 72.0f, gap = 8.0f;
    const float cy0 = 342.0f;
    if (mode_card(ui, HID("mode-offline"), Rect(x, cy0, cw, ch), "01", "离线对战",
                  "与 AI 蛇同场竞技，不联网，即开即玩", true, p)) {
        start_offline(app);
        return;
    }
    if (mode_card(ui, HID("mode-host"), Rect(x, cy0 + (ch + gap), cw, ch), "02", "创建房间",
                  "作为房主开一局，把左侧显示的地址告诉朋友", false, p)) {
        start_host(app);
        return;
    }
    if (mode_card(ui, HID("mode-join"), Rect(x, cy0 + (ch + gap) * 2, cw, ch), "03", "加入房间",
                  "输入房主的 IP:端口，连上后等待房主开始", false, p)) {
        app.online = false;
        app.is_host = false;
        app.status.clear();
        app.screen = SCR_JOIN;
    }

    // 底部
    ef::registration_strip(ui, x, H - 58.0f, 3.0f, 26.0f);
    ef::tracked_text(ui, "SNAKE BATTLE  //  AINO 0.5.8  ·  ENDFIELD THEME", Rect(x, H - 44.0f, 520, 14),
                     p.ink_tertiary, 9.5f, 600, 1.4f, Align::Left);
    if (!app.status.empty())
        ef::tracked_text(ui, app.status, Rect(x, H - 90.0f, 620, 18), p.alert, 12.0f, 600, 0.5f, Align::Left);

    // 右侧：模式说明 + 道具速查
    const Rect rp(W - 64.0f - 392.0f, 66.0f, 392.0f, 640.0f);
    ef::fill_cut_rect(ui, rp, p.surface_raised.with_alpha(240), ef::kCutLg, ef::Cut::TopRight);
    ef::stroke_cut_rect(ui, rp, p.line, ef::kCutLg, ef::Cut::TopRight, 1.0f);
    ef::corner_brackets(ui, rp.inset(10.0f), p.ink.with_alpha(70), 12.0f, 1.5f, 0.0f, 1.0f);
    ef::tracked_text(ui, "FIELD MANUAL  //  作战手册", Rect(rp.x + 24, rp.y + 18, 300, 13), p.ink_tertiary,
                     10.0f, 600, 1.5f, Align::Left);
    {
        Style hs;
        hs.font_size = 26.0f;
        hs.font_weight = 700;
        hs.align = Align::Left;
        hs.valign = VAlign::Middle;
        ui.draw_text(sn::mode_name(app.mode), Rect(rp.x + 24, rp.y + 36, 330, 34), p.ink, hs);
    }
    ef::hazard_stripe(ui, Rect(rp.x + 24, rp.y + 76, 116, 5.0f), 5.0f);
    {
        Style rs;
        rs.font_size = 12.8f;
        rs.align = Align::Left;
        rs.valign = VAlign::Top;
        ui.draw_text(mode_rules(app.mode), Rect(rp.x + 24, rp.y + 92, rp.w - 48, 250), p.ink_secondary, rs);
    }
    ef::tracked_text(ui, "ITEMS  //  道具速查", Rect(rp.x + 24, rp.y + 322, 300, 13), p.ink_tertiary,
                     10.0f, 600, 1.5f, Align::Left);
    {
        float ly = rp.y + 342.0f;
        for (const auto& lg : kLegend) {
            if (rp.bottom() - 14.0f < ly + 22.0f) break;
            const Color ic = Color::hex(sn::item_color(lg.type));
            ui.fill_rect(Rect(rp.x + 24, ly + 2, 20, 18), ic.with_alpha(46), 3.0f);
            chip(ui, Rect(rp.x + 24, ly + 2, 20, 18), sn::item_glyph(lg.type), ic.with_alpha(40), ic.lighten(0.25f), 10.0f);
            Style ls;
            ls.font_size = 11.5f;
            ls.align = Align::Left;
            ls.valign = VAlign::Middle;
            ui.draw_text(std::string(sn::item_name(lg.type)) + "  " + lg.desc, Rect(rp.x + 52, ly, rp.w - 70, 21),
                         p.ink_secondary, ls);
            ly += 25.0f;
        }
    }
}

// ---------------------------------------------------------------------------
//  绘制：主菜单（触屏紧凑版）
// ---------------------------------------------------------------------------
void draw_menu_touch(Ui& ui, App& app, const ef::Palette& p) {
    const float W = ui.width(), H = ui.height();
    ui.clear(p.surface);
    ef::grid(ui, Rect(0, 0, W, H), p.ink.with_alpha(7), 26.0f);
    ef::ghost_text(ui, "SNAKE", Rect(W * 0.40f, H - 118.0f, W * 0.58f, 104.0f), p.ink.with_alpha(10), 96.0f, Align::Right);
    ef::hazard_stripe(ui, Rect(0, 0, W, 4.0f), 4.0f);

    ef::bracket_title(ui, Rect(14, 6, 300, 34), "蛇蛇大作战", 27.0f);
    if (ef::button(ui, HID("menu-theme"), app.dark ? "亮色" : "暗色", Rect(W - 14 - 76, 10, 76, 30),
                   ef::ButtonVariant::Control, false, 12.5f)) {
        app.dark = !app.dark;
        if (app.win) ef::apply(*app.win, app.dark);
        ef::reset_intro();
    }

    // 模式
    ef::tracked_text(ui, "模式", Rect(14, 47, 40, 28), p.ink_tertiary, 10.0f, 600, 1.0f, Align::Left);
    mode_selector(ui, HID("mode-menu"), Rect(50, 44, W - 64, 30), &app.mode, p, 4.0f, 12.5f);

    // 难度 / AI 数量 / 蛇皮
    ef::tracked_text(ui, "难度", Rect(14, 81, 40, 28), p.ink_tertiary, 10.0f, 600, 1.0f, Align::Left);
    difficulty_selector(ui, HID("diff-menu"), Rect(50, 80, 144, 30), &app.difficulty, p, 3.0f, 12.0f);
    ef::tracked_text(ui, "AI", Rect(204, 81, 30, 28), p.ink_tertiary, 10.0f, 600, 1.0f, Align::Left);
    {
        int ai = (int)std::lround(app.ai_slider);
        if (stepper(ui, HID("menu-ai"), &ai, 0, kMaxAi, Rect(226, 80, 110, 30), 13.0f))
            app.ai_slider = (float)ai;
    }
    ef::tracked_text(ui, "蛇皮", Rect(348, 81, 40, 28), p.ink_tertiary, 10.0f, 600, 1.0f, Align::Left);
    color_swatches(ui, HID("skin-menu"), Rect(382, 84, 176, 22), &app.color_pick, p);

    // 三个大按钮
    const float gap = 8.0f;
    const float cw = (W - 24.0f - gap * 2.0f) / 3.0f;
    const float cy0 = 120.0f;
    if (mode_card(ui, HID("mode-offline"), Rect(12, cy0, cw, 78), "01", "离线对战",
                  "与 AI 蛇同场竞技，即开即玩", true, p)) {
        start_offline(app);
        return;
    }
    if (mode_card(ui, HID("mode-host"), Rect(12 + cw + gap, cy0, cw, 78), "02", "创建房间",
                  "房主开一局，把地址告诉朋友", false, p)) {
        start_host(app);
        return;
    }
    if (mode_card(ui, HID("mode-join"), Rect(12 + (cw + gap) * 2.0f, cy0, cw, 78), "03", "加入房间",
                  "输入房主的 IP:端口 加入", false, p)) {
        app.online = false;
        app.is_host = false;
        app.status.clear();
        app.screen = SCR_JOIN;
    }

    // 当前模式说明
    ef::tracked_text(ui, std::string("MODE  //  ") + sn::mode_name(app.mode) + "  ·  AI 蛇 " +
                     std::to_string(ai_count_for(app, app.mode)) + " 条",
                     Rect(14, 206, W - 28, 14), p.ink_tertiary, 9.5f, 600, 1.3f, Align::Left);
    {
        Style rs;
        rs.font_size = 11.5f;
        rs.align = Align::Left;
        rs.valign = VAlign::Top;
        ui.draw_text(mode_rules_compact(app.mode), Rect(14, 224, W - 28, 140), p.ink_secondary, rs);
    }
    ef::registration_strip(ui, 14, H - 22.0f, 3.0f, 20.0f);
    if (!app.status.empty())
        ef::tracked_text(ui, app.status, Rect(14, H - 42.0f, W - 28, 16), p.alert, 11.0f, 600, 0.4f, Align::Left);
    else
        ef::tracked_text(ui, "操作：按住屏幕任意处拖动 = 浮动摇杆转向（可多指）· 右下「加速」点按切换",
                         Rect(14, H - 42.0f, W - 28, 16), p.ink_tertiary, 10.0f, 600, 0.4f, Align::Left);
}

// ---------------------------------------------------------------------------
//  绘制：房间大厅（房主 / 加入，共用右半名单面板）
// ---------------------------------------------------------------------------
void draw_roster_panel(Ui& ui, const Rect& r, const App& app, const ef::Palette& p, int max_slots) {
    ef::fill_cut_rect(ui, r, p.surface_raised.with_alpha(225), ef::kCutLg, ef::Cut::TopRight);
    ef::stroke_cut_rect(ui, r, p.line, ef::kCutLg, ef::Cut::TopRight, 1.0f);
    ef::tracked_text(ui, "玩家列表  //  SQUAD", Rect(r.x + 24, r.y + 20, 300, 14), p.ink_tertiary, 10.5f, 600, 1.4f,
                     Align::Left);
    char cnt[32];
    std::snprintf(cnt, sizeof(cnt), "%d / %d", (int)app.roster.size(), max_slots);
    ef::tag(ui, Rect(r.right() - 24.0f - 58.0f, r.y + 16.0f, 58.0f, 22.0f), cnt, p.control, p.on_control, 0.0f);

    float y = r.y + 60.0f;
    for (size_t i = 0; i < app.roster.size(); ++i) {
        const RosterEntry& e = app.roster[i];
        if (y + 52.0f > r.bottom() - 8.0f) break;
        const Rect row(r.x + 16.0f, y, r.w - 32.0f, 52.0f);
        const bool is_me = e.id == app.local_id;
        ui.fill_rect(Rect(row.x, row.y, 3.0f, row.h), e.is_host ? p.action : (is_me ? p.data : p.line));
        ef::fill_cut_rect(ui, Rect(row.x + 16, row.y + 13, 26, 26), snake_color(e.color), ef::kCutSm,
                          ef::Cut::BottomRight);
        Style ns;
        ns.font_size = 17.0f;
        ns.font_weight = 700;
        ns.align = Align::Left;
        ns.valign = VAlign::Middle;
        ui.draw_text(e.name, Rect(row.x + 54, row.y + 4, row.w - 170, 26), p.ink, ns);
        const char* sub = e.is_bot ? "AI UNIT" : (e.is_host ? "HOST UNIT" : "PLAYER UNIT");
        ef::tracked_text(ui, sub, Rect(row.x + 54, row.y + 30, 220, 12), p.ink_tertiary, 9.0f, 600, 1.3f,
                         Align::Left);
        if (is_me)
            ef::tag(ui, Rect(row.right() - 54.0f, row.y + 16.0f, 40.0f, 20.0f), "你", p.action, p.on_action, 0.0f);
        else if (e.is_host)
            ef::tag(ui, Rect(row.right() - 68.0f, row.y + 16.0f, 54.0f, 20.0f), "房主", p.control, p.on_control, 0.0f);
        y += 56.0f;
        if (i + 1 < app.roster.size()) ui.fill_rect(Rect(r.x + 24.0f, y - 2.0f, r.w - 48.0f, 1.0f), p.line);
    }
    if ((int)app.roster.size() < max_slots && y + 44.0f < r.bottom() - 8.0f) {
        const Rect row(r.x + 16.0f, y, r.w - 32.0f, 44.0f);
        ui.stroke_rect(row, p.line, 0.0f, 1.0f);
        ef::tracked_text(ui, "等待加入  //  WAITING FOR PLAYERS", Rect(row.x + 18, row.y, row.w - 36, row.h),
                         p.ink_tertiary, 10.0f, 600, 1.3f, Align::Left);
    }
}

void draw_host_lobby(Ui& ui, App& app, const ef::Palette& p) {
    const float W = ui.width(), H = ui.height();
    ui.clear(p.surface);
    ef::grid(ui, Rect(0, 0, W, H), p.ink.with_alpha(7), 26.0f);
    ef::ghost_text(ui, "LOBBY", Rect(W * 0.42f, H - 170.0f, W * 0.56f, 150.0f), p.ink.with_alpha(11), 130.0f,
                   Align::Right);
    ef::hazard_stripe(ui, Rect(0, 0, W, 5.0f), 5.0f);

    ef::bracket_title(ui, Rect(52, 30, 420, 46), "作战房间", 36.0f);
    ef::tracked_text(ui, "ROOM LOBBY  //  HOSTING ON LAN", Rect(54, 78, 460, 14), p.ink_tertiary, 10.0f, 600, 1.5f,
                     Align::Left);
    if (ef::button(ui, HID("lobby-leave"), "离开房间", Rect(W - 52 - 140, 26, 140, 38), ef::ButtonVariant::Control)) {
        leave_to_menu(app, "房间已关闭");
        return;
    }

    // ---- 左面板 ----
    const Rect lp(52, 106, 560, 604);
    ef::fill_cut_rect(ui, lp, p.surface_raised.with_alpha(225), ef::kCutLg, ef::Cut::TopRight);
    ef::stroke_cut_rect(ui, lp, p.line, ef::kCutLg, ef::Cut::TopRight, 1.0f);
    ef::tracked_text(ui, "房间地址  //  ADDRESS", Rect(lp.x + 26, lp.y + 18, 300, 13), p.ink_tertiary, 10.0f,
                     600, 1.4f, Align::Left);
    const std::vector<std::string> ips = net::Server::local_ips();
    float y = lp.y + 40.0f;
    {
        Style is;
        is.font_size = 23.0f;
        is.font_weight = 700;
        is.align = Align::Left;
        is.valign = VAlign::Middle;
        if (ips.empty()) {
            ui.draw_text("127.0.0.1:" + std::to_string(app.port()), Rect(lp.x + 26, y, 480, 32), p.ink, is);
            y += 34.0f;
        } else {
            for (size_t i = 0; i < ips.size() && i < 2; ++i) {
                ui.draw_text(ips[i] + ":" + std::to_string(app.port()), Rect(lp.x + 26, y, 490, 32), p.ink, is);
                y += 33.0f;
            }
        }
    }
    Style hs;
    hs.font_size = 12.0f;
    hs.align = Align::Left;
    hs.valign = VAlign::Middle;
    ui.draw_text("同一局域网 / Wi-Fi 下的朋友输入上面的地址即可加入", Rect(lp.x + 26, y, 500, 18),
                 p.ink_secondary, hs);
    y += 28.0f;
    ui.fill_rect(Rect(lp.x + 26, y, lp.w - 52, 1), p.line);
    y += 14.0f;

    // 对局模式
    ef::tracked_text(ui, "对局模式  //  MODE", Rect(lp.x + 26, y, 300, 12), p.ink_tertiary, 10.0f, 600, 1.4f, Align::Left);
    y += 18.0f;
    mode_selector(ui, HID("mode-lobby"), Rect(lp.x + 26, y, lp.w - 52, 32), &app.mode, p, 5.0f, 12.5f);
    y += 44.0f;

    // AI 数量
    ef::tracked_text(ui, "AI 蛇数量  //  0-40", Rect(lp.x + 26, y, 300, 12), p.ink_tertiary, 10.0f, 600, 1.4f, Align::Left);
    y += 18.0f;
    {
        int ai = (int)std::lround(app.ai_slider);
        if (stepper(ui, HID("lobby-ai"), &ai, 0, kMaxAi, Rect(lp.x + 26, y, 170, 34), 15.0f))
            app.ai_slider = (float)ai;
        Style vs;
        vs.font_size = 12.0f;
        vs.align = Align::Left;
        vs.valign = VAlign::Middle;
        ui.draw_text(std::string("本局 ") + sn::mode_name(app.mode) + "  ·  " +
                     std::to_string(ai_count_for(app, app.mode)) + " 条 AI 参与",
                     Rect(lp.x + 214, y, 300, 34), p.ink_secondary, vs);
    }
    y += 46.0f;

    // AI 难度
    ef::tracked_text(ui, "AI 难度  //  DIFFICULTY", Rect(lp.x + 26, y + 8, 160, 13), p.ink_tertiary, 10.0f, 600,
                     1.4f, Align::Left);
    difficulty_selector(ui, HID("diff-lobby"), Rect(lp.x + 190, y, 190, 32), &app.difficulty, p, 6.0f, 12.5f);
    y += 44.0f;

    ui.fill_rect(Rect(lp.x + 26, y, lp.w - 52, 1), p.line);
    y += 16.0f;

    // 开始
    if (ef::button(ui, HID("lobby-start"), "开始游戏", Rect(lp.x + 26, y, 220, 48), ef::ButtonVariant::Action)) {
        host_start_game(app);
        return;
    }
    ef::tracked_text(ui, "READY WHEN YOU ARE", Rect(lp.x + 264, y, 240, 48), p.ink_tertiary, 10.5f, 600, 1.5f,
                     Align::Left);
    y += 62.0f;
    ef::hazard_stripe(ui, Rect(lp.x + 26, y, lp.w - 52, 7.0f), 7.0f);
    y += 18.0f;
    ui.draw_text("房主就是蛇 0 号；模式与难度由房主决定并同步给所有人；玩家掉线后由 AI 接管。",
                 Rect(lp.x + 26, y, lp.w - 52, 20), p.ink_secondary, hs);
    if (!app.status.empty())
        ef::tracked_text(ui, app.status, Rect(lp.x + 26, lp.bottom() - 34.0f, lp.w - 52, 18), p.alert, 12.0f,
                         600, 0.4f, Align::Left);

    // ---- 右面板：玩家列表 ----
    draw_roster_panel(ui, Rect(628, 106, 520, 604), app, p, kMaxPeers);
    ef::registration_strip(ui, 52, H - 40.0f, 3.0f, 26.0f);
    ef::tracked_text(ui, "SNAKE BATTLE  //  AINO 0.5.8  ·  ENDFIELD THEME", Rect(52, H - 28.0f, 520, 14),
                     p.ink_tertiary, 9.5f, 600, 1.4f, Align::Left);
}

// 触屏版房主大厅
void draw_host_lobby_touch(Ui& ui, App& app, const ef::Palette& p) {
    const float W = ui.width(), H = ui.height();
    ui.clear(p.surface);
    ef::grid(ui, Rect(0, 0, W, H), p.ink.with_alpha(7), 26.0f);
    ef::hazard_stripe(ui, Rect(0, 0, W, 4.0f), 4.0f);

    ef::bracket_title(ui, Rect(14, 6, 260, 34), "作战房间", 26.0f);
    if (ef::button(ui, HID("lobby-leave"), "离开", Rect(W - 14 - 84, 10, 84, 32), ef::ButtonVariant::Control, false, 13.0f)) {
        leave_to_menu(app, "房间已关闭");
        return;
    }
    const std::vector<std::string> ips = net::Server::local_ips();
    {
        Style is;
        is.font_size = 20.0f;
        is.font_weight = 700;
        is.align = Align::Left;
        is.valign = VAlign::Middle;
        std::string addr = ips.empty() ? ("127.0.0.1:" + std::to_string(app.port()))
                                       : (ips[0] + ":" + std::to_string(app.port()));
        ui.draw_text(addr, Rect(16, 42, 420, 28), p.ink, is);
        Style hs;
        hs.font_size = 11.5f;
        hs.align = Align::Left;
        hs.valign = VAlign::Middle;
        ui.draw_text("同一 Wi-Fi 下的朋友输入这个地址加入", Rect(16, 68, 420, 18), p.ink_secondary, hs);
    }
    // 模式
    mode_selector(ui, HID("mode-lobby"), Rect(14, 92, W - 28, 28), &app.mode, p, 4.0f, 12.0f);
    // AI 数量 + 难度
    ef::tracked_text(ui, "AI", Rect(14, 127, 26, 28), p.ink_tertiary, 10.0f, 600, 1.0f, Align::Left);
    {
        int ai = (int)std::lround(app.ai_slider);
        if (stepper(ui, HID("lobby-ai"), &ai, 0, kMaxAi, Rect(40, 126, 116, 30), 13.0f))
            app.ai_slider = (float)ai;
    }
    ef::tracked_text(ui, "难度", Rect(166, 127, 34, 28), p.ink_tertiary, 10.0f, 600, 1.0f, Align::Left);
    difficulty_selector(ui, HID("diff-lobby"), Rect(202, 126, 150, 30), &app.difficulty, p, 4.0f, 12.0f);
    ef::tracked_text(ui, std::string(sn::mode_name(app.mode)) + " · " + std::to_string(ai_count_for(app, app.mode)) +
                     " 条 AI", Rect(364, 127, 260, 28), p.ink_secondary, 11.5f, 600, 0.4f, Align::Left);

    if (ef::button(ui, HID("lobby-start"), "开始游戏", Rect(14, 164, 196, 44), ef::ButtonVariant::Action, false, 17.0f)) {
        host_start_game(app);
        return;
    }
    // 名单（紧凑两列，位于开始按钮右侧）
    {
        const float rx = 224.0f, rw = W - rx - 14.0f;
        ef::tracked_text(ui, "玩家列表  //  SQUAD  " + std::to_string((int)app.roster.size()) + " / " + std::to_string(kMaxPeers),
                         Rect(rx, 166, rw, 14), p.ink_tertiary, 9.5f, 600, 1.2f, Align::Left);
        float cy = 186.0f;
        for (size_t i = 0; i < app.roster.size() && i < 8; ++i) {
            const RosterEntry& e = app.roster[i];
            const float cx = rx + (i % 2) * (rw * 0.5f);
            const float yy = cy + (i / 2) * 24.0f;
            ui.fill_rect(Rect(cx, yy + 4, 12, 12), snake_color(e.color), 3.0f);
            Style ns;
            ns.font_size = 12.5f;
            ns.font_weight = 600;
            ns.align = Align::Left;
            ns.valign = VAlign::Middle;
            ui.draw_text(e.name + (e.is_host ? "  [房主]" : ""), Rect(cx + 18, yy, rw * 0.5f - 22, 20),
                         e.is_host ? p.ink : p.ink_secondary, ns);
        }
    }
    if (!app.status.empty())
        ef::tracked_text(ui, app.status, Rect(14, H - 34.0f, W - 28, 16), p.alert, 11.0f, 600, 0.4f, Align::Left);
    else {
        Style hs;
        hs.font_size = 11.0f;
        hs.align = Align::Left;
        hs.valign = VAlign::Middle;
        ui.draw_text("房主是蛇 0 号 · 掉线由 AI 接管", Rect(14, 218, 204, 18),
                     p.ink_tertiary, hs);
    }
}

void draw_join_screen(Ui& ui, App& app, const ef::Palette& p, float dt) {
    (void)dt;
    const float W = ui.width(), H = ui.height();
    ui.clear(p.surface);
    ef::grid(ui, Rect(0, 0, W, H), p.ink.with_alpha(7), 26.0f);
    ef::ghost_text(ui, "JOIN", Rect(W * 0.50f, H - 170.0f, W * 0.48f, 150.0f), p.ink.with_alpha(11), 130.0f,
                   Align::Right);
    ef::hazard_stripe(ui, Rect(0, 0, W, 5.0f), 5.0f);

    ef::bracket_title(ui, Rect(52, 30, 420, 46), "加入房间", 36.0f);
    ef::tracked_text(ui, "JOIN ROOM  //  LAN CLIENT", Rect(54, 78, 460, 14), p.ink_tertiary, 10.0f, 600, 1.5f,
                     Align::Left);
    if (ef::button(ui, HID("join-back"), "返回主菜单", Rect(W - 52 - 140, 26, 140, 38), ef::ButtonVariant::Control)) {
        leave_to_menu(app, "");
        return;
    }

    // ---- 左面板 ----
    const Rect lp(52, 106, 560, 604);
    ef::fill_cut_rect(ui, lp, p.surface_raised.with_alpha(225), ef::kCutLg, ef::Cut::TopRight);
    ef::stroke_cut_rect(ui, lp, p.line, ef::kCutLg, ef::Cut::TopRight, 1.0f);
    ef::tracked_text(ui, "呼号  //  CALLSIGN", Rect(lp.x + 26, lp.y + 22, 300, 14), p.ink_tertiary, 10.5f, 600,
                     1.4f, Align::Left);
    ui.input(&app.name, Rect(lp.x + 26, lp.y + 42, 360, 42), Style().hint("输入昵称").corner(4.0f));
    ef::tracked_text(ui, "主机地址  //  HOST ADDRESS", Rect(lp.x + 26, lp.y + 104, 320, 14), p.ink_tertiary,
                     10.5f, 600, 1.4f, Align::Left);
    ui.input(&app.addr, Rect(lp.x + 26, lp.y + 124, 360, 42), Style().hint("例如 192.168.1.20:47610").corner(4.0f));
    Style hs;
    hs.font_size = 12.5f;
    hs.align = Align::Left;
    hs.valign = VAlign::Middle;
    ui.draw_text("端口默认 47610；地址显示在房主房间界面的上方。", Rect(lp.x + 26, lp.y + 172, 480, 20),
                 p.ink_secondary, hs);

    const net::Client::State st = app.client.state();
    const bool busy = st == net::Client::State::Connecting || st == net::Client::State::Connected;
    if (ef::button(ui, HID("join-connect"), busy ? "断开" : "连接房主", Rect(lp.x + 26, lp.y + 214, 180, 46),
                   ef::ButtonVariant::Action)) {
        if (busy) leave_to_menu(app, "已断开");
        else begin_join(app);
        return;
    }

    // 状态区
    const float sy = lp.y + 290.0f;
    ui.fill_rect(Rect(lp.x + 26, sy - 16, lp.w - 52, 1), p.line);
    const Rect sbox(lp.x + 26, sy, lp.w - 52, 190);
    ui.fill_rect(sbox, p.surface_sunken);
    ef::dot_grid(ui, sbox, p.ink.with_alpha(26), 8.0f, 1.0f);
    if (st == net::Client::State::Connecting) {
        ui.spinner(Rect(sbox.x + 20, sbox.y + 22, 30, 30));
        ef::tracked_text(ui, "CONNECTING  //  正在连接主机…", Rect(sbox.x + 62, sbox.y + 26, 380, 22), p.ink,
                         12.0f, 600, 1.2f, Align::Left);
    } else if (st == net::Client::State::Connected) {
        ui.spinner(Rect(sbox.x + 20, sbox.y + 22, 30, 30));
        ef::tracked_text(ui, "CONNECTED  //  已连接，等待房主开始…", Rect(sbox.x + 62, sbox.y + 26, 420, 22),
                         p.ink, 12.0f, 600, 1.2f, Align::Left);
        ef::loading_bar(ui, Rect(sbox.x + 26, sbox.y + 84, sbox.w - 52, 8), 0.0f, true);
        if (app.local_id >= 0)
            ef::tracked_text(ui, "YOU ARE UNIT  //  " + std::to_string(app.local_id), Rect(sbox.x + 26, sbox.y + 110, 380, 16),
                             p.ink_tertiary, 10.0f, 600, 1.4f, Align::Left);
    } else {
        ef::tracked_text(ui, "OFFLINE  //  尚未连接", Rect(sbox.x + 26, sbox.y + 12, 380, 16), p.ink_tertiary,
                         10.5f, 600, 1.4f, Align::Left);
        Style bs;
        bs.font_size = 14.0f;
        bs.align = Align::Left;
        bs.valign = VAlign::Top;
        ui.draw_text("1. 填好昵称，输入房主给出的 IP:端口\n2. 点「连接房主」，连上后等待房主点开始\n3. 房主开始后会自动进入战场",
                     Rect(sbox.x + 26, sbox.y + 40, sbox.w - 52, 120), p.ink_secondary, bs);
    }
    if (!app.status.empty())
        ef::tracked_text(ui, app.status, Rect(lp.x + 26, lp.bottom() - 34.0f, lp.w - 52, 18), p.alert, 12.0f,
                         600, 0.4f, Align::Left);

    // ---- 右面板：玩家列表 ----
    draw_roster_panel(ui, Rect(628, 106, 520, 604), app, p, kMaxPeers);
    ef::registration_strip(ui, 52, H - 40.0f, 3.0f, 26.0f);
    ef::tracked_text(ui, "SNAKE BATTLE  //  AINO 0.5.8  ·  ENDFIELD THEME", Rect(52, H - 28.0f, 520, 14),
                     p.ink_tertiary, 9.5f, 600, 1.4f, Align::Left);
}

// 触屏版加入房间
void draw_join_screen_touch(Ui& ui, App& app, const ef::Palette& p) {
    const float W = ui.width(), H = ui.height();
    ui.clear(p.surface);
    ef::grid(ui, Rect(0, 0, W, H), p.ink.with_alpha(7), 26.0f);
    ef::hazard_stripe(ui, Rect(0, 0, W, 4.0f), 4.0f);
    ef::bracket_title(ui, Rect(14, 6, 260, 34), "加入房间", 26.0f);
    if (ef::button(ui, HID("join-back"), "返回", Rect(W - 14 - 84, 10, 84, 32), ef::ButtonVariant::Control, false, 13.0f)) {
        leave_to_menu(app, "");
        return;
    }

    ef::tracked_text(ui, "呼号  //  CALLSIGN", Rect(16, 44, 220, 13), p.ink_tertiary, 9.5f, 600, 1.2f, Align::Left);
    ui.input(&app.name, Rect(16, 60, 300, 38), Style().hint("输入昵称").corner(4.0f));
    ef::tracked_text(ui, "主机地址  //  HOST ADDRESS", Rect(332, 44, 260, 13), p.ink_tertiary, 9.5f, 600, 1.2f, Align::Left);
    ui.input(&app.addr, Rect(332, 60, 300, 38), Style().hint("例如 192.168.1.20:47610").corner(4.0f));

    const net::Client::State st = app.client.state();
    const bool busy = st == net::Client::State::Connecting || st == net::Client::State::Connected;
    if (ef::button(ui, HID("join-connect"), busy ? "断开" : "连接房主", Rect(16, 110, 160, 42),
                   ef::ButtonVariant::Action, false, 15.0f)) {
        if (busy) leave_to_menu(app, "已断开");
        else begin_join(app);
        return;
    }
    Style hs;
    hs.font_size = 12.0f;
    hs.align = Align::Left;
    hs.valign = VAlign::Middle;
    if (st == net::Client::State::Connecting) {
        ui.spinner(Rect(190, 116, 28, 28));
        ef::tracked_text(ui, "CONNECTING  //  正在连接主机…", Rect(226, 110, 380, 42), p.ink, 12.0f, 600, 1.0f, Align::Left);
    } else if (st == net::Client::State::Connected) {
        ui.spinner(Rect(190, 116, 28, 28));
        ef::tracked_text(ui, "CONNECTED  //  已连接，等待房主开始…", Rect(226, 110, 420, 42), p.ink, 12.0f, 600, 1.0f, Align::Left);
    } else {
        ui.draw_text("填好昵称与房主屏幕上的 IP:端口，点「连接房主」，等房主点开始就会进入战场。",
                     Rect(190, 110, W - 206, 42), p.ink_secondary, hs);
    }

    // 名单
    const Rect box(16, 164, 300, 160);
    ui.fill_rect(box, p.surface_raised.with_alpha(225), 6.0f);
    ef::tracked_text(ui, "玩家列表  //  " + std::to_string((int)app.roster.size()) + " / " + std::to_string(kMaxPeers),
                     Rect(box.x + 12, box.y + 8, 240, 13), p.ink_tertiary, 9.5f, 600, 1.2f, Align::Left);
    float ry = box.y + 26.0f;
    for (size_t i = 0; i < app.roster.size() && i < 6; ++i) {
        const RosterEntry& e = app.roster[i];
        ui.fill_rect(Rect(box.x + 12, ry + 4, 12, 12), snake_color(e.color), 3.0f);
        Style ns;
        ns.font_size = 13.0f;
        ns.font_weight = 600;
        ns.align = Align::Left;
        ns.valign = VAlign::Middle;
        ui.draw_text(e.name + (e.is_host ? "  [房主]" : ""), Rect(box.x + 30, ry, 250, 20),
                     e.is_host ? p.ink : p.ink_secondary, ns);
        ry += 22.0f;
    }
    if (!app.status.empty())
        ef::tracked_text(ui, app.status, Rect(16, H - 34.0f, W - 32, 16), p.alert, 11.5f, 600, 0.4f, Align::Left);
}

// ---------------------------------------------------------------------------
//  绘制：游戏世界
// ---------------------------------------------------------------------------
struct TouchBtns {
    Rect boost, shield, missile, exit_btn;
};

TouchBtns touch_buttons(float W, float H) {
    TouchBtns t;
    t.boost = Rect(W - 106, H - 104, 90, 90);
    t.shield = Rect(W - 192, H - 110, 62, 62);
    t.missile = Rect(W - 106, H - 192, 62, 62);
    t.exit_btn = Rect(W * 0.5f - 32.0f, 4.0f, 64.0f, 26.0f);
    return t;
}

void draw_heart_pips(Ui& ui, float x, float y, int hearts, int slots, Color full, Color empty,
                     float s = 14.0f, float gap = 4.0f) {
    for (int i = 0; i < slots; ++i) {
        const Rect r(x + i * (s + gap), y, s, s);
        ui.fill_rect(r, i < hearts ? full : empty, s * 0.34f);
    }
}

void draw_world(Ui& ui, App& app, const std::vector<FrameSnake>& fs, const ef::Palette& p) {
    const float W = ui.width(), H = ui.height();
    const float z = app.cam_zoom;
    const float cx = W * 0.5f, cy = H * 0.5f;
    const std::vector<sn::Food>& foods = app.is_client() ? app.view_foods : app.world.foods;
    const std::vector<sn::Item>& items = cur_items(app);
    const std::vector<sn::Missile>& missiles = cur_missiles(app);
    const sn::Mode mode = cur_mode(app);

    ui.clear(p.dark ? Color::hex(0x070709) : Color::hex(0xD8DBE2));

    // 可见世界范围（用于裁剪）
    const float wx0 = app.cam_x - cx / z - 40.0f, wx1 = app.cam_x + cx / z + 40.0f;
    const float wy0 = app.cam_y - cy / z - 40.0f, wy1 = app.cam_y + cy / z + 40.0f;

    ui.push_transform(Transform{Vec2(cx - app.cam_x * z, cy - app.cam_y * z), z, 0.0f, Vec2(0, 0)});

    const float AW = sn::kArenaW, AH = sn::kArenaH;
    const Rect arena(0, 0, AW, AH);
    const Color arena_bg = p.dark ? Color::hex(0x0E1015) : Color::hex(0xF3F4F6);
    const Color grid_c = p.dark ? Color::hex(0xFFFFFF).with_alpha(11) : Color::hex(0x000000).with_alpha(12);
    const Color grid_c2 = p.dark ? Color::hex(0xFFFFFF).with_alpha(22) : Color::hex(0x000000).with_alpha(22);
    ui.fill_rect(arena, arena_bg);

    // 测绘网格（每 100 一条细线，每 500 一条粗线）
    const float gx0 = std::floor(std::max(wx0, 0.0f) / 100.0f) * 100.0f;
    for (float gx = gx0; gx <= std::min(wx1, AW); gx += 100.0f) {
        const bool major = ((int)std::lround(gx) % 500) == 0;
        ui.draw_line(gx, std::max(0.0f, wy0), gx, std::min(AH, wy1), major ? grid_c2 : grid_c, 1.0f / z);
    }
    const float gy0 = std::floor(std::max(wy0, 0.0f) / 100.0f) * 100.0f;
    for (float gy = gy0; gy <= std::min(wy1, AH); gy += 100.0f) {
        const bool major = ((int)std::lround(gy) % 500) == 0;
        ui.draw_line(std::max(0.0f, wx0), gy, std::min(AW, wx1), gy, major ? grid_c2 : grid_c, 1.0f / z);
    }

    // 战区边界：外发光 + 双线 + 四角角括号
    ui.stroke_rect(arena, p.action.with_alpha(34), 0.0f, 10.0f / z);
    ui.stroke_rect(arena, p.action.with_alpha(165), 0.0f, 2.4f / z);
    ui.stroke_rect(Rect(12.0f / z, 12.0f / z, AW - 24.0f / z, AH - 24.0f / z),
                   p.action.with_alpha(55), 0.0f, 1.0f / z);
    ef::corner_brackets(ui, Rect(28.0f / z, 28.0f / z, AW - 56.0f / z, AH - 56.0f / z),
                        p.action.with_alpha(200), 44.0f, 4.0f / z, 0.0f, 1.0f);

    // ---- 太空逃亡：安全区 / 辐射区 ----
    if (mode == sn::Mode::Escape) {
        float zx, zy, zw, zh;
        cur_zone(app, zx, zy, zw, zh);
        const Color rad = Color::hex(0xC81414);
        ui.fill_rect(Rect(0.0f, 0.0f, AW, zy), fade(rad, 0.27f));
        ui.fill_rect(Rect(0.0f, zy + zh, AW, AH - (zy + zh)), fade(rad, 0.27f));
        ui.fill_rect(Rect(0.0f, zy, zx, zh), fade(rad, 0.27f));
        ui.fill_rect(Rect(zx + zw, zy, AW - (zx + zw), zh), fade(rad, 0.27f));
        const Color gc = Color::hex(0x2FE08A);
        ui.stroke_rect(Rect(zx, zy, zw, zh), fade(gc, 0.90f), 0.0f, 3.0f / z);
        ui.stroke_rect(Rect(zx + 12.0f / z, zy + 12.0f / z, zw - 24.0f / z, zh - 24.0f / z),
                       fade(gc, 0.25f), 0.0f, 1.2f / z);
        ui.stroke_rect(Rect(zx - 10.0f / z, zy - 10.0f / z, zw + 20.0f / z, zh + 20.0f / z),
                       fade(rad, 0.55f), 0.0f, 2.0f / z);
    }

    // ---- 加速圈（画在光点下层）----
    for (const auto& it : items) {
        if (it.type != sn::ItemType::BoostRing) continue;
        if (it.p.x + it.r < wx0 || it.p.x - it.r > wx1 || it.p.y + it.r < wy0 || it.p.y - it.r > wy1) continue;
        const float a = it.ttl < 6.0f ? 0.4f + 0.6f * std::fabs(std::sin(ui.time() * 7.0f + it.age)) : 1.0f;
        const Color c = Color::hex(sn::item_color(sn::ItemType::BoostRing));
        ui.fill_circle(it.p.x, it.p.y, it.r, fade(c, 0.11f * a));
        for (int k = 0; k < 20; ++k) {
            const float ang = k * 0.31415926f + ui.time() * 0.35f;
            const float r0 = it.r - ((k % 5 == 0) ? 14.0f : 7.0f);
            ui.draw_line(it.p.x + std::cos(ang) * r0, it.p.y + std::sin(ang) * r0,
                         it.p.x + std::cos(ang) * it.r, it.p.y + std::sin(ang) * it.r,
                         fade(c, 0.85f * a), 2.2f / z);
        }
        Style gs;
        gs.font_size = 12.0f;
        gs.font_weight = 700;
        gs.align = Align::Center;
        gs.valign = VAlign::Middle;
        ui.draw_text("加速圈", Rect(it.p.x - 40.0f, it.p.y - 10.0f, 80.0f, 20.0f), fade(c, 0.85f * a), gs);
    }

    // ---- 光点（视野裁剪）----
    for (const auto& f : foods) {
        if (f.p.x < wx0 || f.p.x > wx1 || f.p.y < wy0 || f.p.y > wy1) continue;
        if (f.kind == 2) {
            // 星星：更大更亮，带旋转十字
            const Color c = Color::hex(0xFFE24A);
            const float tw = 0.75f + 0.25f * std::sin(ui.time() * 8.0f + f.p.x * 0.05f);
            ui.fill_circle(f.p.x, f.p.y, f.r * 2.6f, fade(c, 0.22f));
            ui.fill_circle(f.p.x, f.p.y, f.r, c);
            for (int k = 0; k < 4; ++k) {
                const float ang = k * 1.5708f + ui.time() * 1.4f;
                ui.draw_line(f.p.x - std::cos(ang) * f.r * 1.9f * tw, f.p.y - std::sin(ang) * f.r * 1.9f * tw,
                             f.p.x + std::cos(ang) * f.r * 1.9f * tw, f.p.y + std::sin(ang) * f.r * 1.9f * tw,
                             fade(c, 0.7f), 1.6f / z);
            }
            ui.fill_circle(f.p.x, f.p.y, f.r * 0.45f, Color::white().with_alpha(220));
            continue;
        }
        const Color c = snake_color(f.color);
        ui.fill_circle(f.p.x, f.p.y, f.r * 2.2f, fade(c, 0.16f));
        ui.fill_circle(f.p.x, f.p.y, f.r, c);
        ui.fill_circle(f.p.x - f.r * 0.26f, f.p.y - f.r * 0.26f, f.r * 0.34f, Color::white().with_alpha(150));
    }

    // ---- 道具（拾取物 / 宝箱）----
    for (const auto& it : items) {
        if (it.type == sn::ItemType::BoostRing) continue;
        if (it.p.x + 60.0f < wx0 || it.p.x - 60.0f > wx1 || it.p.y + 60.0f < wy0 || it.p.y - 60.0f > wy1) continue;
        float a = 1.0f;
        if (it.ttl < 5.0f) a = 0.45f + 0.55f * std::fabs(std::sin(ui.time() * 8.0f + it.age));
        const float pulse = 1.0f + 0.06f * std::sin(ui.time() * 5.0f + it.age * 2.0f);
        const Color c = Color::hex(sn::item_color(it.type));
        const float r = it.r * pulse;
        Style gs;
        gs.font_size = it.type == sn::ItemType::Crate ? 18.0f : 14.0f;
        gs.font_weight = 700;
        gs.align = Align::Center;
        gs.valign = VAlign::Middle;
        if (it.type == sn::ItemType::Crate) {
            const Rect b(it.p.x - r, it.p.y - r, r * 2.0f, r * 2.0f);
            ui.fill_circle(it.p.x, it.p.y, r * 1.6f, fade(c, 0.16f * a));
            ef::fill_cut_rect(ui, b, fade(Color::hex(0x2E2408), 0.94f * a), 7.0f, ef::Cut::BothRight);
            ef::stroke_cut_rect(ui, b, fade(c, a), 7.0f, ef::Cut::BothRight, 2.4f / z);
            // 横向警示条
            ef::hazard_stripe(ui, Rect(b.x + 4.0f, b.y + r * 0.5f, b.w - 8.0f, 3.0f), 3.0f);
            ui.draw_text(sn::item_glyph(it.type), b, fade(c.lighten(0.2f), a), gs);
        } else {
            ui.fill_circle(it.p.x, it.p.y, r * 1.75f, fade(c, 0.15f * a));
            const Rect b(it.p.x - r, it.p.y - r, r * 2.0f, r * 2.0f);
            ui.fill_rect(b, fade(Color::hex(0x101218), 0.86f * a), 5.0f);
            ui.stroke_rect(Rect(b.x + 1.0f / z, b.y + 1.0f / z, b.w - 2.0f / z, b.h - 2.0f / z),
                           fade(c, a), 4.0f, 2.2f / z);
            ui.draw_text(sn::item_glyph(it.type), b, fade(c.lighten(0.18f), a), gs);
        }
    }

    // ---- 导弹 ----
    for (const auto& m : missiles) {
        if (m.p.x < wx0 || m.p.x > wx1 || m.p.y < wy0 || m.p.y > wy1) continue;
        const Color mc = snake_color(m.color);
        ui.draw_line(m.p.x - m.dir.x * 34.0f, m.p.y - m.dir.y * 34.0f, m.p.x, m.p.y, fade(mc, 0.45f), 5.0f / z);
        ui.fill_circle(m.p.x, m.p.y, 8.0f, Color::hex(0xFF5A2A));
        ui.fill_circle(m.p.x, m.p.y, 5.0f, Color::hex(0xFFE24A));
        ui.fill_circle(m.p.x + m.dir.x * 2.0f, m.p.y + m.dir.y * 2.0f, 2.4f, Color::white());
    }

    // ---- 加速拖尾粒子 ----
    for (const auto& pt : app.parts) {
        const float a = pt.life / pt.max;
        ui.fill_circle(pt.p.x, pt.p.y, pt.r * (0.5f + a * 0.6f), fade(pt.c, 0.42f * a));
    }

    // ---- 蛇：先画其他蛇，再画自己（本机永远在最上层）----
    const int n = (int)fs.size();
    const bool teams = mode == sn::Mode::Teams;
    const Color edge = p.dark ? Color::hex(0x050608) : Color::hex(0x17191E);
    for (int pass = 0; pass < 2; ++pass) {
        for (int i = 0; i < n; ++i) {
            const FrameSnake& s = fs[i];
            const bool is_me = s.id == app.local_id;
            if (!s.alive) continue;
            if (pass == 0 && is_me) continue;
            if (pass == 1 && !is_me) continue;
            if (!s.body || s.body->empty()) continue;
            if (s.head.x < wx0 - 460 || s.head.x > wx1 + 460 || s.head.y < wy0 - 460 || s.head.y > wy1 + 460) continue;

            const std::vector<sn::V2>& b = *s.body;
            const size_t m = b.size();
            const bool invuln = (s.flags & SF_INVULN) != 0;
            const float inv = invuln ? (0.45f + 0.55f * std::fabs(std::sin(ui.time() * 17.0f))) : 1.0f;
            const Color base = snake_color(s.color);
            const Color col = invuln ? fade(base, inv) : base;
            // 不无敌时轮廓用 100% 不透明：raster_circle 对不透明色走整行快填，比半透明逐像素混合快数倍
            const Color outl = invuln ? fade(edge, 0.92f * inv) : edge;
            const Color teamc = teams ? team_color(s.team) : base;

            // 尾部渐细
            auto seg_r = [&](size_t k) -> float {
                if (m <= 6) return s.radius;
                const float t = (float)k / (float)(m - 1);
                const float taper = t > 0.62f ? 1.0f - 0.46f * ((t - 0.62f) / 0.38f) : 1.0f;
                return s.radius * taper;
            };

            // 小火箭尾焰
            if ((s.flags & SF_ROCKET) && s.boosting) {
                const sn::V2 d(std::cos(s.angle), std::sin(s.angle));
                const float fx = s.head.x - d.x * s.radius * 0.9f, fy = s.head.y - d.y * s.radius * 0.9f;
                const float fl = 0.75f + 0.25f * std::sin(ui.time() * 30.0f);
                ui.fill_circle(fx, fy, s.radius * 1.15f * fl, Color::hex(0xFF7A1A).with_alpha(150));
                ui.fill_circle(fx, fy, s.radius * 0.7f * fl, Color::hex(0xFFE24A).with_alpha(220));
            }

            if (s.boosting) ui.fill_circle(s.head.x, s.head.y, s.radius * 1.85f, fade(base, 0.18f));
            if (is_me) ui.fill_circle(s.head.x, s.head.y, s.radius * 1.8f, fade(base, 0.10f));
            if (teams) ui.fill_circle(s.head.x, s.head.y, s.radius + 5.0f, fade(teamc, 0.95f * inv));

            // 身体：每 2~3 个采样点画一个圆（采样间距 0.33r，叠起来仍然连续），长蛇再抽稀
            const size_t stride = std::max<size_t>(2, (m + 319) / 320);
            // 视野剔除：只画落在可见区域（含半径余量）里的节点。长蛇大半截在屏幕外时省掉大量填充
            const float cull = s.radius * 1.5f + 10.0f;
            const float bx0 = wx0 - cull, bx1 = wx1 + cull, by0 = wy0 - cull, by1 = wy1 + cull;
            auto vis = [&](const sn::V2& q) {
                return q.x >= bx0 && q.x <= bx1 && q.y >= by0 && q.y <= by1;
            };
            for (size_t k = 0; k < m; k += stride) {
                if (!vis(b[k])) continue;
                ui.fill_circle(b[k].x, b[k].y, seg_r(k) + 2.2f, outl);
            }
            if ((m - 1) % stride != 0 && vis(b[m - 1])) ui.fill_circle(b[m - 1].x, b[m - 1].y, seg_r(m - 1) + 2.2f, outl);
            for (size_t k = 0; k < m; k += stride) {
                if (!vis(b[k])) continue;
                ui.fill_circle(b[k].x, b[k].y, seg_r(k), col);
            }
            if ((m - 1) % stride != 0 && vis(b[m - 1])) ui.fill_circle(b[m - 1].x, b[m - 1].y, seg_r(m - 1), col);

            // 亮色鳞片条纹（蛇皮纹理，随身体节点交替）
            for (size_t k = stride; k < m; k += stride * 3) {
                if (!vis(b[k])) continue;
                ui.fill_circle(b[k].x, b[k].y, seg_r(k) * 0.46f, fade(base.lighten(0.32f), 0.5f * inv));
            }

            // 眼睛（朝向前方）
            const sn::V2 d(std::cos(s.angle), std::sin(s.angle));
            const sn::V2 pp(-d.y, d.x);
            for (int side = -1; side <= 1; side += 2) {
                const float ex = s.head.x + d.x * s.radius * 0.34f + pp.x * s.radius * 0.44f * side;
                const float ey = s.head.y + d.y * s.radius * 0.34f + pp.y * s.radius * 0.44f * side;
                ui.fill_circle(ex, ey, s.radius * 0.33f, invuln ? fade(Color::white(), inv) : Color::white());
                ui.fill_circle(ex + d.x * s.radius * 0.11f, ey + d.y * s.radius * 0.11f, s.radius * 0.17f,
                               invuln ? fade(edge, inv) : edge);
            }

            // 护盾 / 头盔触发：能量罩
            if (s.flags & SF_SHIELD) {
                const Color sc = Color::hex(0x35C8FF);
                const float pr = s.radius * 2.05f + 4.0f + 2.0f * std::sin(ui.time() * 10.0f);
                ui.fill_circle(s.head.x, s.head.y, pr, fade(sc, 0.15f));
                for (int k = 0; k < 14; ++k) {
                    const float ang = k * 0.4488f + ui.time() * 2.4f;
                    ui.draw_line(s.head.x + std::cos(ang) * pr, s.head.y + std::sin(ang) * pr,
                                 s.head.x + std::cos(ang) * (pr + 5.0f), s.head.y + std::sin(ang) * (pr + 5.0f),
                                 fade(sc, 0.9f), 2.2f / z);
                }
            }
            // 磁铁：吸附场
            if (s.flags & SF_MAGNET) {
                const Color mc = Color::hex(sn::item_color(sn::ItemType::Magnet));
                const float pr = sn::kMagnetRadius * (0.9f + 0.06f * std::sin(ui.time() * 3.0f + s.id));
                ui.fill_circle(s.head.x, s.head.y, pr, fade(mc, 0.045f));
                for (int k = 0; k < 28; ++k) {
                    const float ang = k * 0.2244f - ui.time() * 0.9f;
                    ui.fill_circle(s.head.x + std::cos(ang) * pr, s.head.y + std::sin(ang) * pr, 2.6f, fade(mc, 0.55f));
                }
            }
            // 蘑菇：粉色膨胀光环
            if (s.aux & AF_MUSH) {
                const float pr = s.radius + 9.0f + 4.0f * std::sin(ui.time() * 6.0f + s.id);
                ui.fill_circle(s.head.x, s.head.y, pr, Color::hex(0xFF7AB8).with_alpha(46));
            }
        }
    }
    ui.pop_transform();

    // ---- 名字标签（屏幕坐标，保证任何缩放下都可读）----
    for (const auto& s : fs) {
        if (!s.alive) continue;
        if (s.aux & AF_MINION) continue;   // 小蛇不显示名字，避免刷屏
        const Vec2 sp = world_to_screen(app, s.head, W, H);
        if (sp.x < -90 || sp.x > W + 90 || sp.y < -50 || sp.y > H + 50) continue;
        const bool is_me = s.id == app.local_id;
        std::string nm = roster_name(app, s.id);
        if (is_me) nm = "◆ " + nm;
        const float ty = sp.y - s.radius * z - 18.0f;
        const float tw = ui.text_width(nm, 12.5f, 700) + 16.0f;
        Color label_c = is_me ? p.action : p.ink;
        if (teams) label_c = team_color(s.team).lighten(0.15f);
        if (s.flags & SF_BOUNTY) label_c = Color::hex(0xFFD24A);
        ui.fill_rect(Rect(sp.x - tw * 0.5f, ty - 10.0f, tw, 20.0f),
                     p.dark ? Color::hex(0x000000).with_alpha(130) : Color::hex(0xFFFFFF).with_alpha(170), 3.0f);
        if ((s.flags & SF_BOUNTY) || teams) {
            // 名字左侧的小标记：盗宝蛇金冠 / 队伍色块
            const Color mark = (s.flags & SF_BOUNTY) ? Color::hex(0xFFD24A) : team_color(s.team);
            ui.fill_rect(Rect(sp.x - tw * 0.5f + 3.0f, ty - 4.0f, 7.0f, 8.0f), mark, 2.0f);
        }
        Style ls;
        ls.font_size = 12.5f;
        ls.font_weight = 700;
        ls.align = Align::Center;
        ls.valign = VAlign::Middle;
        ui.draw_text(nm, Rect(sp.x - tw * 0.5f, ty - 10.0f, tw, 20.0f), label_c, ls);
        // 太空逃亡：名字上方生命之心
        if (mode == sn::Mode::Escape) {
            const int hs = std::clamp(s.hearts, 0, sn::kMaxHearts);
            const float hy = ty - 20.0f;
            const float hw = hs * 9.0f;
            for (int k = 0; k < hs; ++k)
                ui.fill_rect(Rect(sp.x - hw * 0.5f + k * 9.0f, hy, 6.0f, 6.0f), Color::hex(0xFF5A6A), 2.0f);
        }
    }
}

// ---------------------------------------------------------------------------
//  绘制：HUD（桌面）
// ---------------------------------------------------------------------------
void draw_buff_chips(Ui& ui, float& x, float y, const FrameSnake* me, const ef::Palette& p, float font = 10.0f) {
    if (!me) return;
    auto add = [&](const std::string& t, Color bg, Color fg, float wpad = 18.0f) {
        const float w = ui.text_width(t, font, 700) + wpad;
        chip(ui, Rect(x, y, w, 19.0f), t, bg, fg, font);
        x += w + 5.0f;
    };
    if (me->flags & SF_SHIELD) add("无敌中", Color::hex(0x1FA8E8), Color::white());
    if (me->flags & SF_ROCKET) add("小火箭", Color::hex(0xC85A18), Color::white());
    if (me->flags & SF_MAGNET) add("磁铁", Color::hex(0xB83A52), Color::white());
    if (me->aux & AF_MUSH) add("蘑菇", Color::hex(0xC24A86), Color::white());
    if (me->shield_held > 0) add("护盾×" + std::to_string(me->shield_held) + "  Q", p.surface_sunken, p.info);
    if (me->missiles > 0) add("导弹×" + std::to_string(me->missiles) + "  E", p.surface_sunken, p.alert);
    if (me->revives > 0) add("复活卡×" + std::to_string(me->revives), p.surface_sunken, p.success);
    if (me->helmets > 0) add("头盔×" + std::to_string(me->helmets), p.surface_sunken, p.info);
}

void draw_hud(Ui& ui, App& app, const std::vector<FrameSnake>& fs, const ef::Palette& p) {
    const float W = ui.width(), H = ui.height();
    const FrameSnake* me = nullptr;
    for (const auto& s : fs) if (s.id == app.local_id) { me = &s; break; }
    const sn::Mode mode = cur_mode(app);
    const bool clock = cur_time_limit(app) > 0.0f;
    const bool teams = mode == sn::Mode::Teams;
    const std::vector<sn::Item>& items = cur_items(app);

    ef::hazard_stripe(ui, Rect(0, 0, W, 5.0f), 5.0f);

    // ---- 左上：分数 / 长度 / 击杀 ----
    const Rect sp(28, 24, 430, 86);
    ef::fill_cut_rect(ui, sp, p.surface_raised.with_alpha(236), ef::kCutMd, ef::Cut::BottomRight);
    ef::stroke_cut_rect(ui, sp, p.line, ef::kCutMd, ef::Cut::BottomRight, 1.0f);
    {
        char buf[32];
        std::snprintf(buf, sizeof(buf), "%d", me ? (int)me->score : 0);
        ef::stat(ui, Rect(sp.x + 18, sp.y + 10, 128, 64), buf, "分数", &p.action);
        std::snprintf(buf, sizeof(buf), "%d", me ? (int)me->length : 0);
        ef::stat(ui, Rect(sp.x + 150, sp.y + 10, 128, 64), buf, "长度", &p.data);
        std::snprintf(buf, sizeof(buf), "%d", me ? me->kills : 0);
        ef::stat(ui, Rect(sp.x + 282, sp.y + 10, 128, 64), buf, "击杀", &p.alert);
    }
    ef::tracked_text(ui, std::string("MODE  //  ") + sn::mode_name(mode) + "   ·   AI " + difficulty_label(app.difficulty),
                     Rect(sp.x + 4, sp.y + sp.h + 7.0f, 520, 14), p.ink_tertiary, 9.5f, 600, 1.3f, Align::Left);
    {
        float bx = sp.x + 4.0f;
        float by = sp.y + sp.h + 26.0f;
        if (mode == sn::Mode::Bounty && me) {
            const std::string t = "欢乐币 " + std::to_string(me->coins);
            const float w = ui.text_width(t, 11.0f, 700) + 18.0f;
            chip(ui, Rect(bx, by, w, 20.0f), t, Color::hex(0xC89A18), Color::hex(0x1A1402), 11.0f);
            bx += w + 5.0f;
        }
        draw_buff_chips(ui, bx, by, me, p, 10.0f);
    }

    // ---- 顶部居中：计时 / 队伍分 / 存活 ----
    if (mode == sn::Mode::Teams) {
        const Rect tc(W * 0.5f - 182.0f, 20.0f, 364.0f, 64.0f);
        ef::fill_cut_rect(ui, tc, p.surface_raised.with_alpha(238), ef::kCutMd, ef::Cut::BottomRight);
        ef::stroke_cut_rect(ui, tc, p.line, ef::kCutMd, ef::Cut::BottomRight, 1.0f);
        for (int t = 0; t < 3; ++t) {
            const Rect cell(tc.x + 10.0f + t * 116.0f, tc.y + 8.0f, 108.0f, 34.0f);
            const Color c = team_color(t);
            ui.fill_rect(cell, c.with_alpha(t == 0 ? 34 : (t == 1 ? 30 : 30)), 3.0f);
            ui.fill_rect(Rect(cell.x, cell.y, 4.0f, cell.h), c);
            char buf[24];
            std::snprintf(buf, sizeof(buf), "%d", (int)cur_team_score(app, t));
            Style ns;
            ns.font_size = 11.0f;
            ns.font_weight = 700;
            ns.align = Align::Left;
            ns.valign = VAlign::Middle;
            ui.draw_text(team_name(t), Rect(cell.x + 10, cell.y, 40, cell.h), c.lighten(0.15f), ns);
            Style vs;
            vs.font_size = 17.0f;
            vs.font_weight = 700;
            vs.align = Align::Right;
            vs.valign = VAlign::Middle;
            ui.draw_text(buf, Rect(cell.right() - 64, cell.y, 56, cell.h), p.ink, vs);
        }
        const std::string sub = "先到 " + std::to_string((int)sn::kTeamGoal) + (clock ? "   ·   剩余 " + fmt_time(cur_time_left(app)) : "");
        ef::tracked_text(ui, sub, Rect(tc.x, tc.y + 45.0f, tc.w, 13.0f), p.ink_tertiary, 9.5f, 600, 1.2f, Align::Center);
    } else if (clock) {
        const Rect tc(W * 0.5f - 86.0f, 20.0f, 172.0f, 56.0f);
        ef::fill_cut_rect(ui, tc, p.surface_raised.with_alpha(238), ef::kCutSm, ef::Cut::BottomRight);
        ef::stroke_cut_rect(ui, tc, p.line, ef::kCutSm, ef::Cut::BottomRight, 1.0f);
        Style ts;
        ts.font_size = 24.0f;
        ts.font_weight = 700;
        ts.align = Align::Center;
        ts.valign = VAlign::Middle;
        const bool low = cur_time_left(app) <= 15.0f && !cur_finished(app);
        ui.draw_text(fmt_time(cur_time_left(app)), Rect(tc.x, tc.y + 2.0f, tc.w, 32.0f),
                     low ? p.alert : p.ink, ts);
        std::string sub = sn::mode_short(mode);
        if (mode == sn::Mode::Challenge && app.world.bonus_time && !app.is_client()) sub = "BONUS x2";
        if (mode == sn::Mode::Escape) {
            int alive = 0, total = 0;
            for (const auto& s : fs) {
                if (s.aux & AF_MINION) continue;
                ++total;
                if (s.alive && !(s.aux & AF_OUT)) ++alive;
            }
            sub = "存活 " + std::to_string(alive) + "/" + std::to_string(total);
        }
        ef::tracked_text(ui, sub, Rect(tc.x, tc.y + 34.0f, tc.w, 14.0f), p.ink_tertiary, 9.5f, 600, 1.3f, Align::Center);
        if (mode == sn::Mode::Escape) {
            draw_heart_pips(ui, tc.x + tc.w * 0.5f - 5.0f * 15.0f * 0.5f + 0.0f, tc.y + 62.0f, me ? me->hearts : 0,
                            sn::kMaxHearts, Color::hex(0xFF4D5E), p.ink.with_alpha(30), 11.0f, 4.0f);
        }
    } else {
        const Rect tc(W * 0.5f - 78.0f, 20.0f, 156.0f, 32.0f);
        ef::fill_cut_rect(ui, tc, p.surface_raised.with_alpha(230), ef::kCutSm, ef::Cut::BottomRight);
        ef::tracked_text(ui, "ENDLESS  //  无尽", Rect(tc.x, tc.y, tc.w, tc.h), p.ink_secondary, 10.5f, 600, 1.5f,
                         Align::Center);
    }

    // ---- 右上：排行榜 ----
    std::vector<const FrameSnake*> rank;
    rank.reserve(fs.size());
    for (const auto& s : fs) if (!(s.aux & AF_MINION)) rank.push_back(&s);
    std::sort(rank.begin(), rank.end(), [](const FrameSnake* a, const FrameSnake* b) {
        if (a->score != b->score) return a->score > b->score;
        return a->alive && !b->alive;
    });
    const int rows = std::min<int>((int)rank.size(), 5);
    const Rect lb(W - 28.0f - 256.0f, 24.0f, 256.0f, 42.0f + rows * 26.0f + 8.0f);
    ef::fill_cut_rect(ui, lb, p.surface_raised.with_alpha(236), ef::kCutMd, ef::Cut::TopRight);
    ef::stroke_cut_rect(ui, lb, p.line, ef::kCutMd, ef::Cut::TopRight, 1.0f);
    ef::tracked_text(ui, "RANKING  //  排行", Rect(lb.x + 14, lb.y + 10, 200, 14), p.ink_tertiary, 9.5f, 600, 1.4f,
                     Align::Left);
    for (int i = 0; i < rows; ++i) {
        const FrameSnake& s = *rank[i];
        const bool is_me = s.id == app.local_id;
        const Rect row(lb.x + 6.0f, lb.y + 30.0f + i * 26.0f, lb.w - 12.0f, 24.0f);
        if (is_me) {
            ui.fill_rect(row, fade(p.action, 0.18f), 2.0f);
            ui.fill_rect(Rect(row.x, row.y, 2.5f, row.h), p.action);
        }
        char rk[8];
        std::snprintf(rk, sizeof(rk), "%02d", i + 1);
        Style rs;
        rs.font_size = 11.0f;
        rs.font_weight = 700;
        rs.align = Align::Left;
        rs.valign = VAlign::Middle;
        ui.draw_text(rk, Rect(row.x + 8, row.y, 26, row.h), is_me ? p.action : p.ink_tertiary, rs);
        ui.fill_rect(Rect(row.x + 34, row.y + 8, 8, 8), teams ? team_color(s.team) : snake_color(s.color));
        Style ns;
        ns.font_size = 13.0f;
        ns.font_weight = 600;
        ns.align = Align::Left;
        ns.valign = VAlign::Middle;
        ui.draw_text(roster_name(app, s.id), Rect(row.x + 48, row.y, 122, row.h), is_me ? p.ink : p.ink_secondary, ns);
        Style sc;
        sc.font_size = 13.0f;
        sc.font_weight = 700;
        sc.align = Align::Right;
        sc.valign = VAlign::Middle;
        ui.draw_text(std::to_string((int)s.score), Rect(row.right() - 72, row.y, 62, row.h), is_me ? p.action : p.ink, sc);
    }

    // ---- 左下：雷达小地图 ----
    const Rect mm(28, H - 24 - 138, 188, 138);
    ef::fill_cut_rect(ui, mm, p.surface_raised.with_alpha(232), ef::kCutSm, ef::Cut::TopRight);
    ef::stroke_cut_rect(ui, mm, p.line, ef::kCutSm, ef::Cut::TopRight, 1.0f);
    const Rect inner(mm.x + 10, mm.y + 23, mm.w - 20, mm.h - 33);
    ui.fill_rect(inner, p.surface_sunken);
    {
        const float msx = inner.w / sn::kArenaW, msy = inner.h / sn::kArenaH;
        const std::vector<sn::Food>& mfoods = app.is_client() ? app.view_foods : app.world.foods;
        for (size_t i = 0; i < mfoods.size(); i += 3) {
            ui.fill_rect(Rect(inner.x + mfoods[i].p.x * msx - 0.75f, inner.y + mfoods[i].p.y * msy - 0.75f, 1.5f, 1.5f),
                         fade(snake_color(mfoods[i].color), 0.55f));
        }
        if (mode == sn::Mode::Escape) {
            float zx, zy, zw, zh;
            cur_zone(app, zx, zy, zw, zh);
            ui.stroke_rect(Rect(inner.x + zx * msx, inner.y + zy * msy, zw * msx, zh * msy), Color::hex(0x2FE08A),
                           0.0f, 1.2f);
        }
        for (const auto& it : items) {
            if (it.type == sn::ItemType::BoostRing) continue;
            const Color c = Color::hex(sn::item_color(it.type));
            ui.fill_rect(Rect(inner.x + it.p.x * msx - 2.0f, inner.y + it.p.y * msy - 2.0f, 4.0f, 4.0f), c, 1.0f);
        }
        for (const auto& s : fs) {
            if (!s.alive) continue;
            if (s.aux & AF_MINION) continue;
            const float px_ = inner.x + s.head.x * msx, py_ = inner.y + s.head.y * msy;
            const bool is_me = s.id == app.local_id;
            ui.fill_circle(px_, py_, is_me ? 3.6f : 2.6f,
                           (s.flags & SF_BOUNTY) ? Color::hex(0xFFD24A) : (teams ? team_color(s.team) : snake_color(s.color)));
            if (is_me) {
                const float rr = 5.2f + 1.3f * std::fabs(std::sin(ui.time() * 4.0f));
                ui.stroke_rect(Rect(px_ - rr, py_ - rr, rr * 2.0f, rr * 2.0f), p.action, rr, 1.4f);
            }
        }
    }
    ef::tracked_text(ui, "RADAR  //  战区", Rect(mm.x + 10, mm.y + 4, 160, 14), p.ink_tertiary, 9.0f, 600, 1.3f,
                     Align::Left);

    // ---- 右下：操作提示 ----
    const char* hint = (mode == sn::Mode::Escape)
        ? "鼠标 转向  ·  左键 / 空格 加速  ·  Q 护盾  ·  E 导弹  ·  ESC 返回"
        : "鼠标 转向  ·  左键 / 空格 加速  ·  Q 护盾  ·  ESC 返回";
    ef::tracked_text(ui, hint, Rect(W - 28 - 560, H - 40, 560, 16), p.ink_tertiary, 11.0f, 600, 0.8f, Align::Right);

    // ---- 顶部居中：战报 ----
    float fy = clock || mode == sn::Mode::Teams ? 96.0f : 62.0f;
    if (mode == sn::Mode::Escape) fy = 118.0f;
    for (size_t i = 0; i < app.feed.size() && i < 4; ++i) {
        const FeedLine& fl = app.feed[i];
        const float a = ef::detail::clamp01(fl.t / 0.6f) * (i == 0 ? 1.0f : 0.82f);
        const Color tc = fl.kind == 1 ? p.action : (fl.kind == 2 ? p.alert : p.ink);
        const float tw = ui.text_width(fl.text, 14.0f, 600) + 28.0f;
        const Rect pill(W * 0.5f - tw * 0.5f, fy, tw, 26.0f);
        ui.fill_rect(pill, fade(p.surface_raised, 0.88f * a), 3.0f);
        ui.stroke_rect(Rect(pill.x + 0.5f, pill.y + 0.5f, pill.w - 1.0f, pill.h - 1.0f),
                       fade(fl.kind == 1 ? p.action : p.line, 0.75f * a), 3.0f, 1.0f);
        Style fs_;
        fs_.font_size = 14.0f;
        fs_.font_weight = 600;
        fs_.align = Align::Center;
        fs_.valign = VAlign::Middle;
        ui.draw_text(fl.text, pill, fade(tc, a), fs_);
        fy += 30.0f;
    }

    // ---- 阵亡遮罩 + 重生进度 ----
    const bool alive = me && me->alive;
    if (!alive && !cur_finished(app)) {
        ui.fill_rect(Rect(0, 0, W, H), fade(p.surface, 0.62f));
        const bool out = me && (me->aux & AF_OUT);
        const Rect dp(W * 0.5f - 236.0f, H * 0.5f - 110.0f, 472.0f, 220.0f);
        ef::fill_cut_rect(ui, dp, p.surface_raised, ef::kCutLg, ef::Cut::TopRight);
        ef::stroke_cut_rect(ui, dp, p.line_strong, ef::kCutLg, ef::Cut::TopRight, 1.0f);
        ef::hazard_stripe(ui, Rect(dp.x, dp.y, dp.w - ef::kCutLg, 9.0f), 9.0f);
        ef::tracked_text(ui, out ? "SIGNAL LOST  //  SPECTATING" : "SIGNAL LOST  //  K.I.A.",
                         Rect(dp.x + 30, dp.y + 24, 320, 14), p.alert, 10.5f, 700, 1.6f, Align::Left);
        Style ts;
        ts.font_size = 34.0f;
        ts.font_weight = 700;
        ts.align = Align::Left;
        ts.valign = VAlign::Middle;
        ui.draw_text(out ? "已出局" : "已阵亡", Rect(dp.x + 28, dp.y + 42, 260, 46), p.ink, ts);

        std::string sub;
        if (out) sub = "观战中 · 等待其余玩家决出胜负";
        else if (app.last_killer_wall || app.last_killer.empty())
            sub = app.last_killer_wall ? "撞上了战区边界" : "重新部署中";
        else
            sub = "被 " + app.last_killer + " 吞噬";
        Style ss;
        ss.font_size = 15.0f;
        ss.align = Align::Left;
        ss.valign = VAlign::Middle;
        ui.draw_text(sub, Rect(dp.x + 30, dp.y + 94, 410, 24), p.ink_secondary, ss);

        if (!app.is_client() && !out) {
            const sn::Snake* ws = app.world.find(app.local_id);
            const float left = ws ? std::max(0.0f, ws->respawn) : 0.0f;
            const float prog = 1.0f - std::clamp(left / sn::kRespawnTime, 0.0f, 1.0f);
            ef::progress_bar(ui, Rect(dp.x + 30, dp.y + 148, dp.w - 60, 8), prog, p.action, p.line);
            char buf[64];
            std::snprintf(buf, sizeof(buf), "重生倒计时  %.1fs", left);
            ef::tracked_text(ui, buf, Rect(dp.x + 30, dp.y + 166, 400, 16), p.ink_tertiary, 10.5f, 600, 1.3f,
                             Align::Left);
        } else if (!out) {
            ef::loading_bar(ui, Rect(dp.x + 30, dp.y + 148, dp.w - 60, 8), 0.0f, true);
            ef::tracked_text(ui, "等待房主重新部署…", Rect(dp.x + 30, dp.y + 166, 400, 16), p.ink_tertiary, 10.5f,
                             600, 1.3f, Align::Left);
        } else {
            ef::tracked_text(ui, "ESC 返回主菜单", Rect(dp.x + 30, dp.y + 160, 400, 16), p.ink_tertiary, 13.0f, 600,
                             1.0f, Align::Left);
        }
    }
}

// ---------------------------------------------------------------------------
//  绘制：HUD（触屏紧凑版）
// ---------------------------------------------------------------------------
void draw_touch_circle_button(Ui& ui, const Rect& r, const std::string& glyph, const std::string& sub,
                              Color bg, Color fg, bool enabled, float fontSize = 21.0f) {
    const float a = enabled ? 1.0f : 0.35f;
    ui.fill_circle(r.cx(), r.cy(), r.w * 0.5f, fade(bg.darken(0.25f), 0.9f * a));
    ui.fill_circle(r.cx(), r.cy(), r.w * 0.5f - 3.0f, fade(bg, 0.92f * a));
    Style gs;
    gs.font_size = fontSize;
    gs.font_weight = 700;
    gs.align = Align::Center;
    gs.valign = VAlign::Middle;
    ui.draw_text(glyph, Rect(r.x, r.y + (sub.empty() ? 0.0f : -11.0f), r.w, r.h), fade(fg, a), gs);
    if (!sub.empty()) {
        Style ss;
        ss.font_size = 9.5f;
        ss.font_weight = 700;
        ss.align = Align::Center;
        ss.valign = VAlign::Middle;
        ui.draw_text(sub, Rect(r.x, r.y + r.h * 0.5f + 9.0f, r.w, 13.0f), fade(fg, 0.85f * a), ss);
    }
}

void draw_hud_touch(Ui& ui, App& app, const std::vector<FrameSnake>& fs, const ef::Palette& p) {
    const float W = ui.width(), H = ui.height();
    const FrameSnake* me = nullptr;
    for (const auto& s : fs) if (s.id == app.local_id) { me = &s; break; }
    const sn::Mode mode = cur_mode(app);
    const bool clock = cur_time_limit(app) > 0.0f;
    const std::vector<sn::Item>& items = cur_items(app);
    const TouchBtns tb = touch_buttons(W, H);

    ef::hazard_stripe(ui, Rect(0, 0, W, 4.0f), 4.0f);

    // 左上：分数 / 长度 / 击杀
    const Rect sp(8, 8, 230, 46);
    ef::fill_cut_rect(ui, sp, p.surface_raised.with_alpha(230), ef::kCutSm, ef::Cut::BottomRight);
    ef::stroke_cut_rect(ui, sp, p.line, ef::kCutSm, ef::Cut::BottomRight, 1.0f);
    auto mini_stat = [&](float x, const char* label, int val, Color c) {
        Style ls;
        ls.font_size = 9.5f;
        ls.font_weight = 600;
        ls.align = Align::Left;
        ls.valign = VAlign::Middle;
        ui.draw_text(label, Rect(x, sp.y + 4.0f, 64.0f, 12.0f), p.ink_tertiary, ls);
        Style vs;
        vs.font_size = 16.0f;
        vs.font_weight = 700;
        vs.align = Align::Left;
        vs.valign = VAlign::Middle;
        ui.draw_text(std::to_string(val), Rect(x, sp.y + 18.0f, 74.0f, 22.0f), c, vs);
    };
    mini_stat(sp.x + 8.0f, "分数", me ? (int)me->score : 0, p.action);
    mini_stat(sp.x + 82.0f, "长度", me ? (int)me->length : 0, p.data);
    mini_stat(sp.x + 154.0f, "击杀", me ? me->kills : 0, p.alert);

    // 第二行：模式 / 时间 / 存活 / 欢乐币 / 队伍分
    {
        std::string line = sn::mode_name(mode);
        if (clock) line += "  " + fmt_time(cur_time_left(app));
        if (mode == sn::Mode::Escape) {
            int alive = 0, total = 0;
            for (const auto& s : fs) {
                if (s.aux & AF_MINION) continue;
                ++total;
                if (s.alive && !(s.aux & AF_OUT)) ++alive;
            }
            line += "  存活 " + std::to_string(alive) + "/" + std::to_string(total);
        }
        if (mode == sn::Mode::Bounty && me) line += "  欢乐币 " + std::to_string(me->coins);
        if (mode == sn::Mode::Challenge && !app.is_client() && app.world.bonus_time) line += "  BONUS x2";
        ef::tracked_text(ui, line, Rect(10.0f, sp.y + sp.h + 5.0f, 360.0f, 14.0f),
                         clock && cur_time_left(app) <= 15.0f && !cur_finished(app) ? p.alert : p.ink_secondary,
                         10.5f, 600, 0.8f, Align::Left);
    }
    // 生命之心 / 队伍分 / buff 条
    float bx = 10.0f, by = sp.y + sp.h + 23.0f;
    if (mode == sn::Mode::Escape) {
        draw_heart_pips(ui, bx, by + 2.0f, me ? me->hearts : 0, sn::kMaxHearts, Color::hex(0xFF4D5E),
                        p.ink.with_alpha(34), 13.0f, 4.0f);
        bx += sn::kMaxHearts * 17.0f + 4.0f;
    }
    if (mode == sn::Mode::Teams) {
        for (int t = 0; t < 3; ++t) {
            const std::string s = std::string(team_name(t)) + " " + std::to_string((int)cur_team_score(app, t));
            const float w = ui.text_width(s, 10.0f, 700) + 14.0f;
            chip(ui, Rect(bx, by, w, 18.0f), s, team_color(t).with_alpha(50), team_color(t).lighten(0.2f), 10.0f);
            bx += w + 4.0f;
        }
    }
    draw_buff_chips(ui, bx, by, me, p, 9.5f);

    // 右上：排行 top 3
    {
        std::vector<const FrameSnake*> rank;
        for (const auto& s : fs) if (!(s.aux & AF_MINION)) rank.push_back(&s);
        std::sort(rank.begin(), rank.end(), [](const FrameSnake* a, const FrameSnake* b) {
            if (a->score != b->score) return a->score > b->score;
            return a->alive && !b->alive;
        });
        const int rows = std::min<int>((int)rank.size(), 3);
        const Rect lb(W - 8.0f - 160.0f, 8.0f, 160.0f, 16.0f + rows * 18.0f + 4.0f);
        ui.fill_rect(lb, p.surface_raised.with_alpha(225), 4.0f);
        ui.stroke_rect(Rect(lb.x + 0.5f, lb.y + 0.5f, lb.w - 1.0f, lb.h - 1.0f), p.line, 4.0f, 1.0f);
        ef::tracked_text(ui, "RANKING  //  排行", Rect(lb.x + 8.0f, lb.y + 2.0f, 140.0f, 12.0f), p.ink_tertiary,
                         8.5f, 600, 1.0f, Align::Left);
        for (int i = 0; i < rows; ++i) {
            const FrameSnake& s = *rank[i];
            const bool is_me = s.id == app.local_id;
            const Rect row(lb.x + 4.0f, lb.y + 15.0f + i * 18.0f, lb.w - 8.0f, 17.0f);
            if (is_me) ui.fill_rect(row, fade(p.action, 0.16f), 2.0f);
            Style ns;
            ns.font_size = 10.5f;
            ns.font_weight = 600;
            ns.align = Align::Left;
            ns.valign = VAlign::Middle;
            ui.fill_rect(Rect(row.x + 2.0f, row.y + 5.0f, 7.0f, 7.0f),
                         mode == sn::Mode::Teams ? team_color(s.team) : snake_color(s.color), 1.0f);
            ui.draw_text(roster_name(app, s.id), Rect(row.x + 12.0f, row.y, 92.0f, row.h),
                         is_me ? p.ink : p.ink_secondary, ns);
            Style vs;
            vs.font_size = 10.5f;
            vs.font_weight = 700;
            vs.align = Align::Right;
            vs.valign = VAlign::Middle;
            ui.draw_text(std::to_string((int)s.score), Rect(row.right() - 44.0f, row.y, 42.0f, row.h),
                         is_me ? p.action : p.ink, vs);
        }
    }

    // 左下：雷达
    const Rect mm(8.0f, H - 8.0f - 76.0f, 108.0f, 76.0f);
    ef::fill_cut_rect(ui, mm, p.surface_raised.with_alpha(225), ef::kCutSm, ef::Cut::TopRight);
    ef::stroke_cut_rect(ui, mm, p.line, ef::kCutSm, ef::Cut::TopRight, 1.0f);
    const Rect inner(mm.x + 6.0f, mm.y + 6.0f, mm.w - 12.0f, mm.h - 12.0f);
    ui.fill_rect(inner, p.surface_sunken, 2.0f);
    {
        const float msx = inner.w / sn::kArenaW, msy = inner.h / sn::kArenaH;
        if (mode == sn::Mode::Escape) {
            float zx, zy, zw, zh;
            cur_zone(app, zx, zy, zw, zh);
            ui.stroke_rect(Rect(inner.x + zx * msx, inner.y + zy * msy, zw * msx, zh * msy), Color::hex(0x2FE08A),
                           0.0f, 1.0f);
        }
        for (const auto& it : items) {
            if (it.type == sn::ItemType::BoostRing) continue;
            const Color c = Color::hex(sn::item_color(it.type));
            ui.fill_rect(Rect(inner.x + it.p.x * msx - 1.4f, inner.y + it.p.y * msy - 1.4f, 2.8f, 2.8f), c, 0.8f);
        }
        for (const auto& s : fs) {
            if (!s.alive || (s.aux & AF_MINION)) continue;
            const bool is_me = s.id == app.local_id;
            const float px_ = inner.x + s.head.x * msx, py_ = inner.y + s.head.y * msy;
            ui.fill_circle(px_, py_, is_me ? 2.8f : 1.9f,
                           (s.flags & SF_BOUNTY) ? Color::hex(0xFFD24A) : (mode == sn::Mode::Teams ? team_color(s.team) : snake_color(s.color)));
            if (is_me) {
                const float rr = 4.2f + 1.0f * std::fabs(std::sin(ui.time() * 4.0f));
                ui.stroke_rect(Rect(px_ - rr, py_ - rr, rr * 2.0f, rr * 2.0f), p.action, rr, 1.2f);
            }
        }
    }

    // 退出按钮（顶部居中）
    {
        const Rect eb = tb.exit_btn;
        ui.fill_rect(eb, p.surface_raised.with_alpha(210), 4.0f);
        ui.stroke_rect(Rect(eb.x + 0.5f, eb.y + 0.5f, eb.w - 1.0f, eb.h - 1.0f), p.line, 4.0f, 1.0f);
        Style es;
        es.font_size = 11.5f;
        es.font_weight = 700;
        es.align = Align::Center;
        es.valign = VAlign::Middle;
        ui.draw_text("退出", eb, p.ink_secondary, es);
    }

    // 右下：操作按钮
    {
        const bool on = app.touch_boost;
        draw_touch_circle_button(ui, tb.boost, "加速", on ? "ON" : "点按切换",
                                 on ? p.action : p.surface_raised.lighten(0.08f), on ? p.on_action : p.ink, true, 19.0f);
        if (me && (me->shield_held > 0 || (me->flags & SF_SHIELD))) {
            const bool ready = me->shield_held > 0 && !(me->flags & SF_SHIELD);
            draw_touch_circle_button(ui, tb.shield, "护盾",
                                     (me->flags & SF_SHIELD) ? "生效中" : ("×" + std::to_string(me->shield_held)),
                                     ready ? Color::hex(0x1FA8E8) : p.surface_sunken.lighten(0.1f), Color::white(), ready, 15.0f);
        }
        if (me && me->missiles > 0) {
            draw_touch_circle_button(ui, tb.missile, "导弹", "×" + std::to_string(me->missiles),
                                     Color::hex(0xFF5A2A), Color::white(), true, 15.0f);
        }
    }

    // 浮动摇杆指示：按下处画圆环，手指偏离处画实心圆点（提示此刻的转向意图）
    {
        const Input& cin = ui.raw_input();
        for (int i = 0; i < 4; ++i) {
            if (!app.steer[i].active) continue;
            const Input::TouchPoint& tp = cin.touches[i];
            const float ax = app.steer[i].anchor.x, ay = app.steer[i].anchor.y;
            ui.fill_circle(ax, ay, 34.0f, fade(p.ink, 0.07f));
            ui.stroke_rect(Rect(ax - 34.0f, ay - 34.0f, 68.0f, 68.0f), fade(p.ink, 0.32f), 34.0f, 1.6f);
            sn::V2 d(tp.x - ax, tp.y - ay);
            const float dl = sn::len(d);
            if (dl > 12.0f) {
                const sn::V2 n = d * (std::min(dl, 34.0f) / dl);
                ui.fill_circle(ax + n.x, ay + n.y, 11.0f, fade(p.action, 0.85f));
            }
        }
    }

    // 顶部居中战报（2 行）
    {
        float fy = 38.0f;
        for (size_t i = 0; i < app.feed.size() && i < 2; ++i) {
            const FeedLine& fl = app.feed[i];
            const float a = ef::detail::clamp01(fl.t / 0.6f);
            const Color tc = fl.kind == 1 ? p.action : (fl.kind == 2 ? p.alert : p.ink);
            const float tw = std::min(ui.text_width(fl.text, 12.0f, 600) + 22.0f, W - 380.0f);
            const Rect pill(W * 0.5f - tw * 0.5f, fy, tw, 22.0f);
            ui.fill_rect(pill, fade(p.surface_raised, 0.86f * a), 3.0f);
            Style fs_;
            fs_.font_size = 12.0f;
            fs_.font_weight = 600;
            fs_.align = Align::Center;
            fs_.valign = VAlign::Middle;
            ui.draw_text(fl.text, pill, fade(tc, a), fs_);
            fy += 25.0f;
        }
    }

    // 阵亡 / 出局提示
    const bool alive = me && me->alive;
    if (!alive && !cur_finished(app)) {
        const bool out = me && (me->aux & AF_OUT);
        ui.fill_rect(Rect(0, 0, W, H), fade(p.surface, 0.5f));
        const float pw = 330.0f, ph = 132.0f;
        const Rect dp(W * 0.5f - pw * 0.5f, H * 0.5f - ph * 0.5f, pw, ph);
        ef::fill_cut_rect(ui, dp, p.surface_raised, ef::kCutMd, ef::Cut::TopRight);
        ef::stroke_cut_rect(ui, dp, p.line_strong, ef::kCutMd, ef::Cut::TopRight, 1.0f);
        ef::hazard_stripe(ui, Rect(dp.x, dp.y, dp.w - ef::kCutMd, 6.0f), 6.0f);
        Style ts;
        ts.font_size = 24.0f;
        ts.font_weight = 700;
        ts.align = Align::Left;
        ts.valign = VAlign::Middle;
        ui.draw_text(out ? "已出局 · 观战中" : "已阵亡", Rect(dp.x + 20.0f, dp.y + 14.0f, pw - 40.0f, 34.0f),
                     p.ink, ts);
        Style ss;
        ss.font_size = 12.0f;
        ss.align = Align::Left;
        ss.valign = VAlign::Middle;
        std::string sub = out ? "等待其余玩家决出胜负" : (app.last_killer_wall || app.last_killer.empty()
                                                         ? "重新部署中…" : "被 " + app.last_killer + " 吞噬");
        ui.draw_text(sub, Rect(dp.x + 21.0f, dp.y + 50.0f, pw - 42.0f, 20.0f), p.ink_secondary, ss);
        if (!out) {
            if (!app.is_client()) {
                const sn::Snake* ws = app.world.find(app.local_id);
                const float left = ws ? std::max(0.0f, ws->respawn) : 0.0f;
                ef::progress_bar(ui, Rect(dp.x + 20.0f, dp.y + 84.0f, pw - 40.0f, 7.0f),
                                 1.0f - std::clamp(left / sn::kRespawnTime, 0.0f, 1.0f), p.action, p.line);
                ef::tracked_text(ui, "重生倒计时  " + std::to_string(left).substr(0, 3) + "s",
                                 Rect(dp.x + 20.0f, dp.y + 98.0f, pw - 40.0f, 15.0f), p.ink_tertiary, 10.0f, 600, 1.0f,
                                 Align::Left);
            } else {
                ef::loading_bar(ui, Rect(dp.x + 20.0f, dp.y + 84.0f, pw - 40.0f, 7.0f), 0.0f, true);
            }
        }
    }
}

// ---------------------------------------------------------------------------
//  结算面板
// ---------------------------------------------------------------------------
void draw_result(Ui& ui, App& app, const std::vector<FrameSnake>& fs, const ef::Palette& p) {
    const float W = ui.width(), H = ui.height();
    const bool compact = app.touch || H < 540.0f;
    const sn::Mode mode = cur_mode(app);
    const float pw = std::min(560.0f, W - 16.0f);
    const float ph = std::min(compact ? 344.0f : 440.0f, H - 12.0f);
    const Rect dp(W * 0.5f - pw * 0.5f, H * 0.5f - ph * 0.5f, pw, ph);

    ui.fill_rect(Rect(0, 0, W, H), fade(p.surface, 0.74f));
    ef::fill_cut_rect(ui, dp, p.surface_raised, ef::kCutLg, ef::Cut::TopRight);
    ef::stroke_cut_rect(ui, dp, p.line_strong, ef::kCutLg, ef::Cut::TopRight, 1.0f);
    ef::hazard_stripe(ui, Rect(dp.x, dp.y, dp.w - ef::kCutLg, compact ? 7.0f : 9.0f), compact ? 7.0f : 9.0f);
    ef::tracked_text(ui, "MISSION COMPLETE  //  对局结束", Rect(dp.x + 24.0f, dp.y + (compact ? 14.0f : 22.0f), 360.0f, 14.0f),
                     p.action, 10.0f, 700, 1.5f, Align::Left);
    {
        Style ts;
        ts.font_size = compact ? 24.0f : 30.0f;
        ts.font_weight = 700;
        ts.align = Align::Left;
        ts.valign = VAlign::Middle;
        ui.draw_text(sn::mode_name(mode), Rect(dp.x + 24.0f, dp.y + (compact ? 28.0f : 40.0f), 320.0f, 36.0f), p.ink, ts);
    }
    // 胜者
    {
        const int wt = cur_winner_team(app);
        const int wid = cur_winner(app);
        std::string wtext;
        if (wt >= 0) {
            wtext = std::string("获胜队伍：") + team_name(wt) + "   " + std::to_string((int)cur_team_score(app, wt)) + " 分";
        } else if (wid >= 0) {
            wtext = "胜者：" + roster_name(app, wid);
        } else {
            wtext = "本局平局";
        }
        Style ws;
        ws.font_size = compact ? 14.0f : 16.0f;
        ws.font_weight = 700;
        ws.align = Align::Left;
        ws.valign = VAlign::Middle;
        ui.draw_text(wtext, Rect(dp.x + 24.0f, dp.y + (compact ? 64.0f : 82.0f), pw - 48.0f, 24.0f),
                     wt >= 0 ? team_color(wt).lighten(0.15f) : p.action, ws);
    }
    // 前五名
    {
        std::vector<const FrameSnake*> rank;
        for (const auto& s : fs) if (!(s.aux & AF_MINION)) rank.push_back(&s);
        std::sort(rank.begin(), rank.end(), [](const FrameSnake* a, const FrameSnake* b) { return a->score > b->score; });
        const int rows = std::min<int>((int)rank.size(), compact ? 5 : 6);
        float ry = dp.y + (compact ? 92.0f : 118.0f);
        const float rh = compact ? 24.0f : 28.0f;
        for (int i = 0; i < rows; ++i) {
            const FrameSnake& s = *rank[i];
            const bool is_me = s.id == app.local_id;
            const Rect row(dp.x + 20.0f, ry, pw - 40.0f, rh - 2.0f);
            if (is_me) {
                ui.fill_rect(row, fade(p.action, 0.16f), 2.0f);
                ui.fill_rect(Rect(row.x, row.y, 2.5f, row.h), p.action);
            }
            char rk[8];
            std::snprintf(rk, sizeof(rk), "%02d", i + 1);
            Style rs;
            rs.font_size = compact ? 11.0f : 12.5f;
            rs.font_weight = 700;
            rs.align = Align::Left;
            rs.valign = VAlign::Middle;
            ui.draw_text(rk, Rect(row.x + 8.0f, row.y, 28.0f, row.h), i == 0 ? p.action : p.ink_tertiary, rs);
            ui.fill_rect(Rect(row.x + 36.0f, row.y + row.h * 0.5f - 4.0f, 8.0f, 8.0f),
                         mode == sn::Mode::Teams ? team_color(s.team) : snake_color(s.color));
            Style ns;
            ns.font_size = compact ? 12.5f : 14.0f;
            ns.font_weight = 600;
            ns.align = Align::Left;
            ns.valign = VAlign::Middle;
            ui.draw_text(roster_name(app, s.id), Rect(row.x + 52.0f, row.y, row.w - 190.0f, row.h),
                         is_me ? p.ink : p.ink_secondary, ns);
            Style ks;
            ks.font_size = compact ? 11.0f : 12.0f;
            ks.align = Align::Right;
            ks.valign = VAlign::Middle;
            ui.draw_text("击杀 " + std::to_string(s.kills), Rect(row.right() - 150.0f, row.y, 70.0f, row.h),
                         p.ink_tertiary, ks);
            Style sc;
            sc.font_size = compact ? 12.5f : 14.0f;
            sc.font_weight = 700;
            sc.align = Align::Right;
            sc.valign = VAlign::Middle;
            ui.draw_text(std::to_string((int)s.score), Rect(row.right() - 74.0f, row.y, 70.0f, row.h),
                         is_me ? p.action : p.ink, sc);
            ry += rh;
        }
    }
    // 按钮
    {
        const float bh = compact ? 40.0f : 46.0f;
        const float by = dp.bottom() - bh - (compact ? 14.0f : 22.0f);
        if (!app.is_client()) {
            if (ef::button(ui, HID("res-again"), "再来一局", Rect(dp.x + 24.0f, by, compact ? 150.0f : 170.0f, bh),
                           ef::ButtonVariant::Action, false, compact ? 15.0f : 16.0f)) {
                if (app.is_host) host_start_game(app);
                else start_offline(app);
                return;
            }
            if (ef::button(ui, HID("res-menu"), "返回主菜单", Rect(dp.x + 24.0f + (compact ? 158.0f : 180.0f), by,
                                                              compact ? 130.0f : 146.0f, bh),
                           ef::ButtonVariant::Control, false, compact ? 14.0f : 15.0f)) {
                leave_to_menu(app, app.is_host ? "房间已关闭" : "");
                return;
            }
        } else {
            ef::tracked_text(ui, "等待房主再来一局…", Rect(dp.x + 24.0f, by, 240.0f, bh), p.ink_tertiary, 11.5f, 600,
                             0.8f, Align::Left);
            if (ef::button(ui, HID("res-leave"), "离开房间", Rect(dp.right() - 24.0f - 130.0f, by, 130.0f, bh),
                           ef::ButtonVariant::Control, false, compact ? 14.0f : 15.0f)) {
                leave_to_menu(app, "已离开房间");
                return;
            }
        }
    }
}

// ---------------------------------------------------------------------------
//  游戏帧：输入 / 网络 / 模拟 / 渲染
// ---------------------------------------------------------------------------
void draw_game(Ui& ui, App& app, float dt) {
    const float W = ui.width(), H = ui.height();
    const ef::Palette p = ef::palette(ui.theme());
    const Input& in = ui.raw_input();

    if (in.key_pressed[KEY_ESC]) {
        if (app.is_client()) leave_to_menu(app, "已离开房间");
        else if (app.is_host) leave_to_menu(app, "房间已关闭");
        else leave_to_menu(app, "已返回主菜单");
        return;
    }

    const bool client_mode = app.is_client();
    const bool finished = cur_finished(app);
    uint8_t action = 0;
    bool boost = false;
    sn::V2 want_dir = app.last_dir;

    if (app.touch) {
        const TouchBtns tb = touch_buttons(W, H);
        // 按钮是否真的显示（没有道具时不占手势区，避免按到空白角落却转不了向）
        bool has_shield_btn = false, has_missile_btn = false;
        if (app.is_client()) {
            for (const auto& vs : app.view) if (vs.id == app.local_id) {
                has_shield_btn = vs.shield_held > 0;
                has_missile_btn = vs.missiles > 0;
            }
        } else if (const sn::Snake* ws = app.world.find(app.local_id)) {
            has_shield_btn = ws->shield_held > 0;
            has_missile_btn = ws->missiles > 0;
        }
        // 多指操作：每根手指独立处理。按下的位置决定它是「按钮手指」还是「摇杆手指」；
        // 摇杆手指的按下点就是圆心，拖动向量 = 当前触点 - 圆心，超过死区后即改变朝向。
        // 这样左右手拇指都能在舒服的位置操作，右手点加速 / 护盾 / 导弹也不影响转向。
        for (int i = 0; i < 4; ++i) {
            const Input::TouchPoint& tp = in.touches[i];
            if (!tp.down && !tp.pressed) {
                app.steer[i].active = false;
                continue;
            }
            if (tp.pressed) {
                if (tb.boost.contains(tp.x, tp.y)) {
                    app.touch_boost = !app.touch_boost;
                } else if (has_shield_btn && tb.shield.contains(tp.x, tp.y)) {
                    action |= 1;
                } else if (has_missile_btn && tb.missile.contains(tp.x, tp.y)) {
                    action |= 2;
                } else if (tb.exit_btn.contains(tp.x, tp.y)) {
                    if (app.is_client()) leave_to_menu(app, "已离开房间");
                    else if (app.is_host) leave_to_menu(app, "房间已关闭");
                    else leave_to_menu(app, "已返回主菜单");
                    return;
                } else {
                    app.steer[i].active = true;
                    app.steer[i].anchor = sn::V2(tp.x, tp.y);
                }
            }
            if (tp.down && app.steer[i].active) {
                const sn::V2 d(tp.x - app.steer[i].anchor.x, tp.y - app.steer[i].anchor.y);
                if (sn::len2(d) > 12.0f * 12.0f) app.last_dir = sn::norm(d);
            }
            if (!tp.down) app.steer[i].active = false;
        }
        want_dir = app.last_dir;
        boost = app.touch_boost;
    } else {
        const sn::V2 d(in.mouse.x - W * 0.5f, in.mouse.y - H * 0.5f);
        if (sn::len2(d) > 9.0f) app.last_dir = sn::norm(d);
        want_dir = app.last_dir;
        boost = in.down[0] || in.key_down[KEY_SPACE];
        if (in.key_pressed['Q']) action |= 1;
        if (in.key_pressed['E']) action |= 2;
    }

    if (client_mode) {
        client_pump(app);
        if (app.screen != SCR_GAME) return;
        app.pending_action |= action;
        app.send_timer -= dt;
        if (app.send_timer <= 0.0f) {
            app.send_timer = 1.0f / 30.0f;
            const uint8_t act = app.pending_action;
            app.pending_action = 0;
            send_client_input(app, want_dir, boost, act);
        }
        smooth_view(app, dt);
        if (app.client.state() == net::Client::State::Connected) app.client.conn().flush();
    } else {
        if (app.is_host) host_net_poll(app);
        if (!finished) {
            if (sn::Snake* me = app.world.find(app.local_id)) {
                if (me->alive) app.world.set_input(app.local_id, want_dir, boost, action);
            }
            if (app.is_host) {
                for (auto& pr : app.peers) {
                    if (!pr.ready) continue;
                    app.world.set_input(pr.id, pr.dir, pr.boost, pr.action);
                    pr.action = 0;
                }
            }
            const int steps = dt > 0.028f ? 2 : 1;
            for (int i = 0; i < steps; ++i) {
                app.world.update(dt / steps);
                for (const auto& n : app.world.news) {
                    push_feed(app, n, 0, 5.0f);
                    if (app.is_host && app.snap_news.size() < 4) app.snap_news.push_back(n);
                }
                for (const auto& ev : app.world.events) {
                    push_event(app, ev.victim, ev.killer, app.local_id, ev.kind, ev.value);
                    if (app.is_host && app.snap_events.size() < 12) app.snap_events.push_back(ev);
                }
            }
            if (app.world.roster_changed) {
                app.world.roster_changed = false;
                build_world_roster(app);
                send_roster_to_peers(app);
            }
        }
        if (app.is_host) {
            app.snap_timer -= dt;
            if (app.snap_timer <= 0.0f) {
                app.snap_timer = 0.05f;
                const std::string snap = build_snapshot(app, app.snap_events);
                app.snap_events.clear();
                app.snap_news.clear();
                for (auto& pr : app.peers)
                    if (pr.ready && pr.conn && !pr.conn->dead) pr.conn->queue(MSG_SNAPSHOT, snap);
            }
            for (auto& pr : app.peers) if (pr.conn) pr.conn->flush();
        }
    }

    // ---- 汇总渲染描述 + 相机 ----
    std::vector<FrameSnake> fs;
    gather_snakes(app, fs);
    update_camera(app, fs, dt, W, H);

    // 加速拖尾粒子（纯表现层）
    static uint32_t fx_state = 0x1234567u;
    auto fx = [&](float range) -> float {
        fx_state = fx_state * 1664525u + 1013904223u;
        return ((fx_state >> 8) & 0xFFFF) / 65535.0f * range;
    };
    app.part_timer -= dt;
    if (app.part_timer <= 0.0f) {
        app.part_timer = 0.03f;
        for (const auto& s : fs) {
            if (!s.alive || !s.boosting || !s.body || s.body->empty()) continue;
            if (app.parts.size() >= 140) break;
            Particle pt;
            pt.p = s.body->back();
            pt.v = sn::V2(-std::cos(s.angle) * 26.0f + fx(44.0f) - 22.0f,
                          -std::sin(s.angle) * 26.0f + fx(44.0f) - 22.0f);
            pt.max = pt.life = 0.42f;
            pt.r = 2.6f + fx(2.4f);
            pt.c = (cur_mode(app) == sn::Mode::Teams) ? team_color(s.team) : snake_color(s.color);
            app.parts.push_back(pt);
        }
    }
    for (size_t i = 0; i < app.parts.size();) {
        Particle& pt = app.parts[i];
        pt.life -= dt;
        if (pt.life <= 0.0f) {
            app.parts[i] = app.parts.back();
            app.parts.pop_back();
        } else {
            pt.p += pt.v * dt;
            pt.v = pt.v * 0.94f;
            ++i;
        }
    }
    // 战报计时
    for (size_t i = 0; i < app.feed.size();) {
        app.feed[i].t -= dt;
        if (app.feed[i].t <= 0.0f) app.feed.erase(app.feed.begin() + (std::ptrdiff_t)i);
        else ++i;
    }

    draw_world(ui, app, fs, p);
    if (app.touch) draw_hud_touch(ui, app, fs, p);
    else draw_hud(ui, app, fs, p);
    if (cur_finished(app)) {
        draw_result(ui, app, fs, p);
        if (app.screen != SCR_GAME) return;
    }
    ui.request_animation_frame();
}

}  // namespace

// ---------------------------------------------------------------------------
//  --selftest：无窗口自检（六种模式模拟 + 真实房主/客户端联机回环）
// ---------------------------------------------------------------------------
int run_selftest() {
    // ---- 1) 六种模式模拟稳定性 ----
    const int kModes = 6;
    for (int mi = 0; mi < kModes; ++mi) {
        const sn::Mode mode = (sn::Mode)mi;
        sn::World w;
        w.seed(20260101u + (uint32_t)mi * 977u);
        w.set_mode(mode);
        w.set_difficulty(sn::Difficulty::Normal);
        w.add_snake(0, "HOST", 0, sn::Kind::Player, 0);
        const int ai = mode == sn::Mode::Escape ? 19 : 12;
        int seq = 1;
        for (int i = 0; i < ai; ++i)
            w.add_snake(100 + i, kBotNames[i % 40], 1 + (i % 7), sn::Kind::Bot,
                        mode == sn::Mode::Teams ? (seq++ % 3) : 0);
        w.reset_food();
        const int steps = 1500;   // 25 秒
        for (int f = 0; f < steps; ++f) {
            const float t = f / 60.0f;
            const sn::V2 dir(std::cos(t * 0.9f + mi), std::sin(t * 0.9f + mi));
            w.set_input(0, dir, (f % 240) < 40, (uint8_t)((f % 300 == 0) ? 3 : 0));
            w.update(1.0f / 60.0f);
            if (!std::isfinite(w.snakes[0].pos.x) || !std::isfinite(w.snakes[0].pos.y)) {
                std::printf("FAIL mode %d: non-finite position\n", mi);
                return 1;
            }
        }
        int alive = 0, out = 0;
        for (const auto& s : w.snakes) { if (s.alive) ++alive; if (s.out) ++out; }
        std::printf("mode %d (%s): snakes=%d alive=%d out=%d foods=%d items=%d missiles=%d score0=%d t=%.1f\n",
                    mi, sn::mode_name(mode), (int)w.snakes.size(), alive, out, (int)w.foods.size(),
                    (int)w.items.size(), (int)w.missiles.size(), (int)w.snakes[0].score, w.time);
        if (w.foods.empty()) { std::printf("FAIL mode %d: no food\n", mi); return 1; }
        // 道具确实生成过
        if (w.items.empty()) {
            std::printf("FAIL mode %d: no items\n", mi);
            return 1;
        }
    }

    // ---- 1b) 限时模式跑满，确认时间到自动结算；团战先到 4000 分获胜 ----
    {
        sn::World w;
        w.seed(7);
        w.set_mode(sn::Mode::Timed);
        w.add_snake(0, "A", 0, sn::Kind::Player, 0);
        w.add_snake(1, "B", 1, sn::Kind::Bot, 0);
        w.reset_food();
        int guard = 0;
        while (!w.finished && guard < 60 * 200) { w.set_input(0, sn::V2(1, 0.3f), false); w.update(1.0f / 60.0f); ++guard; }
        if (!w.finished) { std::printf("FAIL timed: not finished after %.1fs\n", w.time); return 1; }
        std::printf("timed finish ok: t=%.1f winner=%d score=(%d,%d)\n", w.time, w.winner_id,
                    (int)w.snakes[0].score, (int)w.snakes[1].score);
    }
    {
        sn::World w;
        w.seed(9);
        w.set_mode(sn::Mode::Teams);
        w.add_snake(0, "R", 0, sn::Kind::Player, 0);
        w.add_snake(1, "Y", 1, sn::Kind::Bot, 1);
        w.add_snake(2, "B", 2, sn::Kind::Bot, 2);
        w.reset_food();
        w.team_score[1] = sn::kTeamGoal - 500.0f;
        w.update(1.0f / 60.0f);
        if (w.finished) { std::printf("FAIL teams: finished too early\n"); return 1; }
        // 直接补到目标分并推进一帧
        w.team_score[1] = sn::kTeamGoal + 1.0f;
        w.update(1.0f / 60.0f);
        if (!w.finished || w.winner_team != 1) {
            std::printf("FAIL teams finish: finished=%d team=%d\n", w.finished ? 1 : 0, w.winner_team);
            return 1;
        }
        std::printf("teams finish ok: winner_team=%d\n", w.winner_team);
    }
    // 太空逃亡：把时限压到 1 秒，确认时间到也会正常结算
    {
        sn::World w;
        w.seed(11);
        w.set_mode(sn::Mode::Escape);
        w.add_snake(0, "A", 0, sn::Kind::Player, 0);
        w.add_snake(1, "B", 1, sn::Kind::Bot, 0);
        w.reset_food();
        w.time_limit = 1.0f;
        w.time_left = 1.0f;
        int guard = 0;
        while (!w.finished && guard < 200) { w.update(1.0f / 60.0f); ++guard; }
        if (!w.finished) { std::printf("FAIL escape timeout: not finished\n"); return 1; }
        std::printf("escape finish ok: t=%.2f winner=%d hearts=(%d,%d)\n", w.time, w.winner_id,
                    w.snakes[0].hearts, w.snakes[1].hearts);
    }

    // ---- 2) 联机回环（Bounty 模式，覆盖扩展后的快照） ----
    const uint16_t port = 47655;
    std::string err;
    App host;
    host.name = "HOST";
    host.ai_slider = 6.0f;
    host.mode = sn::Mode::Bounty;
    if (!host.server.start(port, &err)) { std::printf("FAIL server start: %s\n", err.c_str()); return 1; }
    host.online = true;
    host.is_host = true;
    host.screen = SCR_HOST;
    host.roster.push_back(RosterEntry{0, 0, "HOST", true, false});

    App cli;
    cli.name = "CLIENT";
    if (!cli.client.begin("127.0.0.1", port, &err)) { std::printf("FAIL client begin: %s\n", err.c_str()); return 1; }
    cli.online = true;
    cli.is_host = false;
    cli.screen = SCR_JOIN;

    const uint64_t t0 = now_ms();
    bool joined = false;
    while (now_ms() - t0 < 5000) {
        host_net_poll(host);
        client_pump(cli);
        for (auto& pr : host.peers) if (pr.conn) pr.conn->flush();
        if (cli.client.state() == net::Client::State::Connected) cli.client.conn().flush();
        if (cli.roster.size() == 2) { joined = true; break; }
        sleep_ms(5);
    }
    if (!joined) {
        std::printf("FAIL handshake: roster=%d\n", (int)cli.roster.size());
        return 1;
    }
    std::printf("handshake ok: peers=%d roster=%d (%s)\n", (int)host.peers.size(), (int)cli.roster.size(),
                cli.roster[1].name.c_str());

    host_start_game(host);
    bool in_game = false;
    while (now_ms() - t0 < 9000) {
        host_net_poll(host);
        for (auto& pr : host.peers) if (pr.ready) host.world.set_input(pr.id, pr.dir, pr.boost, pr.action);
        host.world.update(1.0f / 60.0f);
        for (const auto& n : host.world.news) if (host.snap_news.size() < 4) host.snap_news.push_back(n);
        for (const auto& ev : host.world.events)
            if (host.snap_events.size() < 12) host.snap_events.push_back(ev);
        host.snap_timer -= 1.0f / 60.0f;
        if (host.snap_timer <= 0.0f) {
            host.snap_timer = 0.05f;
            const std::string snap = build_snapshot(host, host.snap_events);
            host.snap_events.clear();
            host.snap_news.clear();
            for (auto& pr : host.peers)
                if (pr.ready && pr.conn) pr.conn->queue(MSG_SNAPSHOT, snap);
        }
        for (auto& pr : host.peers) if (pr.conn) pr.conn->flush();
        client_pump(cli);
        if (cli.screen == SCR_GAME && !cli.view.empty() && !cli.view_foods.empty() && !cli.view_items.empty()) {
            in_game = true;
            break;
        }
        sleep_ms(8);
    }
    if (!in_game) {
        std::printf("FAIL snapshot: screen=%d view=%d foods=%d items=%d\n", cli.screen, (int)cli.view.size(),
                    (int)cli.view_foods.size(), (int)cli.view_items.size());
        return 1;
    }
    std::printf("game ok: mode=%d snakes=%d view=%d foods(host)=%d items(client)=%d bounty=%d\n",
                (int)host.world.mode, (int)host.world.snakes.size(), (int)cli.view.size(),
                (int)host.world.foods.size(), (int)cli.view_items.size(), cli.view_mode);

    // 3) 客户端掉线 → 它的蛇交给 AI；再跑 15 秒模拟确认稳定
    cli.client.stop();
    for (int i = 0; i < 900; ++i) {
        host_net_poll(host);
        host.world.update(1.0f / 60.0f);
    }
    bool peer_ai = false;
    if (const sn::Snake* s = host.world.find(1)) peer_ai = (s->kind == sn::Kind::Bot);
    std::printf("sim ok: foods=%d peer_ai=%d\n", (int)host.world.foods.size(), peer_ai ? 1 : 0);
    if (!peer_ai) { std::printf("FAIL: 掉线玩家没有转成 AI\n"); return 1; }
    std::printf("SELFTEST OK\n");
    return 0;
}

// ---------------------------------------------------------------------------
//  入口（桌面 / Android 共用同一个运行函数）
// ---------------------------------------------------------------------------
int run_app(WindowConfig cfg, bool touch) {
    Window window(cfg);
    if (!window.ok()) return 1;
    ef::apply(window, true);   // 默认暗色：战场对比度更好

    App app;
    app.win = &window;
    app.dark = true;
    app.touch = touch;

    window.run([&](Ui& ui) {
        const float dt = std::clamp(ui.frame_dt(), 0.0f, 0.05f);
        const ef::Palette p = ef::palette(ui.theme());

        if (app.status_t > 0.0f) {
            app.status_t -= dt;
            if (app.status_t <= 0.0f) app.status.clear();
        }

        switch (app.screen) {
            case SCR_MENU:
                if (app.touch) draw_menu_touch(ui, app, p);
                else draw_menu(ui, app, p);
                break;
            case SCR_HOST:
                host_net_poll(app);
                for (auto& pr : app.peers) if (pr.conn) pr.conn->flush();
                if (app.screen == SCR_HOST) {
                    if (app.touch) draw_host_lobby_touch(ui, app, p);
                    else draw_host_lobby(ui, app, p);
                    if (app.screen == SCR_HOST) ui.request_animation_frame();
                }
                break;
            case SCR_JOIN:
                client_pump(app);
                if (app.client.state() == net::Client::State::Connected) app.client.conn().flush();
                if (app.screen == SCR_JOIN) {
                    if (app.touch) draw_join_screen_touch(ui, app, p);
                    else draw_join_screen(ui, app, p, dt);
                    if (app.screen == SCR_JOIN) ui.request_animation_frame();
                }
                break;
            case SCR_GAME:
                draw_game(ui, app, dt);
                break;
        }
    });
    return 0;
}

#ifdef AINO_PLATFORM_ANDROID
// ---- Android（NativeActivity）：窗口由系统给，android_run 等窗口就绪后回调 ----
static void snake_android_main(aino::detail::AndroidApp* a) {
    aino::WindowConfig cfg;
    cfg.native_surface = a->window;
    // 渲染按「逻辑像素 × 1.5」出图（约 720p 宽度的手机上是 590~620 px 宽），
    // 再由系统放大到屏幕：光栅化像素数只有满物理分辨率的三分之一左右，帧率翻倍以上。
    cfg.render_density = 1.5f;
    cfg.render_max_pixels = 1.1e6f;
    cfg.raw_touch = true;      // 关闭滑动手势判别，多指触点直通游戏
    cfg.anim_fps = 60.0f;
    cfg.ime_java_class = "dev.aino.bridge.AinoImeView";
    cfg.title = "Snake Battle";
    run_app(cfg, true);
}
AINO_ANDROID_MAIN(snake_android_main)
#else
int main(int argc, char** argv) {
    for (int i = 1; i < argc; ++i) {
        if (std::strcmp(argv[i], "--selftest") == 0) return run_selftest();
    }

    const char* touch_env = std::getenv("SNAKE_TOUCH");
    const bool touch_preview = touch_env && *touch_env && std::strcmp(touch_env, "0") != 0;

    WindowConfig cfg;
    cfg.width = touch_preview ? (int)kTouchW : (int)kWinW;
    cfg.height = touch_preview ? (int)kTouchH : (int)kWinH;
    cfg.title = "蛇蛇大作战 · ENDFIELD";
    cfg.resizable = false;
    cfg.center = true;
    cfg.anim_fps = 60.0f;
    return run_app(cfg, touch_preview);
}
#endif
