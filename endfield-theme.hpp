// ============================================================================
//  endfield-theme.hpp — 《明日方舟：终末地》工业编辑风主题（for aino v0.5.8）
//
//  把这份头文件放到 aino.hpp 同目录，包含它就会把 aino 的默认主题替换成
//  「终末地」主题：纸白 / 烟黑的底、墨色的字、一处 #FFFA00 的信号黄，
//  外加切角、角括号、取景角、刻度环、斜纹、警示条、分节标题等母题与组件。
//
//  用法（两种包含顺序都可以）：
//      #define AINO_IMPLEMENTATION
//      #include "endfield-theme.hpp"       // 自动 include 同目录的 aino.hpp
//
//  命名约定：主题文件统一叫 <name>-theme.hpp；主题头在包含时通过
//  aino::set_default_theme_provider() 注册自己，之后创建的 Window 默认就是
//  这个主题（多个主题头同时包含时，后包含的生效）。
//
//  设计依据：https://github.com/icaruszezen/endfield-ui （MIT，非官方爱好者项目）
//  本文件是原创的 C++ 实现，不包含任何官方素材。
// ============================================================================
#pragma once

#include "aino.hpp"

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <string>
#include <unordered_map>
#include <vector>

namespace aino {
namespace endfield {

// ---------------------------------------------------------------------------
//  1. 设计令牌（数值取自 endfield-ui 的 theme.css，README 里注明来源）
// ---------------------------------------------------------------------------

/** @brief 终末地的完整色板：在 aino::Theme 的语义字段之外保留母题与角色色。 */
struct Palette {
    // 表面
    Color surface;           // 页面底：纸白 / 烟黑
    Color surface_raised;    // 抬升面：面板、浮层
    Color surface_sunken;    // 下沉面：侧栏、凹槽
    Color surface_muted;     // 更重一档的中性面
    Color surface_inverse;   // 与当前主题相反的整块底

    // 文字
    Color ink;               // 主要文字：墨
    Color ink_secondary;     // 次级文字
    Color ink_tertiary;      // 弱提示（括号、微文字）
    Color ink_disabled;      // 禁用
    Color ink_inverse;       // 反色块上的文字

    // 线
    Color line;              // 分隔线
    Color line_strong;       // 强分隔线、输入框边

    // 行动与选中（信号黄）
    Color action;            // #FFFA00
    Color action_pressed;    // #EEEA00
    Color on_action;         // 信号黄上的墨字
    Color accent_ink;        // 亮底上的深黄文字档
    Color accent_ink_inverse;// 反色块上的强调记号

    // 中性控件与按钮
    Color control;
    Color control_hover;
    Color control_pressed;
    Color on_control;
    Color button;             // control 变体按钮底（暗色为半透明白）
    Color button_hover;
    Color button_pressed;
    Color on_button;
    Color disabled;
    Color on_disabled;

    // 焦点与遮罩
    Color focus;
    Color scrim;

    // 状态（文字级，对比度 ≥ 4.5:1）
    Color danger;
    Color success;
    Color warning;
    Color info;

    // 角色色 / 装饰色（游戏界面取色）
    Color notice;             // 橙：通知、倒计时、数量
    Color gain;               // 荧光黄绿：增益
    Color data;               // 蓝：量值图表
    Color region;             // 青：地区主题
    Color alert;              // 红：危险
    Color alert_fill;         // 红色按钮底
    Color confirm;            // 绿：确认
    Color special;            // 紫：特殊
    Color rarity[4];          // 稀有度 1..4
    Color reg_magenta;        // 注册色条：品红
    Color reg_cyan;           // 注册色条：青
    Color reg_yellow;         // 注册色条：黄

    bool dark = false;
};

/** @brief 亮色色板（纸白底、墨字、信号黄）。 */
inline Palette light_palette() {
    Palette p;
    p.dark = false;
    p.surface          = Color::hex(0xFFFFFF);
    p.surface_raised   = Color::hex(0xFAFAFA);
    p.surface_sunken   = Color::hex(0xF2F2F2);
    p.surface_muted    = Color::hex(0xE6E6E6);
    p.surface_inverse  = Color::hex(0x191919);

    p.ink              = Color::hex(0x191919);
    p.ink_secondary    = Color::hex(0x626262);
    p.ink_tertiary     = Color::hex(0x8A8A8A);
    p.ink_disabled     = Color::hex(0xB3B3B3);
    p.ink_inverse      = Color::hex(0xFFFFFF);

    p.line             = Color::hex(0xD9D9D9);
    p.line_strong      = Color::hex(0xB3B3B3);

    p.action           = Color::hex(0xFFFA00);
    p.action_pressed   = Color::hex(0xEEEA00);
    p.on_action        = Color::hex(0x191919);
    p.accent_ink       = Color::hex(0x6B5D00);
    p.accent_ink_inverse = Color::hex(0xFFFA00);

    p.control          = Color::hex(0x383838);
    p.control_hover    = Color::hex(0x484848);
    p.control_pressed  = Color::hex(0x282828);
    p.on_control       = Color::hex(0xEEEEEE);
    p.button           = Color::hex(0x383838);
    p.button_hover     = Color::hex(0x484848);
    p.button_pressed   = Color::hex(0x282828);
    p.on_button        = Color::hex(0xEEEEEE);
    p.disabled         = Color::hex(0xB3B3B3);
    p.on_disabled      = Color::hex(0x626262);

    p.focus            = Color::hex(0x191919);
    p.scrim            = Color::rgba(0, 0, 0, 128);

    p.danger           = Color::hex(0xDE0909);
    p.success          = Color::hex(0x007F43);
    p.warning          = Color::hex(0xB74E00);
    p.info             = Color::hex(0x25759F);

    p.notice           = Color::hex(0xFC6C00);
    p.gain             = Color::hex(0xBCE41D);
    p.data             = Color::hex(0x2A84B4);
    p.region           = Color::hex(0x06A2A2);
    p.alert            = Color::hex(0xF62A2A);
    p.alert_fill       = Color::hex(0xDE0909);
    p.confirm          = Color::hex(0x00D872);
    p.special          = Color::hex(0x904EF0);
    p.rarity[0]        = Color::hex(0x24BAFC);
    p.rarity[1]        = Color::hex(0x904EF6);
    p.rarity[2]        = Color::hex(0xFCBA00);
    p.rarity[3]        = Color::hex(0xFC6C00);
    p.reg_magenta      = Color::hex(0xEC008C);
    p.reg_cyan         = Color::hex(0x00AEEF);
    p.reg_yellow       = Color::hex(0xFFF200);
    return p;
}

/** @brief 暗色色板（烟黑底、近白字、信号黄）。 */
inline Palette dark_palette() {
    Palette p;
    p.dark = true;
    p.surface          = Color::hex(0x141414);
    p.surface_raised   = Color::hex(0x1F1F1F);
    p.surface_sunken   = Color::hex(0x000000);
    p.surface_muted    = Color::hex(0x282828);
    p.surface_inverse  = Color::hex(0xFAFAFA);

    p.ink              = Color::hex(0xFAFAFA);
    p.ink_secondary    = Color::hex(0xB3B3B3);
    p.ink_tertiary     = Color::hex(0x8A8A8A);
    p.ink_disabled     = Color::hex(0x626262);
    p.ink_inverse      = Color::hex(0x191919);

    p.line             = Color::hex(0x383838);
    p.line_strong      = Color::hex(0x626262);

    p.action           = Color::hex(0xFFFA00);
    p.action_pressed   = Color::hex(0xEEEA00);
    p.on_action        = Color::hex(0x191919);
    p.accent_ink       = Color::hex(0xFFFA00);
    p.accent_ink_inverse = Color::hex(0x6B5D00);

    p.control          = Color::hex(0x383838);
    p.control_hover    = Color::hex(0x484848);
    p.control_pressed  = Color::hex(0x282828);
    p.on_control       = Color::hex(0xEEEEEE);
    // 暗色主题下按钮是半透明白：压在任何暗面上都比那一面亮一档
    p.button           = Color::rgba(255, 255, 255, 51);   // 20%
    p.button_hover     = Color::rgba(255, 255, 255, 77);   // 30%
    p.button_pressed   = Color::rgba(255, 255, 255, 38);   // 15%
    p.on_button        = Color::hex(0xD9D9D9);
    p.disabled         = Color::hex(0x282828);
    p.on_disabled      = Color::hex(0x626262);

    p.focus            = Color::hex(0xFFFA00);
    p.scrim            = Color::rgba(0, 0, 0, 178);

    p.danger           = Color::hex(0xF74040);
    p.success          = Color::hex(0x00D872);
    p.warning          = Color::hex(0xFC6C00);
    p.info             = Color::hex(0x2D8FC2);

    // 角色色、稀有度、注册色在亮暗两个主题下相同
    p.notice           = Color::hex(0xFC6C00);
    p.gain             = Color::hex(0xBCE41D);
    p.data             = Color::hex(0x2A84B4);
    p.region           = Color::hex(0x06A2A2);
    p.alert            = Color::hex(0xF62A2A);
    p.alert_fill       = Color::hex(0xDE0909);
    p.confirm          = Color::hex(0x00D872);
    p.special          = Color::hex(0x904EF0);
    p.rarity[0]        = Color::hex(0x24BAFC);
    p.rarity[1]        = Color::hex(0x904EF6);
    p.rarity[2]        = Color::hex(0xFCBA00);
    p.rarity[3]        = Color::hex(0xFC6C00);
    p.reg_magenta      = Color::hex(0xEC008C);
    p.reg_cyan         = Color::hex(0x00AEEF);
    p.reg_yellow       = Color::hex(0xFFF200);
    return p;
}

/** @brief 按明暗取色板。 */
inline Palette palette(bool dark) { return dark ? dark_palette() : light_palette(); }

/** @brief 从当前 aino 主题反查终末地色板（自定义组件里用这个）。 */
inline Palette palette(const Theme& t) { return palette(t.is_dark()); }

// ---------------------------------------------------------------------------
//  2. Theme 映射：把终末地令牌填进 aino 的语义主题
// ---------------------------------------------------------------------------

/** @brief 生成终末地主题（dark=false 纸白，dark=true 烟黑）；默认主题就是它。 */
inline Theme theme(bool dark) {
    const Palette p = palette(dark);
    Theme t = dark ? Theme::dark() : Theme::light();

    // ---- 文字 ----
    t.label   = p.ink;
    t.label2  = p.ink_secondary;
    t.label3  = p.ink_tertiary;
    t.label4  = p.ink_disabled;
    t.label5  = p.line;

    // ---- 表面 ----
    t.window_bg    = p.surface;
    t.control_bg   = p.surface_raised;
    t.card_bg      = p.surface_raised;
    t.sidebar_bg   = p.surface_sunken;
    t.title_bg     = p.surface;
    t.popover_bg   = p.surface_raised;
    t.tooltip_bg   = p.surface_raised;
    t.tooltip_stroke = p.line_strong;
    t.separator    = p.line;
    t.input_border = p.line_strong;
    t.overlay      = p.scrim;
    t.shadow_color = dark ? Color::rgba(0, 0, 0, 150) : Color::rgba(0, 0, 0, 40);
    t.scrollbar    = p.ink.with_alpha(110);
    t.track        = p.line;
    t.row_alt      = p.ink.with_alpha(10);
    t.table_sel    = p.action;
    t.table_sel_inactive = p.ink.with_alpha(30);

    // ---- 控件的叠加填充：终末地不用半透明叠层，换成一套中性实色档 ----
    t.fill       = p.ink.with_alpha(18);
    t.fill2      = dark ? Color::rgba(255, 255, 255, 26) : p.surface_sunken;  // 次要按钮 / 轻灰块
    t.fill3      = p.surface_raised;                                          // 面板默认底
    t.fill4      = dark ? Color::hex(0x303030) : Color::hex(0xE0E0E0);  // 选中页签 / 压深一档
    t.fill5      = p.ink.with_alpha(8);
    t.fill_hover = dark ? Color::rgba(255, 255, 255, 40) : p.surface_sunken;
    t.fill_press = dark ? Color::rgba(255, 255, 255, 28) : p.surface_muted;

    // ---- 强调色 ----
    t.tint            = p.action;
    t.tint_foreground = p.on_action;
    t.focus_ring      = p.focus;
    t.on_red          = Color::white();

    t.blue   = p.data;
    t.red    = p.alert;
    t.orange = p.notice;
    t.yellow = p.action;
    t.green  = p.confirm;
    t.mint   = p.gain;
    t.teal   = p.region;
    t.cyan   = p.info;
    t.indigo = p.special;
    t.purple = p.special;
    t.pink   = p.reg_magenta;
    t.brown  = Color::hex(0x8A6A4A);
    t.gray   = p.ink_tertiary;

    // ---- 度量：终末地是硬朗的直角 + 微圆角，没有 macOS 的连续圆角 ----
    t.corner_smoothing = 0.0f;
    t.radius     = 4.0f;   // 按钮、输入框（rounded-sm 4px）
    t.radius_sm  = 2.0f;   // 小徽标（rounded-xs 2px）
    t.radius_lg  = 4.0f;   // 菜单 / 弹层
    t.radius_xl  = 2.0f;   // 面板（默认直角，留 2px 抗锯齿柔化）
    t.radius_full = 9999.0f;

    t.font_size   = 14.0f;
    t.line_height = 22.0f;
    t.pad_x       = 16.0f;
    t.pad_y       = 8.0f;

    // 五档：Mini / Small / Medium / Large / XL
    const float h[5]     = {26.0f, 32.0f, 40.0f, 48.0f, 56.0f};
    const float rad[5]   = {2.0f, 4.0f, 4.0f, 4.0f, 4.0f};
    const float font[5]  = {12.0f, 13.0f, 14.0f, 16.0f, 18.0f};
    const float line[5]  = {16.0f, 18.0f, 20.0f, 22.0f, 26.0f};
    const float padx[5]  = {10.0f, 16.0f, 24.0f, 28.0f, 32.0f};
    const float pady[5]  = {4.0f, 6.0f, 8.0f, 10.0f, 14.0f};
    for (int i = 0; i < 5; ++i) {
        t.size_h[i] = h[i];
        t.size_radius[i] = rad[i];
        t.size_font[i] = font[i];
        t.size_line[i] = line[i];
        t.size_padx[i] = padx[i];
        t.size_pady[i] = pady[i];
    }
    return t;
}

inline Theme light() { return theme(false); }
inline Theme dark() { return theme(true); }

/** @brief 默认主题提供者（注册给 aino；Window 构造时调用 provider(false)）。 */
inline Theme provider(bool dark) { return theme(dark); }

/** @brief 显式把终末地主题应用到窗口（切换亮暗时用）。 */
inline void apply(Window& window, bool dark = false) { window.set_theme(theme(dark)); }

// ---------------------------------------------------------------------------
//  3. 常量：切角、时长、位移
// ---------------------------------------------------------------------------

inline constexpr float kCutSm = 6.0f;     ///< 小切角
inline constexpr float kCutMd = 10.0f;    ///< 标准切角
inline constexpr float kCutLg = 16.0f;    ///< 大切角

// 终末地动效：短、硬、有因果。“动得短，动得硬”：0.2–0.3 秒为主，不用弹跳。
inline constexpr float kInstant = 0.05f;  ///< 按下的即时反馈（50ms）
inline constexpr float kFast    = 0.20f;  ///< 颜色、透明度
inline constexpr float kBase    = 0.30f;  ///< 位移、展开、形变（默认档）
inline constexpr float kSlow    = 0.40f;  ///< 较大面积的移动
inline constexpr float kSlower  = 0.60f;  ///< 入场

// ---------------------------------------------------------------------------
//  4. 内部小工具
// ---------------------------------------------------------------------------

namespace detail {

/** @brief 给组件派生稳定子动画 ID（同一组件的 hover/press/sel 各占一个槽）。 */
inline uint64_t anim_id(uint64_t base, uint32_t slot) {
    return base * 0x100000001B3ull ^ (uint64_t(slot) * 0xC2B2AE3D27D4EB4Full);
}

/** @brief FNV-1a 字符串哈希，方便把字符串当成稳定 ID。 */
inline uint64_t hash_id(const char* s, uint64_t salt = 1469598103934665603ull) {
    uint64_t h = salt;
    if (!s) return h;
    for (; *s; ++s) { h ^= uint64_t(static_cast<unsigned char>(*s)); h *= 1099511628211ull; }
    return h ? h : 1;
}

inline float clamp01(float v) { return v < 0.0f ? 0.0f : (v > 1.0f ? 1.0f : v); }

inline Color alpha(Color c, float a01) {
    c.a = static_cast<uint8_t>(std::clamp(float(c.a) * a01, 0.0f, 255.0f));
    return c;
}

inline Color rgba_of(const Color& c, int a) {
    return Color::rgba(c.r, c.g, c.b, static_cast<uint8_t>(std::clamp(a, 0, 255)));
}

/** @brief 把 UTF-8 字符串拆成字符（单码点），给字距、跑马灯用。 */
inline std::vector<std::string> utf8_chars(const std::string& s) {
    std::vector<std::string> out;
    for (size_t i = 0; i < s.size();) {
        unsigned char c = static_cast<unsigned char>(s[i]);
        size_t n = 1;
        if (c >= 0xF0) n = 4; else if (c >= 0xE0) n = 3; else if (c >= 0xC0) n = 2;
        n = std::min(n, s.size() - i);
        out.push_back(s.substr(i, n));
        i += n;
    }
    return out;
}

/** @brief 入场动画的起始时刻表（按 id 记录首次出现的 ui.time()）。 */
inline std::unordered_map<uint64_t, float>& intro_starts() {
    static std::unordered_map<uint64_t, float> starts;
    return starts;
}

/**
 * @brief 一次性入场进度（0→1）：首次调用记下起始时刻，播完自动停止请求帧。
 * @param delay 延迟秒数，用来做错开入场。
 * @return enable=false 时恒为 1。
 */
inline float intro(Ui& ui, uint64_t id, float duration = 0.30f, float delay = 0.0f, bool enable = true) {
    if (!enable) return 1.0f;
    auto& starts = intro_starts();
    auto it = starts.find(id);
    if (it == starts.end()) it = starts.emplace(id, ui.time()).first;
    const float t = (ui.time() - it->second - delay) / std::max(duration, 0.001f);
    const float v = clamp01(t);
    if (v < 1.0f) ui.request_animation_frame();
    return v;
}

/** @brief 清空入场动画的起始时刻表，下次绘制从头再播一遍。 */
inline void reset_intro() { intro_starts().clear(); }

}  // namespace detail

/** @brief 让所有入场动画重播（用于“REPLAY”按钮）。 */
inline void reset_intro() { detail::reset_intro(); }

// ---------------------------------------------------------------------------
//  5. 母题（纯绘制，无状态）
// ---------------------------------------------------------------------------

/** @brief 切角方向：切哪个（或哪几个）角，45°。 */
enum class Cut {
    TopRight,      ///< 右上切角（默认，最常用）
    BottomRight,   ///< 右下切角
    TopLeft,       ///< 左上切角
    BottomLeft,    ///< 左下切角
    BothRight,     ///< 右侧两个角都切
    BothLeft,      ///< 左侧两个角都切
    Diagonal,      ///< 对角切（左上 + 右下）
};

inline std::vector<Vec2> cut_polygon(const Rect& r, float cut, Cut corner) {
    const float k = std::clamp(cut, 0.0f, std::min(r.w, r.h) * 0.5f);
    const float l = r.left(), t = r.top(), rt = r.right(), b = r.bottom();
    switch (corner) {
        case Cut::TopRight:
            return {{l, t}, {rt - k, t}, {rt, t + k}, {rt, b}, {l, b}};
        case Cut::BottomRight:
            return {{l, t}, {rt, t}, {rt, b - k}, {rt - k, b}, {l, b}};
        case Cut::TopLeft:
            return {{l, t + k}, {l + k, t}, {rt, t}, {rt, b}, {l, b}};
        case Cut::BottomLeft:
            return {{l, t}, {rt, t}, {rt, b}, {l + k, b}, {l, b - k}};
        case Cut::BothRight:
            return {{l, t}, {rt - k, t}, {rt, t + k}, {rt, b - k}, {rt - k, b}, {l, b}};
        case Cut::BothLeft:
            return {{l, t + k}, {l + k, t}, {rt, t}, {rt, b}, {l + k, b}, {l, b - k}};
        case Cut::Diagonal:
            return {{l, t + k}, {l + k, t}, {rt - k, t}, {rt, t + k}, {rt, b - k}, {rt - k, b}, {l + k, b}, {l, b - k}};
    }
    return {{l, t}, {rt, t}, {rt, b}, {l, b}};
}

/** @brief 画一个切角矩形（45°，默认右上角）。 */
inline void fill_cut_rect(Ui& ui, const Rect& r, const Color& c, float cut = kCutMd,
                          Cut corner = Cut::TopRight) {
    if (r.empty() || c.a == 0) return;
    if (cut <= 0.05f) { ui.fill_rect(r, c); return; }
    ui.fill_polygon(cut_polygon(r, cut, corner), c);
}

/** @brief 画一个切角矩形的描边（沿轮廓画 1px 线）。 */
inline void stroke_cut_rect(Ui& ui, const Rect& r, const Color& c, float cut = kCutMd,
                            Cut corner = Cut::TopRight, float width = 1.0f) {
    if (r.empty() || c.a == 0) return;
    const std::vector<Vec2> pts = cut_polygon(r, cut, corner);
    for (size_t i = 0; i < pts.size(); ++i) {
        const Vec2& a = pts[i];
        const Vec2& b = pts[(i + 1) % pts.size()];
        ui.draw_line(a.x, a.y, b.x, b.y, c, width);
    }
}

/**
 * @brief 45° 斜纹（-45deg，6px 方格）。放在条带、深色按钮、未选区上做质感。
 * @param stripe 垂直方向条宽（细 0.75 / 中 1.5 / 粗 1.9）
 * @param period 水平重复间距（6px 方格 → 6）
 */
inline void hatch(Ui& ui, const Rect& box, const Color& c, float stripe = 1.9f, float period = 6.0f) {
    if (box.empty() || c.a == 0 || period <= 0.01f) return;
    ui.push_clip(box);
    const float sw = stripe * 1.41421356f;   // 水平方向上的条宽
    const float h = box.h;
    for (float x = box.x - h; x < box.right(); x += period) {
        const Vec2 pts[4] = {
            Vec2(x, box.bottom()),
            Vec2(x + sw, box.bottom()),
            Vec2(x + sw + h, box.top()),
            Vec2(x + h, box.top()),
        };
        ui.fill_polygon(std::vector<Vec2>(pts, pts + 4), c);
    }
    ui.pop_clip();
}

/** @brief 警示条纹：黄黑相间的 45° 宽条，只做窄条（6–12px 高）。 */
inline void hazard_stripe(Ui& ui, const Rect& box, float band = 12.0f) {
    if (box.empty()) return;
    const Color yellow = Color::hex(0xFFFA00);
    const Color black  = Color::hex(0x191919);
    const float period = band * 2.0f * 1.41421356f;  // 水平周期
    const float w      = band * 1.41421356f;         // 水平条宽
    ui.push_clip(box);
    ui.fill_rect(box, black);
    const float h = box.h;
    for (float x = box.x - h - period; x < box.right(); x += period) {
        const Vec2 pts[4] = {
            Vec2(x, box.bottom()),
            Vec2(x + w, box.bottom()),
            Vec2(x + w + h, box.top()),
            Vec2(x + h, box.top()),
        };
        ui.fill_polygon(std::vector<Vec2>(pts, pts + 4), yellow);
    }
    ui.pop_clip();
}

/** @brief 点阵纹理（浅色按钮 / 浅色底上的淡点）。 */
inline void dot_grid(Ui& ui, const Rect& box, const Color& c, float spacing = 4.0f, float size = 1.0f) {
    if (box.empty() || c.a == 0 || spacing <= 0.5f) return;
    ui.push_clip(box);
    for (float y = box.y + spacing * 0.5f; y < box.bottom(); y += spacing)
        for (float x = box.x + spacing * 0.5f; x < box.right(); x += spacing)
            ui.fill_rect(Rect(std::round(x), std::round(y), size, size), c);
    ui.pop_clip();
}

/**
 * @brief 角括号（四个 L 形短线）：选中一格、标记范围。
 * @param progress 0..1 每段短线从角的顶点伸到满长（落位动画）
 */
inline void corner_brackets(Ui& ui, const Rect& box, const Color& c, float arm = 12.0f,
                            float width = 2.0f, float offset = 4.0f, float progress = 1.0f) {
    if (c.a == 0 || progress <= 0.01f) return;
    const Rect r = box.expand(offset);
    const float a = arm * std::clamp(progress, 0.0f, 1.0f);
    // 左上
    ui.fill_rect(Rect(r.left(), r.top(), a, width), c);
    ui.fill_rect(Rect(r.left(), r.top(), width, a), c);
    // 右上
    ui.fill_rect(Rect(r.right() - a, r.top(), a, width), c);
    ui.fill_rect(Rect(r.right() - width, r.top(), width, a), c);
    // 左下
    ui.fill_rect(Rect(r.left(), r.bottom() - width, a, width), c);
    ui.fill_rect(Rect(r.left(), r.bottom() - a, width, a), c);
    // 右下
    ui.fill_rect(Rect(r.right() - a, r.bottom() - width, a, width), c);
    ui.fill_rect(Rect(r.right() - width, r.bottom() - a, width, a), c);
}

/** @brief 取景角：和角括号同形，但臂更长、线更细，标记“正在查看的范围”。 */
inline void viewfinder(Ui& ui, const Rect& box, const Color& c, float arm = 20.0f,
                       float width = 1.5f, bool crosshair = false) {
    corner_brackets(ui, box, c, arm, width, 0.0f, 1.0f);
    if (crosshair) {
        const float cx = box.cx(), cy = box.cy(), s = 6.0f;
        ui.fill_rect(Rect(cx - s, cy - 0.5f, s * 2.0f, 1.0f), c);
        ui.fill_rect(Rect(cx - 0.5f, cy - s, 1.0f, s * 2.0f), c);
    }
}

/** @brief 注册色条：品红 / 青 / 黄三段细条（印刷套准记号）。 */
inline void registration_strip(Ui& ui, float x, float y, float height = 4.0f, float seg = 26.0f) {
    const Palette p = palette(false);
    ui.fill_rect(Rect(x, y, seg, height), p.reg_magenta);
    ui.fill_rect(Rect(x + seg, y, seg, height), p.reg_cyan);
    ui.fill_rect(Rect(x + seg * 2.0f, y, seg, height), p.reg_yellow);
}

/** @brief 画一个菱形（◆）。 */
inline void diamond(Ui& ui, float cx, float cy, float r, const Color& c) {
    const Vec2 pts[4] = {Vec2(cx, cy - r), Vec2(cx + r, cy), Vec2(cx, cy + r), Vec2(cx - r, cy)};
    ui.fill_polygon(std::vector<Vec2>(pts, pts + 4), c);
}

/** @brief 画一个正六边形（物品格中央的符号）。 */
inline void hexagon(Ui& ui, float cx, float cy, float r, const Color& c, float rotation_deg = 30.0f) {
    std::vector<Vec2> pts;
    pts.reserve(6);
    const float a0 = rotation_deg * 3.14159265f / 180.0f;
    for (int i = 0; i < 6; ++i) {
        const float a = a0 + float(i) * 3.14159265f / 3.0f;
        pts.push_back(Vec2(cx + std::cos(a) * r, cy + std::sin(a) * r));
    }
    ui.fill_polygon(pts, c);
}

/**
 * @brief 终末地的斜箭头（↘）：分节标题滑块里、text 按钮结尾都用它。
 * @param rotate_deg 0 = 指向右下；负值朝右上方向抬起（入场动画从 -48° 转到 0）
 */
inline void diag_arrow(Ui& ui, float cx, float cy, float length, const Color& c,
                       float rotate_deg = 0.0f, float thickness = 2.2f) {
    Transform tf;
    tf.rotate = rotate_deg;
    tf.origin = Vec2(cx, cy);
    ui.push_transform(tf);
    const float dx = 0.70710678f, dy = 0.70710678f;   // 指向右下
    const float hx = length * 0.5f * dx, hy = length * 0.5f * dy;
    const float tip_x = cx + hx, tip_y = cy + hy;
    ui.draw_line(cx - hx, cy - hy, tip_x, tip_y, c, thickness);
    const float head = length * 0.42f;
    // 两翼：沿 -dir ± perp，perp = (-dy, dx)
    const float w1x = tip_x - head * dx - head * 0.78f * dy;
    const float w1y = tip_y - head * dy + head * 0.78f * dx;
    const float w2x = tip_x - head * dx + head * 0.78f * dy;
    const float w2y = tip_y - head * dy - head * 0.78f * dx;
    ui.draw_line(w1x, w1y, tip_x, tip_y, c, thickness);
    ui.draw_line(w2x, w2y, tip_x, tip_y, c, thickness);
    ui.pop_transform();
}

/** @brief 带字距的文字（英文小标、追踪标题）。返回总宽度。 */
inline float tracked_text(Ui& ui, const std::string& text, const Rect& box, const Color& c,
                          float font_size, int weight = 500, float tracking = 0.8f,
                          Align align = Align::Left) {
    if (text.empty() || c.a == 0) return 0.0f;
    const std::vector<std::string> chars = detail::utf8_chars(text);
    std::vector<float> ws;
    float total = 0.0f;
    for (const auto& ch : chars) {
        const float w = ui.text_width(ch, font_size, weight);
        ws.push_back(w);
        total += w;
    }
    total += tracking * float(chars.size() > 0 ? chars.size() - 1 : 0);
    float x = box.x;
    if (align == Align::Center) x = box.cx() - total * 0.5f;
    else if (align == Align::Right) x = box.right() - total;
    Style st;
    st.font_size = font_size;
    st.font_weight = weight;
    st.align = Align::Left;
    st.valign = VAlign::Middle;
    for (size_t i = 0; i < chars.size(); ++i) {
        ui.draw_text(chars[i], Rect(x, box.y, ws[i] + 4.0f, box.h), c, st);
        x += ws[i] + tracking;
    }
    return total;
}

/** @brief 巨型底纹字（ghost text）：用极低透明度的墨色大字压在主视觉后面。 */
inline void ghost_text(Ui& ui, const std::string& text, const Rect& box, Color color,
                       float font_size, Align align = Align::Right) {
    if (text.empty() || color.a == 0) return;
    Style st;
    st.font_size = font_size;
    st.font_weight = 700;
    st.align = align;
    st.valign = VAlign::Middle;
    ui.draw_text(text, box, color, st);
}

/** @brief 极细网格（测绘底纹），只画 1px 线。 */
inline void grid(Ui& ui, const Rect& box, const Color& c, float spacing = 24.0f) {
    if (box.empty() || c.a == 0) return;
    ui.push_clip(box);
    for (float x = box.x; x <= box.right() + 0.01f; x += spacing)
        ui.fill_rect(Rect(std::floor(x), box.y, 1.0f, box.h), c);
    for (float y = box.y; y <= box.bottom() + 0.01f; y += spacing)
        ui.fill_rect(Rect(box.x, std::floor(y), box.w, 1.0f), c);
    ui.pop_clip();
}

/**
 * @brief 刻度环：一圈放射状刻度，active 区间加粗变亮（详情面板 / 仪表）。
 * @param count      刻度数（48 左右最像终末地）
 * @param active_lo  高亮起点（0..1，顺时针从 12 点方向起算）
 * @param active_hi  高亮终点
 */
inline void tick_ring(Ui& ui, float cx, float cy, float radius, int count,
                      float active_lo, float active_hi,
                      const Color& base, const Color& active,
                      float tick = 6.0f, float thickness = 1.2f, int major_every = 4) {
    if (count <= 0 || radius <= 0.0f) return;
    for (int i = 0; i < count; ++i) {
        const float u = float(i) / float(count);
        // aino 屏幕坐标：角度 0 = 3 点方向；这里让 0 从 12 点方向起
        const float ang = -1.5707963f + u * 6.2831853f;
        const bool major = (major_every > 0) && (i % major_every == 0);
        bool hot = false;
        if (active_hi >= active_lo) hot = (u >= active_lo && u <= active_hi);
        else                        hot = (u >= active_lo || u <= active_hi);
        const float len = hot ? tick * 1.55f : (major ? tick : tick * 0.55f);
        const float r0 = radius - len * 0.5f, r1 = radius + len * 0.5f;
        ui.draw_line(cx + std::cos(ang) * r0, cy + std::sin(ang) * r0,
                     cx + std::cos(ang) * r1, cy + std::sin(ang) * r1,
                     hot ? active : base, hot ? thickness * 1.5f : thickness);
    }
}

/** @brief 方形进度条（终末地是直角 + 信号黄填充，不用胶囊）。 */
inline void progress_bar(Ui& ui, const Rect& box, float value, const Color& fill, const Color& track) {
    ui.fill_rect(box, track);
    const float w = box.w * std::clamp(value, 0.0f, 1.0f);
    if (w > 0.5f) ui.fill_rect(Rect(box.x, box.y, w, box.h), fill);
}

// ---------------------------------------------------------------------------
//  6. 动效
// ---------------------------------------------------------------------------

/**
 * @brief 终末地的“闪烁点亮”曲线：三次短促闪烁后亮起（0.6s，官网实测节奏）。
 * @param t 0..1 的归一化时间
 * @return 0..1 的不透明度
 */
inline float flicker(float t) {
    t = std::clamp(t, 0.0f, 1.0f);
    if (t <= 0.01f) return 0.0f;
    if (t <= 0.10f) return 0.5f * (t / 0.10f);
    if (t <= 0.11f) return 0.5f * (1.0f - (t - 0.10f) / 0.01f);
    if (t <= 0.20f) return 0.5f * ((t - 0.11f) / 0.09f);
    if (t <= 0.21f) return 0.5f * (1.0f - (t - 0.20f) / 0.01f);
    if (t <= 0.40f) return 0.5f * ((t - 0.21f) / 0.19f);
    if (t <= 0.41f) return 0.5f * (1.0f - (t - 0.40f) / 0.01f);
    return std::clamp((t - 0.41f) / 0.59f, 0.0f, 1.0f);
}

/** @brief 跑马灯：文字比盒子宽时滚动（约 20s 走完一轮，走到头停一下再重来）。 */
inline void marquee(Ui& ui, const Rect& box, const std::string& text, float font_size,
                    const Color& c, float speed = 36.0f, bool animate = true) {
    Style st;
    st.font_size = font_size;
    st.font_weight = 500;
    st.align = Align::Left;
    st.valign = VAlign::Middle;
    const float tw = ui.text_width(text, font_size, 500);
    if (tw <= box.w || !animate) {
        ui.push_clip(box);
        ui.draw_text(text, box, c, st);
        ui.pop_clip();
        return;
    }
    const float gap = 64.0f;
    const float span = tw + gap;
    const float off = std::fmod(ui.time() * speed, span);
    ui.push_clip(box);
    ui.draw_text(text, Rect(box.x - off, box.y, tw + 8.0f, box.h), c, st);
    ui.draw_text(text, Rect(box.x - off + span, box.y, tw + 8.0f, box.h), c, st);
    ui.pop_clip();
    ui.request_animation_frame();
}

/** @brief 不确定进度条：宽 40% 的色块在轨道上匀速往返（1.2s 单程）。 */
inline void loading_bar(Ui& ui, const Rect& box, float value_unused, bool animate = true,
                        const Color* fill = nullptr, const Color* track = nullptr) {
    (void)value_unused;
    const Palette p = palette(ui.theme());
    const Color tr = track ? *track : p.line.with_alpha(120);
    const Color fl = fill ? *fill : p.action;
    ui.fill_rect(box, tr);
    const float w = box.w * 0.40f;
    float u = 0.0f;
    if (animate) {
        const float ph = std::fmod(ui.time() / 1.2f, 2.0f);
        u = ph < 1.0f ? ph : 2.0f - ph;
        ui.request_animation_frame();
    }
    ui.fill_rect(Rect(box.x + (box.w - w) * u, box.y, w, box.h), fl);
}

// ---------------------------------------------------------------------------
//  7. 组件
// ---------------------------------------------------------------------------

/** @brief 一次指针交互的结果（鼠标按下即触发，适合主题组件；键盘无障碍用 aino 原生控件）。 */
struct Press {
    bool hovered = false;
    bool pressed = false;
    bool clicked = false;
};

inline Press press_state(Ui& ui, const Rect& box, bool enabled = true) {
    Press r;
    if (!enabled) return r;
    const Input& in = ui.input();
    r.hovered = ui.hovered(box);
    r.pressed = r.hovered && in.down[0];
    r.clicked = r.hovered && in.pressed[0];
    return r;
}

/** @brief 按钮的语义变体（对应 endfield-ui 的 action / control / light / text / danger）。 */
enum class ButtonVariant {
    Action,   ///< 信号黄 + 墨字 + 右侧分隔线（每屏最多一个主要行动）
    Control,  ///< 默认：深灰底（暗色为半透明白）
    Light,    ///< 浅灰底 + 点阵 + 墨字，用在深色底上
    Text,     ///< 无底、下划线 + 斜箭头
    Danger,   ///< 红底白字，只给不可逆操作
};

/**
 * @brief 终末地按钮。返回本帧是否被点击。
 * @param id 稳定唯一 ID（同一界面里每个按钮不同即可）
 */
inline bool button(Ui& ui, uint64_t id, const std::string& label, const Rect& box,
                   ButtonVariant variant = ButtonVariant::Control, bool disabled = false,
                   float font_size = 16.0f) {
    const Palette p = palette(ui.theme());
    const Press in = press_state(ui, box, !disabled);
    if (!disabled && in.hovered) ui.set_cursor(Cursor::Hand);
    const float th = ui.tween(detail::anim_id(id, 1), (in.hovered && !disabled) ? 1.0f : 0.0f, kFast, easing::out_cubic);
    const float tp = ui.tween(detail::anim_id(id, 2), (in.pressed && !disabled) ? 1.0f : 0.0f, kInstant, easing::out_cubic);

    Style ts;
    ts.font_size = font_size;
    ts.font_weight = 500;
    ts.align = Align::Center;
    ts.valign = VAlign::Middle;

    switch (variant) {
        case ButtonVariant::Action: {
            const Color bg = disabled ? p.disabled
                : p.action.mix(p.action, th).mix(p.action_pressed, tp);
            const Color fg = disabled ? p.on_disabled : p.on_action;
            fill_cut_rect(ui, box, bg, kCutMd, Cut::TopRight);
            // 右侧分隔线：on-action 以 10% → 15% → 20% 叠在信号黄上
            const int sep_a = static_cast<int>(std::lround(26.0f + 12.0f * th + 13.0f * tp));
            if (!disabled) {
                ui.fill_rect(Rect(box.right() - 13.0f, box.cy() - box.h * 0.26f, 1.0f, box.h * 0.52f),
                             detail::rgba_of(p.on_action, sep_a));
            }
            ui.draw_text(label, Rect(box.x, box.y, box.w - 22.0f, box.h), fg, ts);
            break;
        }
        case ButtonVariant::Control: {
            const Color bg = disabled ? p.disabled
                : p.button.mix(p.button_hover, th).mix(p.button_pressed, tp);
            const Color fg = disabled ? p.on_disabled
                : p.on_button.mix(Color::white(), th);
            ui.fill_rect(box, bg, 4.0f);
            ui.draw_text(label, box, fg, ts);
            break;
        }
        case ButtonVariant::Light: {
            const Color base  = Color::hex(0xF2F2F2);
            const Color hover = Color::hex(0xFAFAFA);
            const Color press = Color::hex(0xE6E6E6);
            const Color bg = disabled ? p.disabled : base.mix(hover, th).mix(press, tp);
            const Color fg = disabled ? p.on_disabled : Color::hex(0x191919);
            ui.fill_rect(box, bg, 4.0f);
            if (!disabled) dot_grid(ui, box.inset(2.0f, 2.0f), Color::rgba(25, 25, 25, 20), 4.0f, 1.0f);
            ui.draw_text(label, box, fg, ts);
            break;
        }
        case ButtonVariant::Danger: {
            const Color base  = p.alert_fill;
            const Color hover = Color::hex(0xC40808);
            const Color press = Color::hex(0xA80707);
            const Color bg = disabled ? p.disabled : base.mix(hover, th).mix(press, tp);
            const Color fg = disabled ? p.on_disabled : Color::white();
            ui.fill_rect(box, bg, 4.0f);
            ui.draw_text(label, box, fg, ts);
            break;
        }
        case ButtonVariant::Text: {
            const Color fg = disabled ? p.on_disabled : p.ink;
            const float a = disabled ? 0.55f : (0.72f + 0.28f * th);
            ui.draw_text(label, Rect(box.x, box.y, box.w - 18.0f, box.h), detail::alpha(fg, a), ts);
            // 下划线
            ui.fill_rect(Rect(box.x, box.bottom() - 2.0f, box.w - 18.0f, 1.0f), detail::alpha(fg, a));
            diag_arrow(ui, box.right() - 8.0f, box.cy() - 1.0f, 11.0f, detail::alpha(fg, a), 0.0f, 2.0f);
            break;
        }
    }
    return in.clicked && !disabled;
}

/**
 * @brief 终末地风格开关（替代原生胶囊开关）：方形轨道 + 右上切角，打开时整条变信号黄。
 *        轨道 50×26、拨块 16×16 方形，居中放进调用方给的 box。
 * @return 本帧是否切换了状态。
 */
inline bool toggle(Ui& ui, uint64_t id, bool* value, const Rect& box, bool disabled = false) {
    if (!value) return false;
    const Palette p = palette(ui.theme());
    const Press in = press_state(ui, box, !disabled);
    if (!disabled && in.hovered) ui.set_cursor(Cursor::Hand);
    const float t  = ui.tween(detail::anim_id(id, 1), *value ? 1.0f : 0.0f, kFast, easing::out_cubic);  // 关 → 开
    const float th = ui.tween(detail::anim_id(id, 2), (in.hovered && !disabled) ? 1.0f : 0.0f, kFast, easing::out_cubic);

    // 轨道：关 = 深灰（暗色下是半透明白），开 = 信号黄；悬停亮一档，按下再压深
    const float tw = std::min(50.0f, box.w), tht = std::min(26.0f, box.h);
    const Rect track = Rect::centered(box.cx(), box.cy(), tw, tht);
    const Color off_bg = p.button.mix(p.button_hover, th);
    const Color on_bg  = p.action.mix(p.action_pressed, in.pressed ? 0.65f : 0.0f);
    const Color bg     = disabled ? p.disabled : off_bg.mix(on_bg, t);
    fill_cut_rect(ui, track, bg, kCutSm, Cut::TopRight);
    // 关闭态描一圈 1px 线，暗色底上也能看清轨道边界；打开后淡出
    if (t < 0.98f && !disabled)
        stroke_cut_rect(ui, track.inset(0.5f), detail::alpha(p.line_strong, (1.0f - t) * 0.9f),
                        kCutSm, Cut::TopRight, 1.0f);

    // 拨块：方形小片，在轨道内左右滑动（位置内缩 3px，靠右时贴住轨道内沿）
    const float kw = 16.0f, kh = 16.0f, pad = 3.0f;
    const float x0 = track.x + pad, x1 = track.right() - pad - kw;
    const float kx = x0 + (x1 - x0) * t;
    const Color kc = disabled ? p.on_disabled : p.on_button.mix(p.on_action, t);
    ui.fill_rect(Rect(kx, track.cy() - kh * 0.5f, kw, kh), kc, 2.0f);

    if (in.clicked && !disabled) {
        *value = !*value;
        ui.request_animation_frame();
        return true;
    }
    return false;
}

/**
 * @brief 终末地风格滑杆（替代原生胶囊滑杆）：4px 细直轨道 + 信号黄已选段 + 10×24 方形竖条拨块。
 *        点击轨道或按住拖动都会立即跟手改值（没有缓动）；拨块两端各留半个宽度，不越出 box。
 * @return 本帧数值是否变化。
 */
inline bool slider(Ui& ui, uint64_t id, float* value, float min_value, float max_value,
                   const Rect& box, bool disabled = false) {
    if (!value || max_value <= min_value) return false;
    const Palette p = palette(ui.theme());
    const Input& in = ui.input();
    const float cy = box.cy();
    const float track_h = 4.0f, thumb_w = 10.0f, thumb_h = 24.0f;

    // 拖动状态表：按组件 id 记；鼠标松开即清除（inline 函数内的静态局部变量全进程共享）
    static std::unordered_map<uint64_t, bool> dragging;

    const float x0 = box.x + thumb_w * 0.5f, x1 = box.right() - thumb_w * 0.5f;
    const bool hovered = !disabled && ui.hovered(box.expand(3.0f));
    bool changed = false;
    if (!disabled) {
        if (hovered) ui.set_cursor(Cursor::Hand);
        if (in.pressed[0] && hovered) dragging[id] = true;   // 按下轨道：开始拖动（点一下也算）
        if (dragging[id]) {
            if (in.down[0]) {
                const float u = detail::clamp01((in.mouse.x - x0) / std::max(x1 - x0, 0.001f));
                const float nv = min_value + (max_value - min_value) * u;
                if (nv != *value) { *value = nv; changed = true; }
            } else {
                dragging[id] = false;                          // 松开：结束拖动
            }
        }
    }

    const float u  = detail::clamp01((*value - min_value) / (max_value - min_value));
    const float tx = x0 + (x1 - x0) * u;
    const float tp = ui.tween(detail::anim_id(id, 1), (hovered || dragging[id]) ? 1.0f : 0.0f, kFast, easing::out_cubic);

    // 轨道底 + 已选段（信号黄），直角
    ui.fill_rect(Rect(box.x, cy - track_h * 0.5f, box.w, track_h),
                 disabled ? detail::alpha(p.line, 0.6f) : p.line);
    if (tx > box.x + 0.5f)
        ui.fill_rect(Rect(box.x, cy - track_h * 0.5f, tx - box.x, track_h),
                     disabled ? p.ink_disabled : p.action);
    // 拨块：方形竖条；悬停 / 拖动时两侧各加宽 1px（不用缩放，保持硬朗）
    const float w = thumb_w + 2.0f * tp;
    ui.fill_rect(Rect(tx - w * 0.5f, cy - thumb_h * 0.5f, w, thumb_h),
                 disabled ? p.ink_disabled : p.ink, 2.0f);
    return changed;
}

/** @brief 方括号标题 `[ 名称 ]`：括号用弱提示色、比名称轻一档（条目 / 名称专用）。 */
inline void bracket_title(Ui& ui, const Rect& box, const std::string& text,
                          float font_size = 40.0f, float alpha01 = 1.0f) {
    const Palette p = palette(ui.theme());
    Style br;
    br.font_size = font_size * 0.9f;
    br.font_weight = 500;
    br.align = Align::Left;
    br.valign = VAlign::Middle;
    Style nm;
    nm.font_size = font_size;
    nm.font_weight = 700;
    nm.align = Align::Left;
    nm.valign = VAlign::Middle;
    const float bw = ui.text_width("[", br.font_size, 500);
    const float nw = ui.text_width(text, nm.font_size, 700);
    const float gap = font_size * 0.16f;
    float x = box.x;
    const Color bc = detail::alpha(p.ink_tertiary, alpha01);
    const Color nc = detail::alpha(p.ink, alpha01);
    ui.draw_text("[", Rect(x, box.y, bw + 6.0f, box.h), bc, br);
    x += bw + gap;
    ui.draw_text(text, Rect(x, box.y, nw + 10.0f, box.h), nc, nm);
    x += nw + gap;
    ui.draw_text("]", Rect(x, box.y, bw + 6.0f, box.h), bc, br);
}

/**
 * @brief 标准分节标题（形态 A）：灰色滑块 + 斜箭头 → 英文副题 → 中文主标题。
 *        入场三步：滑块从左滑入 → 箭头转正 → 文字淡入，各约 0.3s；播放一次。
 * @param box 高度约 72；宽度为整行
 */
inline void section_title(Ui& ui, uint64_t id, const Rect& box,
                          const std::string& latin, const std::string& title,
                          bool animate = true, float font_scale = 1.0f) {
    const Palette p = palette(ui.theme());
    const float t = detail::intro(ui, id, 0.60f, 0.0f, animate);
    const float e_slide = easing::out_cubic(detail::clamp01(t / 0.50f));
    const float e_arrow = easing::out_cubic(detail::clamp01((t - 0.10f) / 0.45f));
    const float e_text  = detail::clamp01((t - 0.22f) / 0.50f);

    const float row_h = 30.0f * font_scale;
    const float slider_w = 96.0f * font_scale;
    const Rect slider(box.x, box.y, slider_w, row_h);

    // 滑块：浅灰 #D9D9D9，亮暗主题都保持浅灰；从左侧滑入
    ui.push_clip(Rect(box.x - 1.0f, box.y - 1.0f, slider_w + 2.0f, row_h + 2.0f));
    const float off = -(1.0f - e_slide) * (slider_w + 4.0f);
    ui.fill_rect(Rect(slider.x + off, slider.y, slider.w, slider.h), Color::hex(0xD9D9D9));
    // 斜箭头 ↘：从 -48° 转正到 0°
    diag_arrow(ui, slider.x + off + slider.w - 16.0f * font_scale, slider.cy(),
               15.0f * font_scale, Color::hex(0x191919), -48.0f * (1.0f - e_arrow), 2.4f);
    ui.pop_clip();

    // 英文副题：字距拉开的技术层
    const float latin_x = box.x + slider_w + 12.0f * font_scale;
    tracked_text(ui, latin, Rect(latin_x, box.y, std::max(box.w - slider_w - 12.0f, 10.0f), row_h),
                 detail::alpha(p.ink, e_text), 21.0f * font_scale, 500, 1.2f, Align::Left);

    // 中文主标题
    Style tst;
    tst.font_size = 27.0f * font_scale;
    tst.font_weight = 700;
    tst.align = Align::Left;
    tst.valign = VAlign::Middle;
    ui.draw_text(title, Rect(box.x, box.y + row_h + 6.0f * font_scale, box.w, 30.0f * font_scale),
                 detail::alpha(p.ink, e_text), tst);
}

/** @brief 带切角的标签（NEW 标、类目标签）。 */
inline void tag(Ui& ui, const Rect& box, const std::string& text, const Color& bg, const Color& fg,
                float cut = 0.0f, float font_size = 11.0f) {
    if (cut > 0.05f) fill_cut_rect(ui, box, bg, cut, Cut::BottomRight);
    else             ui.fill_rect(box, bg, 2.0f);
    Style ts;
    ts.font_size = font_size;
    ts.font_weight = 700;
    ts.align = Align::Center;
    ts.valign = VAlign::Middle;
    ui.draw_text(text, box, fg, ts);
}

/** @brief 物品格的内容描述。 */
struct ItemSlot {
    int rarity = 1;         ///< 稀有度 1..4，决定底部渐变色
    int count = 0;          ///< 右下角数量（0 = 不显示）
    bool selected = false;  ///< 选中：外扩角括号 + 落位动画
    bool is_new = false;    ///< 左上角 NEW 切角标
    std::string glyph;      ///< 中央符号；空则画六边形
};

/**
 * @brief 物品格：底板 + 稀有度渐变带 + 菱形稀有度点 + 中央符号 + 数量 + 角括号选中。
 *        返回本帧是否被点击。
 */
inline bool item_slot(Ui& ui, uint64_t id, const Rect& box, const ItemSlot& item) {
    const Palette p = palette(ui.theme());
    const Press in = press_state(ui, box, true);
    if (in.hovered) ui.set_cursor(Cursor::Hand);
    const float th = ui.tween(detail::anim_id(id, 1), in.hovered ? 1.0f : 0.0f, kFast, easing::out_cubic);
    const float sel = ui.tween(detail::anim_id(id, 2), item.selected ? 1.0f : 0.0f, kBase, easing::out_cubic);

    // 底板
    const Color bg = p.surface_raised.mix(p.surface_muted, th * 0.75f);
    ui.fill_rect(box, bg);
    ui.stroke_rect(box.inset(0.5f), p.line, 0.0f, 1.0f);

    // 底部稀有度渐变带
    const int ri = std::clamp(item.rarity, 1, 4) - 1;
    const Color rc = p.rarity[ri];
    const float band_h = std::min(30.0f, box.h * 0.40f);
    const Rect band(box.x + 1.0f, box.bottom() - band_h - 1.0f, box.w - 2.0f, band_h);
    ui.fill_rect_grad(band, rc.with_alpha(0), rc.with_alpha(200), 0.0f);

    // 稀有度菱形点（左侧竖排，几个点 = 几星）
    const int dots = std::clamp(item.rarity, 1, 4);
    for (int i = 0; i < dots; ++i) {
        const float dy = box.cy() + (float(i) - float(dots - 1) * 0.5f) * 9.0f;
        diamond(ui, box.x + 11.0f, dy, 2.6f, p.ink.with_alpha(225));
    }

    // 中央符号
    if (item.glyph.empty()) {
        hexagon(ui, box.cx() + 3.0f, box.cy() - 2.0f, std::min(box.w, box.h) * 0.21f, p.ink.with_alpha(235));
    } else {
        Style gs;
        gs.font_size = box.h * 0.34f;
        gs.font_weight = 700;
        gs.align = Align::Center;
        gs.valign = VAlign::Middle;
        ui.draw_text(item.glyph, Rect(box.x, box.y, box.w, box.h - 8.0f), p.ink, gs);
    }

    // 数量
    if (item.count > 0) {
        Style cs;
        cs.font_size = 15.0f;
        cs.font_weight = 700;
        cs.align = Align::Right;
        cs.valign = VAlign::Bottom;
        ui.draw_text(std::to_string(item.count), Rect(box.x, box.bottom() - 25.0f, box.w - 8.0f, 18.0f),
                     p.dark ? Color::white() : p.ink, cs);
    }

    // NEW 角标（左上角信号黄，右下切角）
    if (item.is_new) {
        const Rect nb(box.x, box.y, 38.0f, 16.0f);
        fill_cut_rect(ui, nb, p.action, kCutSm, Cut::BottomRight);
        tag(ui, nb, "NEW", p.action, p.on_action, 0.0f, 9.5f);
    }

    // 选中：角括号落位
    if (sel > 0.01f) corner_brackets(ui, box, p.ink, 10.0f, 2.0f, 4.0f, sel);
    return in.clicked;
}

/** @brief 左侧带色条的统计块：大数字 + 标签 + 可选英文微标。 */
inline void stat(Ui& ui, const Rect& box, const std::string& value, const std::string& label,
                 const Color* accent = nullptr, const std::string& latin = "") {
    const Palette p = palette(ui.theme());
    Style vs;
    vs.font_size = std::min(box.h * 0.55f, 40.0f);
    vs.font_weight = 700;
    vs.align = Align::Left;
    vs.valign = VAlign::Top;
    ui.draw_text(value, Rect(box.x, box.y, box.w, box.h * 0.62f), p.ink, vs);
    Style ls;
    ls.font_size = 12.0f;
    ls.font_weight = 500;
    ls.align = Align::Left;
    ls.valign = VAlign::Top;
    ui.draw_text(label, Rect(box.x, box.y + box.h * 0.60f, box.w, 16.0f), p.ink_secondary, ls);
    if (!latin.empty()) {
        tracked_text(ui, latin, Rect(box.x, box.y + box.h * 0.60f + 15.0f, box.w, 14.0f),
                     p.ink_tertiary, 10.0f, 500, 0.9f, Align::Left);
    }
    if (accent) ui.fill_rect(Rect(box.x, box.bottom() - 2.0f, std::min(box.w, 46.0f), 2.0f), *accent);
    (void)p;
}

}  // namespace endfield
}  // namespace aino

// ---------------------------------------------------------------------------
//  自动安装：只要包含本头文件，之后构造的 aino::Window 默认就是终末地主题
// ---------------------------------------------------------------------------
#ifndef AINO_THEME_NO_AUTO_INSTALL
namespace aino {
namespace endfield {
namespace detail {
inline const bool auto_installed = [] {
    set_default_theme_provider(&provider);
    return true;
}();
}  // namespace detail
}  // namespace endfield
}  // namespace aino
#endif
