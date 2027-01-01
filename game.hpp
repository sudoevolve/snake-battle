// ============================================================================
//  snake_battle / game.hpp —— 蛇蛇大作战核心模拟（不依赖 aino 与网络）
//
//  玩法（参考《贪吃蛇大作战》）：
//    · 蛇头持续前进，方向跟随输入；按住加速会消耗长度并沿途掉落光点
//    · 吃掉场地里的光点变长、加分；撞到别人的身体或场地边界就出局
//    · 出局后身体化成光点，击杀者获得分数；短暂倒计时后重生（保留分数）
//    · 六种模式：无尽 / 限时 / 团战（红黄蓝三队，先到 4000 分）/ 赏金（盗宝蛇、
//      欢乐币）/ 太空逃亡（20 人、生命之心、安全区收缩、神秘宝箱、导弹）/
//      挑战（危机增援 + BONUS TIME 双倍得分）
//    · 道具：加速圈（免消耗加速）、小火箭、护盾（手动 5 秒无敌，不防撞墙）、
//      磁铁（自动吸附）、蘑菇（长度临时涨到 500）、欢乐币、复活卡（保留 50%
//      长度复活）、体积转换（分出小蛇）、头盔（自动挡一次伤害）、神秘宝箱
//    · AI 蛇会抢食、抢道具、避障、围杀、用护盾与导弹
//
//  本文件是权威模拟（host / 离线运行），客户端只接收快照做插值渲染。
// ============================================================================
#pragma once

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <deque>
#include <random>
#include <string>
#include <vector>

namespace snake {

struct V2 {
    float x = 0.0f, y = 0.0f;
    V2() = default;
    V2(float x_, float y_) : x(x_), y(y_) {}
    V2 operator+(const V2& o) const { return V2(x + o.x, y + o.y); }
    V2 operator-(const V2& o) const { return V2(x - o.x, y - o.y); }
    V2 operator*(float s) const { return V2(x * s, y * s); }
    V2& operator+=(const V2& o) { x += o.x; y += o.y; return *this; }
    V2& operator-=(const V2& o) { x -= o.x; y -= o.y; return *this; }
};

inline float dot(V2 a, V2 b) { return a.x * b.x + a.y * b.y; }
inline float len2(V2 a) { return dot(a, a); }
inline float len(V2 a) { return std::sqrt(len2(a)); }
inline float dist(V2 a, V2 b) { return len(a - b); }
inline V2 norm(V2 a) {
    const float l = len(a);
    return l > 1e-6f ? V2(a.x / l, a.y / l) : V2(1.0f, 0.0f);
}
inline float wrap_angle(float a) {
    while (a > 3.14159265f) a -= 6.28318531f;
    while (a < -3.14159265f) a += 6.28318531f;
    return a;
}
inline float turn_toward(float cur, float target, float max_step) {
    float d = wrap_angle(target - cur);
    if (d > max_step) d = max_step;
    if (d < -max_step) d = -max_step;
    return cur + d;
}

// ---------------------------------------------------------------------------
//  常量
// ---------------------------------------------------------------------------
inline constexpr float kArenaW      = 5200.0f;   ///< 战区宽（逻辑世界单位）
inline constexpr float kArenaH      = 3600.0f;   ///< 战区高
inline constexpr float kSpeedBase   = 190.0f;    ///< 基础速度（单位/秒）
inline constexpr float kSpeedBoost  = 325.0f;    ///< 加速速度
inline constexpr float kRocketMul   = 1.28f;     ///< 小火箭生效时加速速度倍率
inline constexpr float kStartLength = 150.0f;    ///< 出生长度
inline constexpr float kMinLength   = 158.0f;    ///< 低于此长度无法加速（防止把自己烧没）
inline constexpr float kRespawnTime = 2.6f;      ///< 阵亡到重生的秒数
inline constexpr float kTeamGoal    = 4000.0f;   ///< 团战目标分

// 道具参数
inline constexpr float kShieldTime   = 5.0f;     ///< 护盾无敌时长（秒）
inline constexpr float kRocketTime   = 20.0f;    ///< 小火箭持续时长
inline constexpr float kMagnetTime   = 8.0f;     ///< 磁铁持续时长
inline constexpr float kMushTime     = 10.0f;    ///< 蘑菇持续时长
inline constexpr float kMushLength   = 500.0f;   ///< 蘑菇生效期间的最低长度
inline constexpr float kMagnetRadius = 300.0f;   ///< 磁铁吸附半径
inline constexpr float kReviveKeep   = 0.5f;     ///< 复活卡复活后保留的长度比例
inline constexpr float kBountyReward = 500.0f;   ///< 击杀盗宝蛇奖励
inline constexpr int   kMaxHearts    = 5;        ///< 太空逃亡生命之心上限
inline constexpr int   kEscStartHearts = 3;      ///< 太空逃亡初始生命之心

// 8 套高对比配色，索引写进网络协议与快照（0 = 玩家 / 房主的信号黄）
inline constexpr int kColorCount = 8;
inline constexpr uint32_t kColorHex[kColorCount] = {
    0xFFFA00u,  // 0 信号黄（玩家）
    0x24BAFCu,  // 1 天蓝
    0xFF7A45u,  // 2 橙
    0x9B6BFFu,  // 3 紫
    0x3DE08Au,  // 4 翠绿
    0xFF5CA8u,  // 5 粉
    0xFFB02Eu,  // 6 琥珀
    0x5AE6E0u,  // 7 青
};
// 团战三队配色：红 / 黄 / 蓝
inline constexpr uint32_t kTeamHex[3] = {0xFF4D4D, 0xFFC83D, 0x3D8BFF};

enum class Kind : uint8_t {
    Player = 0,   ///< 本机玩家
    Bot    = 1,   ///< AI 蛇
    Remote = 2,   ///< 局域网里的其他玩家
};

/** @brief AI 难度：影响反应速度、避障距离、抢食视野、加速频率与是否主动围杀。 */
enum class Difficulty : uint8_t {
    Easy = 0,
    Normal = 1,
    Hard = 2,
};

/** @brief 对局模式。 */
enum class Mode : uint8_t {
    Endless   = 0,   ///< 无尽：不设时限，死了就重生
    Timed     = 1,   ///< 限时：3 分钟，时间到按分数排名
    Teams     = 2,   ///< 团战：红黄蓝三队，同队不互杀，先到 4000 分获胜
    Bounty    = 3,   ///< 赏金：击杀盗宝蛇、拾取欢乐币
    Escape    = 4,   ///< 太空逃亡：生命之心、安全区收缩、宝箱、导弹
    Challenge = 5,   ///< 挑战：危机增援 + 最后 45 秒 BONUS TIME 双倍得分
};

inline const char* mode_name(Mode m) {
    switch (m) {
        case Mode::Endless:   return "无尽模式";
        case Mode::Timed:     return "限时模式";
        case Mode::Teams:     return "团战模式";
        case Mode::Bounty:    return "赏金模式";
        case Mode::Escape:    return "太空逃亡";
        case Mode::Challenge: return "挑战模式";
        default:              return "无尽模式";
    }
}
inline const char* mode_short(Mode m) {
    switch (m) {
        case Mode::Endless:   return "无尽";
        case Mode::Timed:     return "限时";
        case Mode::Teams:     return "团战";
        case Mode::Bounty:    return "赏金";
        case Mode::Escape:    return "逃亡";
        case Mode::Challenge: return "挑战";
        default:              return "无尽";
    }
}
/** @brief 模式时限（秒）；0 = 不限时。 */
inline float mode_time_limit(Mode m) {
    switch (m) {
        case Mode::Timed:     return 180.0f;
        case Mode::Teams:     return 300.0f;
        case Mode::Bounty:    return 180.0f;
        case Mode::Escape:    return 240.0f;
        case Mode::Challenge: return 210.0f;
        default:              return 0.0f;
    }
}

/** @brief 道具类型。 */
enum class ItemType : uint8_t {
    BoostRing = 0,   ///< 加速圈：圈内加速不耗长度、不掉豆；不防撞墙
    Rocket    = 1,   ///< 小火箭：20 秒内加速速度提升
    Shield    = 2,   ///< 护盾：拾取后手动开启，5 秒无敌（不防撞墙），最多持有一个
    Magnet    = 3,   ///< 磁铁：自动吸附周围光点 8 秒
    Mushroom  = 4,   ///< 蘑菇：长度临时涨到 500，持续 10 秒后回落
    Coin      = 5,   ///< 欢乐币：直接加 50 分与 50 欢乐币
    Revive    = 6,   ///< 复活卡：死亡时自动消耗，保留 50% 长度复活
    Volume    = 7,   ///< 体积转换：分出 2 条小蛇，自己扣 200 长度
    Helmet    = 8,   ///< 头盔：自动抵挡一次伤害
    Crate     = 9,   ///< 神秘宝箱（太空逃亡）：撞开 +1 生命之心、加 1000 分并开出道具
};

inline const char* item_name(ItemType t) {
    switch (t) {
        case ItemType::BoostRing: return "加速圈";
        case ItemType::Rocket:    return "小火箭";
        case ItemType::Shield:    return "护盾";
        case ItemType::Magnet:    return "磁铁";
        case ItemType::Mushroom:  return "蘑菇";
        case ItemType::Coin:      return "欢乐币";
        case ItemType::Revive:    return "复活卡";
        case ItemType::Volume:    return "体积转换";
        case ItemType::Helmet:    return "头盔";
        case ItemType::Crate:     return "神秘宝箱";
        default:                  return "道具";
    }
}
/** @brief 道具徽章上的单字标记。 */
inline const char* item_glyph(ItemType t) {
    switch (t) {
        case ItemType::BoostRing: return "速";
        case ItemType::Rocket:    return "火";
        case ItemType::Shield:    return "盾";
        case ItemType::Magnet:    return "磁";
        case ItemType::Mushroom:  return "菇";
        case ItemType::Coin:      return "币";
        case ItemType::Revive:    return "复";
        case ItemType::Volume:    return "分";
        case ItemType::Helmet:    return "盔";
        case ItemType::Crate:     return "箱";
        default:                  return "?";
    }
}
/** @brief 道具主色（0xRRGGBB）。 */
inline uint32_t item_color(ItemType t) {
    switch (t) {
        case ItemType::BoostRing: return 0x24D06A;
        case ItemType::Rocket:    return 0xFF7A45;
        case ItemType::Shield:    return 0x24BAFC;
        case ItemType::Magnet:    return 0xFF5A6A;
        case ItemType::Mushroom:  return 0xFF7AB8;
        case ItemType::Coin:      return 0xFFC83D;
        case ItemType::Revive:    return 0x3DE08A;
        case ItemType::Volume:    return 0x9B6BFF;
        case ItemType::Helmet:    return 0x5AE6E0;
        case ItemType::Crate:     return 0xFFD24A;
        default:                  return 0xCCCCCC;
    }
}

/** @brief 出局 / 道具事件类型（快照与战报共用）。 */
enum : uint8_t {
    EV_KILL    = 0,   ///< 蛇头撞上别人身体
    EV_WALL    = 1,   ///< 撞上战区边界
    EV_BOUNTY  = 2,   ///< 击杀盗宝蛇
    EV_REVIVE  = 3,   ///< 复活卡复活
    EV_MISSILE = 4,   ///< 导弹命中
    EV_CRATE   = 5,   ///< 撞开神秘宝箱
    EV_HEART   = 6,   ///< 失去一颗生命之心但还活着
    EV_SHIELD  = 7,   ///< 护盾 / 头盔挡下伤害
    EV_ZONE    = 8,   ///< 辐射区掉血
};

/** @brief 一档难度对应的 AI 参数（所有 AI 蛇共用；玩家不受影响）。 */
struct AiTuning {
    float think = 0.07f;       ///< 思考间隔（秒）：越小反应越快
    float turn = 5.2f;         ///< 转向角速度（弧度/秒）
    float probe = 1.25f;       ///< 前方探测距离倍率：越大越早发现危险
    float margin = 16.0f;      ///< 避障探测余量
    float food_view = 560.0f;  ///< 抢食视野半径
    float big_food = 0.35f;    ///< 大光点权重（越小越优先抢）
    float orbit_mul = 2.6f;    ///< 忽略「绕圈吃不到」的近距离食物半径倍率
    bool  hunt = true;         ///< 是否会以大欺小、预判拦截
    float hunt_ratio = 1.12f;  ///< 猎物长度 / 自己长度 的上限
    float hunt_range = 430.0f; ///< 围杀视野
    float boost_len = 260.0f;  ///< 允许加速的最小长度
    float boost_pct = 10.0f;   ///< 每次思考开启加速的概率（%）
    float boost_dur = 0.45f;   ///< 加速持续时长（秒，另加随机 0~0.55s）
};

inline AiTuning ai_tuning(Difficulty d) {
    AiTuning t;
    switch (d) {
        case Difficulty::Easy:
            t.think = 0.16f; t.turn = 4.3f; t.probe = 0.95f; t.margin = 9.0f;
            t.food_view = 360.0f; t.big_food = 0.5f; t.orbit_mul = 1.9f;
            t.hunt = false; t.hunt_ratio = 1.2f; t.hunt_range = 0.0f;
            t.boost_len = 420.0f; t.boost_pct = 3.0f; t.boost_dur = 0.3f;
            break;
        case Difficulty::Hard:
            t.think = 0.05f; t.turn = 5.7f; t.probe = 1.65f; t.margin = 24.0f;
            t.food_view = 720.0f; t.big_food = 0.2f; t.orbit_mul = 3.2f;
            t.hunt = true; t.hunt_ratio = 0.82f; t.hunt_range = 540.0f;
            t.boost_len = 210.0f; t.boost_pct = 17.0f; t.boost_dur = 0.55f;
            break;
        default:   // Normal
            break;
    }
    return t;
}

/** @brief 场地光点。kind: 0 普通 / 1 大光点 / 2 星星（BONUS TIME）。 */
struct Food {
    V2 p;
    float r = 4.2f;
    uint8_t color = 1;
    uint8_t kind = 0;
};

/** @brief 场地道具。 */
struct Item {
    int id = 0;
    ItemType type = ItemType::Rocket;
    V2 p;
    V2 vel;              ///< 缓慢漂移速度（加速圈为 0）
    float r = 18.0f;     ///< 拾取 / 碰撞半径；加速圈是圈半径
    float ttl = 30.0f;
    float age = 0.0f;
    uint8_t color = 1;
};

/** @brief 导弹（太空逃亡的宝箱开出）。 */
struct Missile {
    int id = 0;
    int owner = -1;
    int target = -1;
    V2 p;
    V2 dir{1.0f, 0.0f};
    float speed = 540.0f;
    float ttl = 3.0f;
    uint8_t color = 0;
};

/** @brief 一条蛇。 */
struct Snake {
    int id = 0;
    std::string name;
    int color = 0;
    Kind kind = Kind::Bot;
    int team = 0;              ///< 团战队伍 0/1/2

    bool alive = false;
    bool boosting = false;
    bool out = false;          ///< 彻底出局（太空逃亡生命耗尽）
    bool minion = false;       ///< 体积转换分出的小蛇
    int owner = -1;            ///< 小蛇的主人 id
    V2 pos{0.0f, 0.0f};        ///< 蛇头位置
    float angle = 0.0f;        ///< 朝向（弧度）
    float radius = 12.0f;      ///< 身体半径
    float length = kStartLength;
    float score = 0.0f;
    int kills = 0;
    int coins = 0;             ///< 欢乐币

    float respawn = 0.0f;      ///< 阵亡倒计时
    float invuln = 0.0f;       ///< 重生保护时间
    V2 input_dir{1.0f, 0.0f};  ///< 期望方向（鼠标 / AI / 远端输入）
    bool want_boost = false;   ///< 外部请求加速

    // ---- 状态 / 道具 ----
    int hearts = 1;            ///< 生命之心（太空逃亡 1..5；其他模式为 1）
    int shield_held = 0;       ///< 持有的护盾（0/1，手动开启）
    int missiles = 0;          ///< 持有的导弹
    int revives = 0;           ///< 持有的复活卡
    int helmets = 0;           ///< 持有的头盔
    float shield_t = 0.0f;     ///< 无敌剩余时间（护盾 / 头盔触发）
    float rocket_t = 0.0f;     ///< 小火箭剩余时间
    float magnet_t = 0.0f;     ///< 磁铁剩余时间
    float mush_t = 0.0f;       ///< 蘑菇剩余时间
    float pre_mush_len = 0.0f; ///< 蘑菇生效前的长度
    float rad_t = 0.0f;        ///< 辐射区累计伤害计时
    float heal_acc = 0.0f;     ///< 进食回心进度（太空逃亡）
    bool in_ring = false;      ///< 本帧是否在加速圈内
    bool is_bounty = false;    ///< 赏金模式：盗宝蛇

    std::deque<V2> trail;      ///< 蛇头走过的轨迹（旧 → 新）
    std::vector<V2> body;      ///< 等距采样后的身体节点：[0] = 蛇头，末尾 = 尾

    // AI 状态
    float ai_think_t = 0.0f;
    float ai_boost_t = 0.0f;
    V2 ai_dir{1.0f, 0.0f};
    float drop_hold = 0.0f;    ///< 加速吐豆计时
};

/** @brief 一帧内发生的事件。killer < 0 表示撞墙 / 辐射区。 */
struct Event {
    int victim = -1;
    int killer = -1;
    uint8_t kind = EV_KILL;
    uint16_t value = 0;
};

/** @brief 从蛇头轨迹等距采样身体节点（[0]=头，末尾=尾），并裁掉过旧轨迹。
 *  采样足够密（半径的 0.33 倍间距、圆圈半径等于身体半径），叠起来是一条连续光滑的蛇；
 *  World 的权威模拟与客户端平滑视图共用同一套算法，保证两端外形完全一致。 */
inline void rebuild_body_from_trail(std::deque<V2>& tr, V2 head, float radius, float length,
                                    std::vector<V2>& body) {
    body.clear();
    const float gap = std::max(1.5f, radius * 0.33f);
    const float need = std::max(length, radius * 2.5f);
    body.push_back(head);

    // 裁掉超出所需长度的旧轨迹（从最新往回累计距离）
    const float keep = need * 1.15f + gap * 2.0f;
    {
        float back = 0.0f;
        V2 lp = head;
        size_t cut = 0;
        bool do_cut = false;
        for (size_t i = tr.size(); i-- > 0;) {
            back += dist(lp, tr[i]);
            lp = tr[i];
            if (back > keep) { cut = i + 1; do_cut = true; break; }
        }
        if (do_cut && cut > 0) tr.erase(tr.begin(), tr.begin() + (std::ptrdiff_t)cut);
    }

    V2 lp = head;
    float acc = 0.0f;
    float next_emit = gap;
    for (size_t i = tr.size(); i-- > 0;) {
        const V2 pt = tr[i];
        const float d = dist(lp, pt);
        if (d < 1e-4f) continue;
        while (acc + d >= next_emit) {
            const float t = (next_emit - acc) / d;
            body.push_back(lp + (pt - lp) * t);
            next_emit += gap;
            if (body.size() > 900) break;
        }
        acc += d;
        lp = pt;
        if (acc >= need) break;
    }
}

/** @brief 蛇的轨迹采样步长：越密，身体曲线越贴近真实弧线。 */
inline float trail_step_for(float radius) { return std::max(1.4f, radius * 0.24f); }

inline float radius_for(float length) {
    return std::clamp(9.0f + std::sqrt(std::max(length, 1.0f)) * 0.34f, 9.5f, 34.0f);
}

// ---------------------------------------------------------------------------
//  World —— 权威模拟
// ---------------------------------------------------------------------------
class World {
public:
    float W = kArenaW;
    float H = kArenaH;
    std::mt19937 rng{0xC0FFEEu};
    float time = 0.0f;
    Difficulty difficulty = Difficulty::Normal;
    AiTuning tune = ai_tuning(Difficulty::Normal);
    Mode mode = Mode::Endless;
    float time_limit = 0.0f;
    float time_left = 0.0f;
    bool finished = false;
    int winner_id = -1;
    int winner_team = -1;
    float team_score[3] = {0.0f, 0.0f, 0.0f};
    bool bonus_time = false;

    // 太空逃亡的安全区（矩形，随时间收缩）
    float zx = 0.0f, zy = 0.0f, zw = kArenaW, zh = kArenaH;
    int zone_stage = 0;

    std::vector<Food> foods;
    std::vector<Snake> snakes;
    std::vector<Event> events;        ///< 仅保留最近一次 update() 产生的事件
    std::vector<std::string> news;    ///< 仅保留最近一次 update() 产生的公告
    std::vector<Item> items;
    std::vector<Missile> missiles;
    bool roster_changed = false;      ///< 小蛇 / 危机增援加入或移除（房主据此重发名单）

    void seed(uint32_t s) { rng.seed(s); }

    /** @brief 设置 AI 难度（影响所有 kind == Bot 的蛇）。 */
    void set_difficulty(Difficulty d) {
        difficulty = d;
        tune = ai_tuning(d);
    }

    /** @brief 设置对局模式（应在添加蛇与 reset_food 之前调用）。 */
    void set_mode(Mode m) {
        mode = m;
        time_limit = mode_time_limit(m);
        time_left = time_limit;
    }

    // ---- 工具 ----
    float rnd01() { return std::uniform_real_distribution<float>(0.0f, 1.0f)(rng); }
    float rnd(float a, float b) { return a + (b - a) * rnd01(); }
    bool is_escape() const { return mode == Mode::Escape; }
    bool in_zone(V2 p) const { return p.x >= zx && p.x <= zx + zw && p.y >= zy && p.y <= zy + zh; }

    /** @brief 队伍 / 分身关系：友方之间不碰撞。 */
    bool friendly(const Snake& a, const Snake& b) const {
        if (mode == Mode::Teams && a.team == b.team) return true;
        if (a.owner >= 0 && a.owner == b.id) return true;
        if (b.owner >= 0 && b.owner == a.id) return true;
        if (a.owner >= 0 && b.owner >= 0 && a.owner == b.owner) return true;
        return false;
    }

    int food_target() const { return std::clamp((int)(W * H / 12500.0f), 300, 2000); }
    int food_cap() const { return food_target() + 460; }

    Snake* find(int id) {
        for (auto& s : snakes) if (s.id == id) return &s;
        return nullptr;
    }
    const Snake* find(int id) const {
        for (auto& s : snakes) if (s.id == id) return &s;
        return nullptr;
    }
    Item* find_item(int id) {
        for (auto& it : items) if (it.id == id) return &it;
        return nullptr;
    }

    /** @brief 添加一条蛇并让它立即出生。 */
    Snake& add_snake(int id, const std::string& name, int color, Kind kind, int team = 0) {
        Snake s;
        s.id = id;
        s.name = name;
        s.color = color;
        s.kind = kind;
        s.team = team;
        s.score = 0.0f;
        s.kills = 0;
        snakes.push_back(std::move(s));
        Snake& ref = snakes.back();
        spawn(ref);
        return ref;
    }

    /** @brief 清空并铺满初始光点，同时初始化道具、安全区与模式状态。 */
    void reset_food() {
        foods.clear();
        foods.reserve((size_t)food_cap() + 300);
        for (int i = 0; i < food_target(); ++i) spawn_food();
        items.clear();
        missiles.clear();
        news.clear();
        events.clear();
        time = 0.0f;
        finished = false;
        winner_id = -1;
        winner_team = -1;
        team_score[0] = team_score[1] = team_score[2] = 0.0f;
        time_left = time_limit;
        bonus_time = false;
        wave_idx = 0;
        next_item_id = 1;
        next_missile_id = 1;
        next_minion_id = 700;
        next_wave_id = 500;
        item_timer = 2.0f;
        ring_timer = 0.4f;
        crate_timer = 1.2f;
        star_timer = 0.0f;
        news_cd = 0.0f;
        zone_stage = 0;
        zx = zy = 0.0f; zw = W; zh = H;
        pending_minions.clear();
        pending_waves = 0;
        roster_changed = false;
        for (Snake& s : snakes) {
            s.is_bounty = false;
            s.out = false;
            s.alive = false;
            s.respawn = 0.0f;
        }
        for (Snake& s : snakes) spawn(s);
        // 初始加速圈
        for (int i = 0; i < 3; ++i) spawn_item(ItemType::BoostRing, false);
        if (mode == Mode::Escape) {
            for (int i = 0; i < 7; ++i) spawn_item(ItemType::Crate, false);
        } else if (mode != Mode::Bounty) {
            // 开局给几个基础道具
            spawn_item(ItemType::Shield, false);
            spawn_item(ItemType::Magnet, false);
            spawn_item(ItemType::Rocket, false);
        }
        if (mode == Mode::Bounty) ensure_bounty();
    }

    /** @brief 外部输入：方向向量（世界坐标）、加速请求与动作位（bit0 护盾 / bit1 导弹）。 */
    void set_input(int id, V2 dir, bool boost, uint8_t action = 0) {
        Snake* s = find(id);
        if (!s || !s->alive) return;
        if (len2(dir) > 1e-5f) s->input_dir = norm(dir);
        s->want_boost = boost;
        if (action) do_action(*s, action);
    }

    /** @brief 立刻执行动作（bit0 护盾 / bit1 导弹）。 */
    void do_action(Snake& s, uint8_t action) {
        if (!s.alive) return;
        if ((action & 1) && s.shield_held > 0 && s.shield_t <= 0.0f) {
            s.shield_held -= 1;
            s.shield_t = kShieldTime;
        }
        if ((action & 2) && s.missiles > 0) fire_missile(s);
    }

    /** @brief 让一条蛇出生（重置长度与状态；分数 / 金币 / 复活卡保留）。 */
    void spawn(Snake& s) {
        s.alive = true;
        s.out = false;
        s.boosting = false;
        s.length = s.minion ? 120.0f : kStartLength;
        s.radius = radius_for(s.length);
        s.invuln = 2.4f;
        s.respawn = 0.0f;
        s.want_boost = false;
        s.drop_hold = 0.0f;
        s.hearts = (mode == Mode::Escape && !s.minion) ? kEscStartHearts : 1;
        s.shield_held = 0;
        s.missiles = 0;
        s.helmets = 0;
        s.shield_t = s.rocket_t = s.magnet_t = s.mush_t = 0.0f;
        s.pre_mush_len = 0.0f;
        s.rad_t = 0.0f;
        s.heal_acc = 0.0f;
        s.in_ring = false;
        s.trail.clear();
        s.body.clear();
        s.pos = random_free_spot(s, mode == Mode::Escape);
        s.angle = rnd(0.0f, 6.2831853f);
        s.body.push_back(s.pos);
        s.ai_think_t = 0.0f;
        s.ai_boost_t = 0.0f;
    }

    /** @brief 推进一帧模拟。 */
    void update(float dt) {
        events.clear();
        news.clear();
        if (dt <= 0.0f) return;
        dt = std::min(dt, 0.05f);   // 卡顿时钳制，避免穿模
        if (finished) return;
        time += dt;
        news_cd = std::max(0.0f, news_cd - dt);

        // 0) 模式时钟 / 增援 / 安全区
        if (time_limit > 0.0f) {
            time_left = std::max(0.0f, time_limit - time);
            if (time_left <= 0.0f) { finish(); return; }
        }
        if (mode == Mode::Escape) update_zone();
        if (mode == Mode::Bounty) ensure_bounty();
        if (mode == Mode::Challenge) update_challenge(dt);
        if (pending_waves > 0) {
            for (int i = 0; i < pending_waves; ++i) {
                const int id = next_wave_id++;
                Snake& w = add_snake(id, "危机增援", 1 + (int)(rng() % 7), Kind::Bot, 0);
                w.length = 220.0f;
                w.radius = radius_for(w.length);
                roster_changed = true;
            }
            pending_waves = 0;
        }

        // 1) 存活蛇：AI / 转向 / 加速 / 位移 / 轨迹 / 状态计时
        for (auto& s : snakes) {
            if (!s.alive) {
                if (s.out) continue;
                s.respawn -= dt;
                if (s.respawn <= 0.0f) spawn(s);
                continue;
            }
            if (s.kind == Kind::Bot) ai_think(s, dt);

            if (len2(s.input_dir) > 1e-5f) {
                const float want = std::atan2(s.input_dir.y, s.input_dir.x);
                float rate = s.boosting ? 4.1f : 5.2f;
                if (s.kind == Kind::Bot) rate = tune.turn * (s.boosting ? 0.82f : 1.0f);
                s.angle = turn_toward(s.angle, want, rate * dt);
            }

            // 状态计时
            if (s.shield_t > 0.0f) s.shield_t = std::max(0.0f, s.shield_t - dt);
            if (s.rocket_t > 0.0f) s.rocket_t = std::max(0.0f, s.rocket_t - dt);
            if (s.magnet_t > 0.0f) s.magnet_t = std::max(0.0f, s.magnet_t - dt);
            if (s.mush_t > 0.0f) {
                s.mush_t -= dt;
                if (s.mush_t <= 0.0f) {
                    s.mush_t = 0.0f;
                    if (s.pre_mush_len > 0.0f)
                        s.length = std::max(kStartLength, std::min(s.length, s.pre_mush_len));
                    s.pre_mush_len = 0.0f;
                    s.radius = radius_for(s.length);
                }
            }

            // 加速：长度足够或在加速圈内
            s.in_ring = in_boost_ring(s.pos);
            s.boosting = s.want_boost && (s.length > kMinLength || s.in_ring);
            const float speed = s.boosting
                ? kSpeedBoost * (s.rocket_t > 0.0f ? kRocketMul : 1.0f)
                : kSpeedBase;
            const V2 dir(std::cos(s.angle), std::sin(s.angle));
            s.pos += dir * (speed * dt);

            if (s.trail.empty() || dist(s.pos, s.trail.back()) >= trail_step_for(s.radius))
                s.trail.push_back(s.pos);

            if (s.boosting && !s.in_ring) {
                s.length = std::max(kMinLength - 1.0f, s.length - 15.0f * dt);
                // 每隔一小段在尾部吐出一颗光点
                s.drop_hold += dt;
                if (s.drop_hold >= 0.11f) {
                    s.drop_hold = 0.0f;
                    if ((int)foods.size() < food_cap() + 200) {
                        Food f;
                        f.p = s.body.size() > 1 ? s.body.back() : s.pos;
                        f.r = 4.0f;
                        f.color = (uint8_t)s.color;
                        f.kind = 0;
                        foods.push_back(f);
                    }
                }
            } else {
                s.drop_hold = 0.0f;
            }
            s.radius = radius_for(s.length);
        }

        // 2) 磁铁吸附 + 吃光点（含回心进度）
        for (auto& s : snakes) {
            if (!s.alive) continue;
            if (s.magnet_t > 0.0f) {
                const float r2 = kMagnetRadius * kMagnetRadius;
                for (auto& f : foods) {
                    const V2 d = s.pos - f.p;
                    const float d2 = len2(d);
                    if (d2 < r2 && d2 > 1.0f) {
                        const float dl = std::sqrt(d2);
                        f.p += d * (std::min(dl, 720.0f * dt) / dl);
                    }
                }
            }
            const float eat_r = s.radius * 0.55f;
            for (size_t i = 0; i < foods.size();) {
                const Food& f = foods[i];
                const float rr = eat_r + f.r;
                if (len2(f.p - s.pos) <= rr * rr) {
                    const float grow = f.kind == 0 ? 11.0f : (f.kind == 1 ? 46.0f : 90.0f);
                    const float gain = f.kind == 0 ? 3.0f : (f.kind == 1 ? 15.0f : 60.0f);
                    s.length += grow;
                    add_score(s, gain);
                    s.radius = radius_for(s.length);
                    if (mode == Mode::Escape && !s.minion) {
                        s.heal_acc += grow;
                        if (s.heal_acc >= 120.0f) {
                            s.heal_acc = 0.0f;
                            if (s.hearts < kMaxHearts) s.hearts += 1;
                        }
                    }
                    foods[i] = foods.back();
                    foods.pop_back();
                } else {
                    ++i;
                }
            }
        }

        // 3) 重建身体节点 + 重生保护
        for (auto& s : snakes) {
            if (!s.alive) continue;
            rebuild_body(s);
            if (s.invuln > 0.0f) s.invuln -= dt;
        }

        // 4) 道具：漂移、过期、拾取、刷新
        update_items(dt);

        // 5) 导弹
        update_missiles(dt);

        // 6) 碰撞：头撞墙 / 头撞到非友方身体
        const int n = (int)snakes.size();
        for (int i = 0; i < n; ++i) {
            Snake& a = snakes[i];
            if (!a.alive) continue;
            if (a.pos.x < 0.0f || a.pos.y < 0.0f || a.pos.x > W || a.pos.y > H) {
                wall_hit(a);
                continue;
            }
            if (a.invuln > 0.0f || a.shield_t > 0.0f) continue;
            for (int j = 0; j < n && a.alive; ++j) {
                if (i == j) continue;
                const Snake& b = snakes[j];
                if (!b.alive || friendly(a, b)) continue;
                const float hit = a.radius * 0.42f + b.radius * 0.86f;
                const float hit2 = hit * hit;
                // 先用头到对方蛇头的距离粗筛：比「身体总长 + 半径」还远就跳过
                const float rough = b.length + b.radius * 2.0f + a.radius;
                if (len2(b.pos - a.pos) > rough * rough) continue;
                bool hit_it = false;
                for (size_t k = 0; k < b.body.size(); ++k) {
                    if (len2(b.body[k] - a.pos) < hit2) { hit_it = true; break; }
                }
                if (hit_it) {
                    head_hit_snake(a, b);
                    if (a.shield_t > 0.0f) break;   // 头盔触发后本帧不再受伤
                }
            }
        }

        // 7) 太空逃亡：辐射区持续掉血
        if (mode == Mode::Escape) {
            for (auto& s : snakes) {
                if (!s.alive) continue;
                if (in_zone(s.pos)) {
                    s.rad_t = 0.0f;
                } else {
                    s.rad_t += dt;
                    if (s.rad_t >= 0.8f) {
                        s.rad_t = 0.0f;
                        radiate(s);
                    }
                }
            }
        }

        // 8) 光点补充
        const int target = food_target();
        while ((int)foods.size() < target) spawn_food();

        // 9) 对局结束判定
        if (!finished) {
            if (mode == Mode::Teams) {
                for (int t = 0; t < 3; ++t) {
                    if (team_score[t] >= kTeamGoal) { finish(); break; }
                }
            } else if (mode == Mode::Escape) {
                int alive_cnt = 0, last = -1;
                for (const auto& s : snakes) {
                    if (s.minion || s.out) continue;
                    ++alive_cnt;
                    last = s.id;
                }
                if (alive_cnt <= 1) {
                    finished = true;
                    winner_id = alive_cnt == 1 ? last : -1;
                    winner_team = -1;
                }
            }
        }
    }

    // -----------------------------------------------------------------------
    //  事件处理（public 便于自检直接调用）
    // -----------------------------------------------------------------------
    /** @brief 结算本局：按模式选出胜者。 */
    void finish() {
        if (finished) return;
        finished = true;
        winner_team = -1;
        winner_id = -1;
        if (mode == Mode::Teams) {
            int best = 0;
            for (int t = 1; t < 3; ++t) if (team_score[t] > team_score[best]) best = t;
            winner_team = best;
            float bs = -1.0f;
            for (const auto& s : snakes) {
                if (s.minion || s.team != best) continue;
                if (s.score > bs) { bs = s.score; winner_id = s.id; }
            }
            return;
        }
        if (mode == Mode::Escape) {
            int last = -1, cnt = 0;
            for (const auto& s : snakes) {
                if (s.minion || s.out) continue;
                ++cnt;
                last = s.id;
            }
            winner_id = cnt == 1 ? last : -1;
            if (winner_id < 0) {
                float bs = -1.0f;
                for (const auto& s : snakes) {
                    if (s.minion || s.out) continue;
                    if (s.score > bs) { bs = s.score; winner_id = s.id; }
                }
            }
            return;
        }
        float bs = -1.0f;
        for (const auto& s : snakes) {
            if (s.minion) continue;
            if (s.score > bs) { bs = s.score; winner_id = s.id; }
        }
    }

private:
    // 刷波次 / 小蛇创建队列
    int wave_idx = 0;
    int pending_waves = 0;
    int next_wave_id = 500;
    int next_minion_id = 700;
    int next_item_id = 1;
    int next_missile_id = 1;
    float item_timer = 2.0f, ring_timer = 0.4f, crate_timer = 1.2f, star_timer = 0.0f;
    float news_cd = 0.0f;
    struct PendingMinion { int owner; V2 p; float angle; };
    std::vector<PendingMinion> pending_minions;

    // ---- 计分 ----
    void add_score(Snake& s, float v) {
        if (v <= 0.0f) return;
        if (mode == Mode::Challenge && bonus_time) v *= 2.0f;
        s.score += v;
        if (mode == Mode::Teams) {
            const int t = std::clamp(s.team, 0, 2);
            team_score[t] += v;
        }
    }

    // ---- 出生点 / 安全区 ----
    V2 random_free_spot(const Snake& self, bool in_zone_only) {
        float x0 = 110.0f, y0 = 110.0f, x1 = W - 110.0f, y1 = H - 110.0f;
        if (in_zone_only && mode == Mode::Escape) {
            x0 = std::max(x0, zx + 70.0f);
            y0 = std::max(y0, zy + 70.0f);
            x1 = std::min(x1, zx + zw - 70.0f);
            y1 = std::min(y1, zy + zh - 70.0f);
            if (x1 < x0 + 20.0f) { x0 = zx + zw * 0.5f - 10.0f; x1 = x0 + 20.0f; }
            if (y1 < y0 + 20.0f) { y0 = zy + zh * 0.5f - 10.0f; y1 = y0 + 20.0f; }
        }
        V2 best_pt(rnd(x0, x1), rnd(y0, y1));
        float best_d = -1.0f;
        for (int tries = 0; tries < 60; ++tries) {
            const V2 p(rnd(x0, x1), rnd(y0, y1));
            float md = 1e9f;
            for (const auto& o : snakes) {
                const bool same = o.id == self.id;
                if (!same && !o.alive) continue;
                md = std::min(md, dist(p, o.pos));
            }
            if (md > 330.0f) return p;
            if (md > best_d) { best_d = md; best_pt = p; }
        }
        return best_pt;
    }

    void update_zone() {
        const float total = std::max(1.0f, time_limit * 0.76f);
        const float t = std::clamp(time / total, 0.0f, 1.0f);
        const float f = 1.0f - 0.76f * t;
        zw = W * f;
        zh = H * f;
        zx = (W - zw) * 0.5f;
        zy = (H - zh) * 0.5f;
        static const float kStageF[3] = {0.86f, 0.62f, 0.40f};
        while (zone_stage < 3 && f <= kStageF[zone_stage]) {
            ++zone_stage;
            news.push_back("辐射区扩散 // 安全区正在收缩（第 " + std::to_string(zone_stage) + " 阶段）");
            news_cd = 4.0f;
        }
    }

    void update_challenge(float dt) {
        if (wave_idx == 0 && time >= 62.0f) { wave_idx = 1; pending_waves = 4; news.push_back("危机时间 // 首批增援进入战区"); }
        if (wave_idx == 1 && time >= 112.0f) { wave_idx = 2; pending_waves = 5; news.push_back("危机时间 // 大批增援进入战区"); }
        const bool bt = time_left <= 45.0f;
        if (bt && !bonus_time) {
            bonus_time = true;
            news.push_back("BONUS TIME // 最后 45 秒：全部得分翻倍");
        }
        if (bt) {
            star_timer -= dt;
            if (star_timer <= 0.0f) {
                star_timer = 1.1f;
                Food f;
                f.p = V2(rnd(60.0f, W - 60.0f), rnd(60.0f, H - 60.0f));
                f.r = 8.5f;
                f.kind = 2;
                f.color = (uint8_t)(rng() % kColorCount);
                foods.push_back(f);
            }
        }
    }

    void ensure_bounty() {
        if (mode != Mode::Bounty) return;
        for (const auto& s : snakes)
            if (s.is_bounty && s.alive && !s.out) return;
        std::vector<int> cand;
        for (const auto& s : snakes)
            if (s.alive && !s.minion && s.kind == Kind::Bot) cand.push_back(s.id);
        if (cand.empty()) {
            for (const auto& s : snakes)
                if (s.alive && !s.minion) cand.push_back(s.id);
        }
        if (cand.empty()) return;
        Snake* s = find(cand[rng() % cand.size()]);
        if (!s) return;
        s->is_bounty = true;
        news.push_back("盗宝蛇现身：" + s->name + "（击杀 +500 欢乐币）");
        news_cd = 4.0f;
    }

    // ---- 道具 ----
    bool in_boost_ring(V2 p) const {
        for (const auto& it : items) {
            if (it.type != ItemType::BoostRing) continue;
            if (len2(p - it.p) <= it.r * it.r) return true;
        }
        return false;
    }

    V2 random_item_point(float margin) {
        float x0 = 80.0f, y0 = 80.0f, x1 = W - 80.0f, y1 = H - 80.0f;
        if (mode == Mode::Escape) {
            x0 = std::max(x0, zx + margin);
            y0 = std::max(y0, zy + margin);
            x1 = std::min(x1, zx + zw - margin);
            y1 = std::min(y1, zy + zh - margin);
            if (x1 < x0 + 20.0f) { x0 = zx + zw * 0.5f - 10.0f; x1 = x0 + 20.0f; }
            if (y1 < y0 + 20.0f) { y0 = zy + zh * 0.5f - 10.0f; y1 = y0 + 20.0f; }
        }
        V2 best(rnd(x0, x1), rnd(y0, y1));
        float bd = -1.0f;
        for (int t = 0; t < 14; ++t) {
            const V2 p(rnd(x0, x1), rnd(y0, y1));
            float md = 1e9f;
            for (const auto& s : snakes) if (s.alive) md = std::min(md, dist(p, s.pos));
            if (md > 220.0f) return p;
            if (md > bd) { bd = md; best = p; }
        }
        return best;
    }

    ItemType roll_item() {
        struct W { ItemType t; int w; };
        std::vector<W> tab;
        switch (mode) {
            case Mode::Bounty:
                tab = {{ItemType::Magnet, 22}, {ItemType::Shield, 16}, {ItemType::Coin, 20}, {ItemType::Rocket, 14},
                       {ItemType::Mushroom, 12}, {ItemType::Revive, 6}, {ItemType::Volume, 10}};
                break;
            case Mode::Challenge:
                tab = {{ItemType::Helmet, 20}, {ItemType::Magnet, 18}, {ItemType::Shield, 16}, {ItemType::Rocket, 14},
                       {ItemType::Mushroom, 12}, {ItemType::Volume, 8}, {ItemType::Revive, 6}, {ItemType::Coin, 6}};
                break;
            default:
                tab = {{ItemType::Shield, 18}, {ItemType::Magnet, 20}, {ItemType::Rocket, 14}, {ItemType::Mushroom, 10},
                       {ItemType::Coin, 12}, {ItemType::Revive, 8}, {ItemType::Volume, 8}, {ItemType::Helmet, 10}};
                break;
        }
        int total = 0;
        for (const auto& e : tab) total += e.w;
        int r = (int)(rng() % (uint32_t)std::max(total, 1));
        for (const auto& e : tab) {
            if (r < e.w) return e.t;
            r -= e.w;
        }
        return tab.front().t;
    }

    const Item* spawn_item(ItemType t, bool announce = true, V2 at = V2(-1.0f, -1.0f), bool has_at = false) {
        Item it;
        it.id = next_item_id++;
        it.type = t;
        it.color = (uint8_t)(rng() % kColorCount);
        switch (t) {
            case ItemType::BoostRing:
                it.r = 110.0f; it.ttl = 55.0f; it.vel = V2(0.0f, 0.0f);
                break;
            case ItemType::Crate:
                it.r = 24.0f; it.ttl = 45.0f; it.vel = V2(0.0f, 0.0f);
                break;
            default: {
                it.r = 18.0f; it.ttl = 30.0f;
                const float a = rnd(0.0f, 6.2831853f);
                const float sp = rnd(10.0f, 26.0f);
                it.vel = V2(std::cos(a) * sp, std::sin(a) * sp);
                break;
            }
        }
        it.p = has_at ? at : random_item_point(t == ItemType::Crate ? 70.0f : 130.0f);
        if (t == ItemType::BoostRing || t == ItemType::Crate) it.p = random_item_point(t == ItemType::Crate ? 70.0f : 130.0f);
        items.push_back(it);
        if (announce && t != ItemType::Crate) {
            if (news_cd <= 0.0f) {
                news.push_back(std::string("道具降临 // ") + item_name(t));
                news_cd = 5.0f;
            }
        }
        return &items.back();
    }

    int count_items(ItemType t) const {
        int c = 0;
        for (const auto& it : items) if (it.type == t) ++c;
        return c;
    }

    void update_items(float dt) {
        // 漂移 / 过期
        for (size_t i = 0; i < items.size();) {
            Item& it = items[i];
            it.age += dt;
            it.ttl -= dt;
            if (it.ttl <= 0.0f) {
                items[i] = items.back();
                items.pop_back();
                continue;
            }
            if (it.vel.x != 0.0f || it.vel.y != 0.0f) {
                it.p += it.vel * dt;
                float x0 = 60.0f, y0 = 60.0f, x1 = W - 60.0f, y1 = H - 60.0f;
                if (it.p.x < x0) { it.p.x = x0; it.vel.x = std::fabs(it.vel.x); }
                if (it.p.x > x1) { it.p.x = x1; it.vel.x = -std::fabs(it.vel.x); }
                if (it.p.y < y0) { it.p.y = y0; it.vel.y = std::fabs(it.vel.y); }
                if (it.p.y > y1) { it.p.y = y1; it.vel.y = -std::fabs(it.vel.y); }
            }
            ++i;
        }

        // 拾取
        const int sn = (int)snakes.size();
        for (int si = 0; si < sn; ++si) {
            Snake& s = snakes[si];
            if (!s.alive || s.minion) continue;
            for (size_t ii = 0; ii < items.size();) {
                Item& it = items[ii];
                if (it.type == ItemType::BoostRing) { ++ii; continue; }
                if (it.type == ItemType::Crate && mode != Mode::Escape) { ++ii; continue; }
                if (it.type != ItemType::Crate && mode == Mode::Escape) { ++ii; continue; }
                const float rr = s.radius * 0.7f + it.r;
                if (len2(s.pos - it.p) > rr * rr) { ++ii; continue; }
                if (!apply_item(s, it)) { ++ii; continue; }
                items[ii] = items.back();
                items.pop_back();
            }
        }

        // 体积转换：把队列里的小蛇真正生成出来（避免在遍历蛇时改容器）
        if (!pending_minions.empty()) {
            for (const auto& pm : pending_minions) {
                Snake* o = find(pm.owner);
                if (!o) continue;
                Snake m;
                m.id = next_minion_id++;
                m.name = o->name.substr(0, 18) + "·分身";
                m.color = o->color;
                m.kind = Kind::Bot;
                m.team = o->team;
                m.minion = true;
                m.owner = o->id;
                m.length = 120.0f;
                snakes.push_back(std::move(m));
                Snake& ref = snakes.back();
                spawn(ref);
                ref.pos = pm.p;
                ref.angle = pm.angle;
                ref.length = 120.0f;
                ref.radius = radius_for(ref.length);
                ref.trail.clear();
                ref.body.clear();
                ref.body.push_back(ref.pos);
                ref.invuln = 1.4f;
                roster_changed = true;
            }
            pending_minions.clear();
        }

        // 刷新
        ring_timer -= dt;
        if (ring_timer <= 0.0f && count_items(ItemType::BoostRing) < 4) {
            ring_timer = rnd(8.0f, 14.0f);
            spawn_item(ItemType::BoostRing, false);
        }
        if (mode == Mode::Escape) {
            crate_timer -= dt;
            if (crate_timer <= 0.0f && count_items(ItemType::Crate) < 8) {
                crate_timer = rnd(3.5f, 6.0f);
                spawn_item(ItemType::Crate, false);
                if (news_cd <= 0.0f) { news.push_back("神秘宝箱降临 // 撞击可得生命之心与道具"); news_cd = 8.0f; }
            }
        } else {
            int pickups = 0;
            for (const auto& it : items)
                if (it.type != ItemType::BoostRing && it.type != ItemType::Crate) ++pickups;
            item_timer -= dt;
            if (item_timer <= 0.0f && pickups < 10) {
                item_timer = rnd(2.4f, 4.2f);
                spawn_item(roll_item(), true);
            }
        }
    }

    /** @brief 拾取道具；返回 false 表示这次不消耗（例如已经持有护盾）。 */
    bool apply_item(Snake& s, Item& it) {
        switch (it.type) {
            case ItemType::Rocket:
                s.rocket_t = kRocketTime;
                return true;
            case ItemType::Shield:
                if (s.shield_held > 0 || s.shield_t > 0.0f) return false;
                s.shield_held = 1;
                return true;
            case ItemType::Magnet:
                s.magnet_t = kMagnetTime;
                return true;
            case ItemType::Mushroom:
                if (s.mush_t <= 0.0f) s.pre_mush_len = s.length;
                s.mush_t = kMushTime;
                if (s.length < kMushLength) s.length = kMushLength;
                s.radius = radius_for(s.length);
                return true;
            case ItemType::Coin:
                s.coins += 50;
                add_score(s, 50.0f);
                return true;
            case ItemType::Revive:
                if (s.revives >= 2) return false;
                s.revives += 1;
                return true;
            case ItemType::Helmet:
                if (s.helmets >= 2) return false;
                s.helmets += 1;
                return true;
            case ItemType::Volume: {
                if (s.length < 360.0f) return false;
                s.length -= 200.0f;
                s.radius = radius_for(s.length);
                const V2 fwd(std::cos(s.angle), std::sin(s.angle));
                const V2 side(-fwd.y, fwd.x);
                pending_minions.push_back(PendingMinion{s.id, s.pos + side * 70.0f - fwd * 20.0f, s.angle + 0.5f});
                pending_minions.push_back(PendingMinion{s.id, s.pos - side * 70.0f - fwd * 20.0f, s.angle - 0.5f});
                news.push_back(s.name + " 发动体积转换，分出两条小蛇");
                return true;
            }
            case ItemType::Crate: {
                s.hearts = std::min(kMaxHearts, s.hearts + 1);
                add_score(s, 1000.0f);
                events.push_back(Event{s.id, -1, EV_CRATE, 0});
                const uint32_t roll = rng() % 4;
                if (roll == 0) s.magnet_t = kMagnetTime;
                else if (roll == 1) s.missiles = std::min(3, s.missiles + 1);
                else if (roll == 2) s.hearts = std::min(kMaxHearts, s.hearts + 1);
                else { s.mush_t = kMushTime; if (s.length < kMushLength) { s.pre_mush_len = s.length; s.length = kMushLength; s.radius = radius_for(s.length); } }
                news.push_back(s.name + " 撞开神秘宝箱 +1000");
                return true;
            }
            default:
                return true;
        }
    }

    // ---- 导弹 ----
    void fire_missile(Snake& s) {
        const Snake* best = nullptr;
        float bd = 1e30f;
        for (const auto& o : snakes) {
            if (!o.alive || o.id == s.id || friendly(s, o) || o.minion) continue;
            const float d2 = len2(o.pos - s.pos);
            if (d2 < bd) { bd = d2; best = &o; }
        }
        Missile m;
        m.id = next_missile_id++;
        m.owner = s.id;
        m.target = best ? best->id : -1;
        m.color = (uint8_t)s.color;
        m.p = s.pos + V2(std::cos(s.angle), std::sin(s.angle)) * (s.radius + 6.0f);
        if (best) m.dir = norm(best->pos - m.p);
        else m.dir = V2(std::cos(s.angle), std::sin(s.angle));
        m.speed = 540.0f;
        m.ttl = 3.2f;
        missiles.push_back(m);
        s.missiles -= 1;
    }

    void update_missiles(float dt) {
        for (size_t i = 0; i < missiles.size();) {
            Missile& m = missiles[i];
            m.ttl -= dt;
            Snake* tgt = m.target >= 0 ? find(m.target) : nullptr;
            if (tgt && (!tgt->alive || tgt->out)) tgt = nullptr;
            if (!tgt) {
                // 目标没了就重新锁定最近的敌人
                float bd = 1e30f;
                Snake* best = nullptr;
                for (auto& o : snakes) {
                    if (!o.alive || o.id == m.owner || o.minion) continue;
                    const Snake* ow = find(m.owner);
                    if (ow && friendly(*ow, o)) continue;
                    const float d2 = len2(o.pos - m.p);
                    if (d2 < bd) { bd = d2; best = &o; }
                }
                if (best) { tgt = best; m.target = best->id; }
            }
            if (tgt) {
                const V2 want = norm(tgt->pos - m.p);
                const float cur = std::atan2(m.dir.y, m.dir.x);
                const float wa = std::atan2(want.y, want.x);
                const float na = turn_toward(cur, wa, 3.6f * dt);
                m.dir = V2(std::cos(na), std::sin(na));
            }
            m.p += m.dir * (m.speed * dt);
            bool done = m.ttl <= 0.0f || m.p.x < -40.0f || m.p.y < -40.0f || m.p.x > W + 40.0f || m.p.y > H + 40.0f;
            if (tgt) {
                const float rr = tgt->radius * 0.8f + 12.0f;
                if (len2(tgt->pos - m.p) <= rr * rr) {
                    hit_by_missile(*tgt, m.owner);
                    done = true;
                }
            }
            if (done) { missiles[i] = missiles.back(); missiles.pop_back(); }
            else ++i;
        }
    }

    // ---- 伤害 / 死亡 ----
    /** @brief 太空逃亡：原地扣 1 颗心并传送到安全位置；心耗尽则出局。 */
    void lose_heart(Snake& s, int killer, uint8_t cause) {
        if (!s.alive || s.invuln > 0.0f) return;
        if (s.shield_t > 0.0f) { events.push_back(Event{s.id, killer, EV_SHIELD, 0}); return; }
        if (s.helmets > 0) {
            s.helmets -= 1;
            s.shield_t = 2.4f;
            events.push_back(Event{s.id, killer, EV_SHIELD, 0});
            return;
        }
        s.hearts -= 1;
        if (s.hearts <= 0) { kill(s, killer, cause); return; }
        events.push_back(Event{s.id, killer, cause, (uint16_t)std::max(0, s.hearts)});
        s.pos = random_free_spot(s, true);
        s.trail.clear();
        s.body.clear();
        s.body.push_back(s.pos);
        s.invuln = 2.0f;
        s.rad_t = 0.0f;
    }

    /** @brief 蛇头撞上对方身体。 */
    void head_hit_snake(Snake& a, const Snake& b) {
        if (a.invuln > 0.0f || a.shield_t > 0.0f) return;
        if (mode == Mode::Escape) {
            lose_heart(a, b.id, EV_KILL);
            return;
        }
        if (a.helmets > 0) {
            a.helmets -= 1;
            a.shield_t = 2.4f;
            events.push_back(Event{a.id, b.id, EV_SHIELD, 0});
            return;
        }
        kill(a, b.id, EV_KILL);
    }

    /** @brief 撞上边界（护盾无效）。 */
    void wall_hit(Snake& a) {
        if (mode == Mode::Escape) {
            a.hearts -= 1;
            if (a.hearts <= 0) { kill(a, -1, EV_WALL); return; }
            events.push_back(Event{a.id, -1, EV_WALL, (uint16_t)std::max(0, a.hearts)});
            a.pos = random_free_spot(a, true);
            a.trail.clear();
            a.body.clear();
            a.body.push_back(a.pos);
            a.invuln = 2.0f;
            a.rad_t = 0.0f;
            return;
        }
        kill(a, -1, EV_WALL);
    }

    /** @brief 辐射区掉血。 */
    void radiate(Snake& s) {
        if (!s.alive || s.invuln > 0.0f) return;
        if (s.shield_t > 0.0f) return;   // 护盾期间免疫辐射；头盔留给碰撞与导弹

        s.hearts -= 1;
        if (s.hearts <= 0) { kill(s, -1, EV_ZONE); return; }
        events.push_back(Event{s.id, -1, EV_ZONE, (uint16_t)std::max(0, s.hearts)});
    }

    void hit_by_missile(Snake& tgt, int owner) {
        if (tgt.helmets > 0 && tgt.shield_t <= 0.0f) {
            tgt.helmets -= 1;
            tgt.shield_t = 2.4f;
            events.push_back(Event{tgt.id, owner, EV_SHIELD, 0});
            return;
        }
        if (tgt.shield_t > 0.0f) { events.push_back(Event{tgt.id, owner, EV_SHIELD, 0}); return; }
        if (mode == Mode::Escape) {
            lose_heart(tgt, owner, EV_MISSILE);
            return;
        }
        // 非逃亡模式（理论上不会出现导弹）：直接按普通伤害处理
        tgt.hearts -= 1;
        if (tgt.hearts <= 0) kill(tgt, owner, EV_MISSILE);
    }

    /** @brief 让一条蛇出局：身体化成光点，记事件并给击杀者加分；持有复活卡则消耗一张复活。 */
    void kill(Snake& s, int killer_id, uint8_t cause = EV_KILL) {
        if (!s.alive) return;
        // 复活卡：保留 50% 长度原地复活
        if (mode != Mode::Escape && !s.minion && s.revives > 0) {
            s.revives -= 1;
            s.length = std::max(kStartLength, s.length * kReviveKeep);
            s.radius = radius_for(s.length);
            s.invuln = 2.4f;
            s.boosting = false;
            s.want_boost = false;
            s.drop_hold = 0.0f;
            s.shield_t = s.rocket_t = s.magnet_t = s.mush_t = 0.0f;
            s.pre_mush_len = 0.0f;
            s.shield_held = 0;
            s.missiles = 0;
            s.helmets = 0;
            s.in_ring = false;
            s.pos = random_free_spot(s, false);
            s.angle = rnd(0.0f, 6.2831853f);
            s.trail.clear();
            s.body.clear();
            s.body.push_back(s.pos);
            events.push_back(Event{s.id, killer_id, EV_REVIVE, 0});
            return;
        }

        s.alive = false;
        s.boosting = false;
        s.want_boost = false;
        s.in_ring = false;
        s.shield_t = s.rocket_t = s.magnet_t = s.mush_t = 0.0f;
        s.pre_mush_len = 0.0f;
        s.shield_held = 0;
        s.missiles = 0;
        s.helmets = 0;
        if (mode == Mode::Escape) {
            s.out = true;
            s.respawn = 1e9f;
        } else if (s.minion) {
            s.out = true;
            s.respawn = 1e9f;
        } else {
            s.respawn = kRespawnTime;
        }

        // 身体化成光点
        const size_t body_n = s.body.size();
        const size_t step = body_n > 70 ? body_n / 70 + 1 : 1;
        int drops = 0;
        for (size_t i = 0; i < body_n && drops < 70; i += step) {
            if ((int)foods.size() >= food_cap() + 240) break;
            Food f;
            const float jx = ((int)(rng() % 9) - 4) * 1.6f;
            const float jy = ((int)(rng() % 9) - 4) * 1.6f;
            f.p = s.body[i] + V2(jx, jy);
            f.r = 5.2f;
            f.color = (uint8_t)s.color;
            f.kind = 0;
            foods.push_back(f);
            ++drops;
        }

        // 击杀奖励
        if (s.is_bounty) {
            s.is_bounty = false;
            events.push_back(Event{s.id, killer_id, EV_BOUNTY, (uint16_t)kBountyReward});
            if (killer_id >= 0 && killer_id != s.id) {
                if (Snake* k = find(killer_id)) {
                    k->kills += 1;
                    k->coins += (int)kBountyReward;
                    add_score(*k, kBountyReward);
                }
            }
        } else {
            events.push_back(Event{s.id, killer_id, cause, 0});
            if (killer_id >= 0 && killer_id != s.id) {
                if (Snake* k = find(killer_id)) {
                    k->kills += 1;
                    add_score(*k, s.minion ? 20.0f : 60.0f);
                }
            }
        }
        if (s.minion) roster_changed = true;
    }

    void spawn_food() {
        if ((int)foods.size() >= food_cap() + 260) return;
        Food f;
        f.p = V2(34.0f + rnd01() * (W - 68.0f), 34.0f + rnd01() * (H - 68.0f));
        const bool big = (rng() % 100) < 5;
        f.kind = big ? 1 : 0;
        f.r = big ? 7.5f : 4.2f;
        f.color = (uint8_t)(1 + (rng() % 7));
        foods.push_back(f);
    }

    /** @brief 按轨迹重建身体节点（算法见 rebuild_body_from_trail）。 */
    static void rebuild_body(Snake& s) {
        rebuild_body_from_trail(s.trail, s.pos, s.radius, s.length, s.body);
    }

    /** @brief 蛇头是否会在 next 秒内撞到东西（用于 AI 探测，不含自己与友方）。 */
    bool probe_blocked(const Snake& s, V2 p, float margin) const {
        if (p.x < 26.0f || p.y < 26.0f || p.x > W - 26.0f || p.y > H - 26.0f) return true;
        for (const auto& o : snakes) {
            if (&o == &s || !o.alive || friendly(s, o)) continue;
            const float rr = o.radius + s.radius + margin;
            const float rr2 = rr * rr;
            // 隔点检查，够用且便宜
            const size_t step = o.body.size() > 80 ? 3 : 2;
            for (size_t k = 0; k < o.body.size(); k += step) {
                if (len2(o.body[k] - p) < rr2) return true;
            }
        }
        return false;
    }

    /** @brief AI：抢食 / 抢道具 / 避障 / 以大欺小预判拦截 / 安全区规避 / 用护盾与导弹。 */
    void ai_think(Snake& s, float dt) {
        s.ai_think_t -= dt;
        s.ai_boost_t -= dt;
        if (s.ai_think_t > 0.0f) {
            s.input_dir = s.ai_dir;
            return;
        }
        const AiTuning T = tune;   // 本帧采用的难度参数
        s.ai_think_t = T.think;

        // --- 目标选择 ---
        V2 heading(std::cos(s.angle), std::sin(s.angle));
        V2 target = s.pos + heading * 220.0f;
        float best = 1e30f;
        // 蛇的转弯半径约等于身体半径的 2.6 倍：太近又不在正前方的食物会永远绕圈吃不到，直接跳过
        const float kOrbitR = s.radius * T.orbit_mul + 24.0f;
        for (const auto& f : foods) {
            const float d2 = len2(f.p - s.pos);
            if (d2 > T.food_view * T.food_view) continue;
            const float d = std::sqrt(d2);
            if (d < kOrbitR && dot(norm(f.p - s.pos), heading) < 0.45f) continue;
            const float sc = d2 * (f.kind == 1 ? T.big_food : (f.kind == 2 ? T.big_food * 0.5f : 1.0f));
            if (sc < best) { best = sc; target = f.p; }
        }
        // 抢道具（逃亡模式抢宝箱）
        for (const auto& it : items) {
            if (it.type == ItemType::BoostRing) continue;
            if (mode == Mode::Escape) {
                if (it.type != ItemType::Crate) continue;
            } else if (it.type == ItemType::Crate) {
                continue;
            }
            if (mode == Mode::Escape && !in_zone(it.p)) continue;
            if (it.type == ItemType::Shield && s.shield_held > 0) continue;
            const float d2 = len2(it.p - s.pos);
            if (d2 > T.food_view * T.food_view) continue;
            const float d = std::sqrt(d2);
            if (d < kOrbitR && dot(norm(it.p - s.pos), heading) < 0.45f) continue;
            const float sc = d2 * 0.55f;
            if (sc < best) { best = sc; target = it.p; }
        }

        // 以大打小：附近有更短的敌人时，瞄准它前方的拦截点（简单难度不围杀）
        if (T.hunt) {
            for (const auto& o : snakes) {
                if (&o == &s || !o.alive || friendly(s, o) || o.minion) continue;
                if (s.length < o.length * T.hunt_ratio) continue;
                const V2 d = o.pos - s.pos;
                const float dd = len(d);
                if (dd > T.hunt_range || dd < 50.0f) continue;
                const V2 od(std::cos(o.angle), std::sin(o.angle));
                if (dot(norm(d), od) < -0.2f) continue;   // 对方背对着我才好绕
                target = o.pos + od * 130.0f;
                break;
            }
        }

        // 太空逃亡：往安全区中心跑，并远离辐射区边界
        if (mode == Mode::Escape) {
            const float m = 80.0f;
            const bool outside_or_edge = s.pos.x < zx + m || s.pos.y < zy + m ||
                                         s.pos.x > zx + zw - m || s.pos.y > zy + zh - m;
            if (outside_or_edge) target = V2(zx + zw * 0.5f, zy + zh * 0.5f);
        } else {
            // 贴边时回拉到场地中心
            const float edge = 130.0f;
            if (s.pos.x < edge || s.pos.y < edge || s.pos.x > W - edge || s.pos.y > H - edge)
                target = V2(W * 0.5f, H * 0.5f);
        }

        const V2 want = norm(target - s.pos);
        const float base = std::atan2(want.y, want.x);

        // --- 候选方向打分：前方探测 + 贴近目标 ---
        static const float kOffs[7] = {0.0f, 0.33f, -0.33f, 0.7f, -0.7f, 1.15f, -1.15f};
        float best_ang = s.angle;
        float best_sc = -1e30f;
        for (int c = 0; c < 7; ++c) {
            const float ang = s.angle + kOffs[c];
            float sc = -std::fabs(wrap_angle(ang - base)) * 60.0f;
            // 滞回：偏好保持当前方向 / 小幅修正，避免候选方向来回横跳
            sc += (c == 0 ? 18.0f : 0.0f) - std::fabs(kOffs[c]) * 12.0f;
            const V2 dir(std::cos(ang), std::sin(ang));
            const float look = (s.radius * 2.0f + 66.0f) * T.probe;
            // 近 / 远两个探测点：越近撞上扣得越多
            if (probe_blocked(s, s.pos + dir * look, T.margin - 2.0f)) sc -= 520.0f;
            if (probe_blocked(s, s.pos + dir * (look * 1.65f), T.margin + 6.0f)) sc -= 760.0f;
            if (sc > best_sc) { best_sc = sc; best_ang = ang; }
        }
        s.ai_dir = V2(std::cos(best_ang), std::sin(best_ang));
        s.input_dir = s.ai_dir;

        // --- 危急时自动开护盾 ---
        if (best_sc < -260.0f && s.shield_held > 0 && s.shield_t <= 0.0f)
            do_action(s, 1);
        // --- 有导弹就偶尔朝最近的敌人打一发 ---
        if (s.missiles > 0 && (rng() % 100) < 5) do_action(s, 2);

        // --- 加速：路况安全且长度充足时偶尔冲刺 ---
        const bool safe = best_sc > -220.0f;
        if (s.ai_boost_t < -0.25f) s.ai_boost_t = -0.25f;
        if (s.ai_boost_t <= 0.0f) {
            if (safe && s.length > T.boost_len && (float)(rng() % 100) < T.boost_pct) {
                s.ai_boost_t = T.boost_dur + (float)(rng() % 55) / 100.0f;
            } else {
                s.ai_boost_t = 0.0f;
            }
        }
        s.want_boost = s.ai_boost_t > 0.0f && s.length > T.boost_len && safe;
    }
};

}  // namespace snake
