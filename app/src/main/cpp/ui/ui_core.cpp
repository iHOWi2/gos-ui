// Gos UI core: setup, theme, touch routing, the panel, the dock, the splash screen and their animations.
#include "ui_internal.h"

namespace ui
{
Ctx g;

// [0] is the blue of the logo: with accent 0 the gradient runs from it to kRed
const ImVec4 kAccent[kAccentCount] = {
    ImVec4(0.00f, 0.40f, 0.70f, 1), ImVec4(0.05f, 0.30f, 0.83f, 1), ImVec4(0.93f, 0.18f, 0.33f, 1), ImVec4(0.13f, 0.66f, 0.42f, 1),
    ImVec4(0.96f, 0.55f, 0.12f, 1), ImVec4(0.49f, 0.36f, 0.93f, 1), ImVec4(0.04f, 0.63f, 0.76f, 1), ImVec4(0.91f, 0.30f, 0.62f, 1),
};
static const ImVec4 kRed(0.93f, 0.18f, 0.33f, 1);
// light, dark
static const ImVec4 kBg[2] = { ImVec4(0.953f, 0.961f, 0.973f, 1), ImVec4(0.035f, 0.051f, 0.078f, 1) };
static const ImVec4 kCard[2] = { ImVec4(1.000f, 1.000f, 1.000f, 1), ImVec4(0.082f, 0.110f, 0.153f, 1) };
static const ImVec4 kFg[2] = { ImVec4(0.043f, 0.122f, 0.200f, 1), ImVec4(0.925f, 0.945f, 0.975f, 1) };
static const float kFontUnits[F_Count] = { 10.5f, 13.5f, 18.0f, 14.0f, 30.0f };

// ---------------------------------------------------------------------------------------------------------------------
// maths, colour, per-widget state

void Spring::step(float to, float dt, float k, float z)
{
    const float c = 2.0f * sqrtf(k) * z;
    const int n = (int)(dt * 120.0f) + 1;       // small fixed steps keep it stable at a low frame rate
    const float h = dt / n;
    for (int i = 0; i < n; i++)
    {
        v += (k * (to - x) - c * v) * h;
        x += v * h;
    }
    if (fabsf(to - x) < 0.02f && fabsf(v) < 0.5f)
        snap(to);
}

float Ease(float t)
{
    t = 1.0f - Clamp01(t);
    return 1.0f - t * t * t;
}

float Approach(float v, float to, float speed)
{
    v += (to - v) * (1.0f - expf(-speed * g.dt));
    return fabsf(to - v) < 0.002f ? to : v;
}

ImVec4 Lerp4(const ImVec4& a, const ImVec4& b, float t)
{
    return ImVec4(a.x + (b.x - a.x) * t, a.y + (b.y - a.y) * t, a.z + (b.z - a.z) * t, a.w + (b.w - a.w) * t);
}

ImU32 ToU32(const ImVec4& c, float alpha)
{
    return ImGui::ColorConvertFloat4ToU32(ImVec4(c.x, c.y, c.z, c.w * Clamp01(alpha)));
}

ImU32 LerpCol(ImU32 a, ImU32 b, float t)
{
    t = Clamp01(t);
    ImU32 out = 0;
    for (int s = 0; s < 32; s += 8)
    {
        const float ca = (float)((a >> s) & 255), cb = (float)((b >> s) & 255);
        out |= (ImU32)(ca + (cb - ca) * t + 0.5f) << s;
    }
    return out;
}

ImU32 Fade(ImU32 c, float alpha)
{
    const ImU32 a = (ImU32)((float)(c >> 24) * Clamp01(alpha) + 0.5f);
    return (c & 0x00FFFFFFu) | (a << 24);
}

ImU32 Ink(float a) { return ToU32(g.fg, a * g.alpha); }
ImU32 Paper(float a) { return ToU32(g.bg, a * g.alpha); }
ImU32 CardCol(float a) { return ToU32(g.card, a * g.alpha); }
ImU32 Acc(float a) { return ToU32(g.accent, a * g.alpha); }
ImU32 Acc2(float a) { return ToU32(g.accent2, a * g.alpha); }
ImU32 OnAcc(float a) { return ToU32(g.onAccent, a * g.alpha); }

float& Vars::at(ImGuiID id, float init)
{
    if (id == 0)
        id = 1;
    unsigned i = (id * 2654435761u) >> 20;      // 12 bits = N slots
    for (int n = 0; n < N; n++, i = (i + 1) & (N - 1))
    {
        if (key[i] == id)
            return val[i];
        if (key[i] == 0)
        {
            key[i] = id;
            val[i] = init;
            return val[i];
        }
    }
    return val[i];                              // table full: share a slot rather than fail
}

ImGuiID Hash(const char* s, ImGuiID seed)
{
    ImGuiID h = seed ^ 2166136261u;             // FNV-1a
    for (; *s; s++)
        h = (h ^ (unsigned char)*s) * 16777619u;
    return h;
}

const char* LabelEnd(const char* label)
{
    const char* p = strstr(label, "##");
    return p ? p : label + strlen(label);
}

float& Var(ImGuiID id, float init) { return g.vars.at(id, init); }

float Anim(ImGuiID id, float target, float speed)
{
    float& v = Var(id, target);
    v = Approach(v, target, speed);
    return v;
}

float Bounce(ImGuiID id, float target)
{
    float& x = Var(id, target);
    float& v = Var(id ^ 0x5bd1e995u, 0.0f);
    Spring s;
    s.x = x;
    s.v = v;
    s.step(target, g.dt, 420.0f, 0.62f);
    if (fabsf(target - s.x) < 0.002f && fabsf(s.v) < 0.02f)
        s.snap(target);
    x = s.x;
    v = s.v;
    return x;
}

// ---------------------------------------------------------------------------------------------------------------------
// drawing

void Fill(const Rect& r, ImU32 col, float rounding, ImDrawFlags flags)
{
    if ((col >> 24) != 0 && r.w() > 0 && r.h() > 0)
        g.dl->AddRectFilled(r.a, r.b, col, Min(rounding, Min(r.w(), r.h()) * 0.5f), flags);
}

void Stroke(const Rect& r, ImU32 col, float rounding, float thickness)
{
    if ((col >> 24) != 0 && r.w() > 0 && r.h() > 0)
        g.dl->AddRect(r.a, r.b, col, Min(rounding, Min(r.w(), r.h()) * 0.5f), 0, thickness);
}

ImVec2 TextSize(int font, const char* s, const char* end)
{
    return g.font[font]->CalcTextSizeA(g.fontPx[font], FLT_MAX, 0.0f, s, end);
}

void Print(int font, ImVec2 pos, ImU32 col, const char* s, const char* end)
{
    if ((col >> 24) != 0)
        g.dl->AddText(g.font[font], g.fontPx[font], ImVec2(floorf(pos.x + 0.5f), floorf(pos.y + 0.5f)), col, s, end);
}

void DrawIcon(Icon icon, ImVec2 c, float s, ImU32 col, float th)
{
    ImDrawList* dl = g.dl;
    if ((col >> 24) == 0)
        return;
    switch (icon)
    {
    case Icon_Plus:
        dl->AddLine(ImVec2(c.x, c.y - s), ImVec2(c.x, c.y + s), col, th);
        dl->AddLine(ImVec2(c.x - s, c.y), ImVec2(c.x + s, c.y), col, th);
        break;
    case Icon_Minus:
        dl->AddLine(ImVec2(c.x - s, c.y), ImVec2(c.x + s, c.y), col, th);
        break;
    case Icon_Close:
        dl->AddLine(ImVec2(c.x - s * 0.8f, c.y - s * 0.8f), ImVec2(c.x + s * 0.8f, c.y + s * 0.8f), col, th);
        dl->AddLine(ImVec2(c.x - s * 0.8f, c.y + s * 0.8f), ImVec2(c.x + s * 0.8f, c.y - s * 0.8f), col, th);
        break;
    case Icon_Check:
    {
        const ImVec2 p[3] = { ImVec2(c.x - s, c.y + s * 0.05f), ImVec2(c.x - s * 0.3f, c.y + s * 0.7f), ImVec2(c.x + s, c.y - s * 0.65f) };
        dl->AddPolyline(p, 3, col, 0, th);
        break;
    }
    case Icon_Reset:
    {
        const float r = s * 0.9f, a1 = 1.4f * kPi, h = s * 0.55f;
        dl->PathArcTo(c, r, -0.15f * kPi, a1);
        dl->PathStroke(col, 0, th);
        const ImVec2 n(cosf(a1), sinf(a1)), t(-n.y, n.x), e(c.x + n.x * r, c.y + n.y * r);
        dl->AddLine(e, ImVec2(e.x - t.x * h + n.x * h * 0.8f, e.y - t.y * h + n.y * h * 0.8f), col, th);
        dl->AddLine(e, ImVec2(e.x - t.x * h - n.x * h * 0.8f, e.y - t.y * h - n.y * h * 0.8f), col, th);
        break;
    }
    case Icon_Shift:
    {
        const ImVec2 p[3] = { ImVec2(c.x - s * 0.8f, c.y), ImVec2(c.x, c.y - s * 0.8f), ImVec2(c.x + s * 0.8f, c.y) };
        dl->AddPolyline(p, 3, col, 0, th);
        dl->AddLine(ImVec2(c.x, c.y - s * 0.8f), ImVec2(c.x, c.y + s * 0.85f), col, th);
        break;
    }
    case Icon_Erase:
    {
        const ImVec2 p[3] = { ImVec2(c.x - s * 0.3f, c.y - s * 0.65f), ImVec2(c.x - s, c.y), ImVec2(c.x - s * 0.3f, c.y + s * 0.65f) };
        dl->AddPolyline(p, 3, col, 0, th);
        dl->AddLine(ImVec2(c.x - s, c.y), ImVec2(c.x + s, c.y), col, th);
        break;
    }
    }
}

void PushClip(Rect r)
{
    IM_ASSERT(g.clipN < IM_ARRAYSIZE(g.clips));
    if (g.clipN > 0)
        r = r.clip(g.clips[g.clipN - 1]);
    g.clips[g.clipN++] = r;
    g.clip = r;
    g.dl->PushClipRect(r.a, r.b, false);
}

void PopClip()
{
    g.dl->PopClipRect();
    g.clipN--;
    g.clip = g.clipN > 0 ? g.clips[g.clipN - 1] : Rect(-1e6f, -1e6f, 1e6f, 1e6f);
}

// ---------------------------------------------------------------------------------------------------------------------
// touch

// A tap is a touch that started and ended on the same rectangle without turning into a drag.
static bool InTouch(const Rect& r, int owner)
{
    return g.interactive && g.owner == owner && !g.moved && r.has(g.press) && (owner != Own_Content || g.clip.has(g.press));
}

bool Tapped(const Rect& r, int owner) { return g.released && InTouch(r, owner) && r.has(g.mouse); }
bool Held(const Rect& r, int owner) { return g.down && InTouch(r, owner); }

// ---------------------------------------------------------------------------------------------------------------------
// setup

static float Unit(ImVec2 screen)
{
    float base = screen.y > 0 ? screen.y : 1080.0f;
    if (screen.x > 0)
        base = Min(base, screen.x * 0.6f);    // only matters on a narrow window
    return base / 400.0f * Clamp(g.style.scale, 0.6f, 1.6f);
}

void Init(const Fonts& fonts)
{
    g.fonts = fonts;
    g.fontsDirty = true;
    for (int i = 0; i < F_Count; i++)
        g.font[i] = nullptr;
}

bool FontsDirty() { return g.fontsDirty; }

void AddFonts()
{
    // the splash wordmark is large, so its font carries only the letters it is made of
    static const ImWchar kLogoRanges[] = { 0x0020, 0x0020, 0x0433, 0x0433, 0x0438, 0x0438, 0x043B, 0x043B, 0x043E, 0x043E, 0x0441, 0x0441, 0x0443, 0x0443, 0 };
    ImGuiIO& io = ImGui::GetIO();
    g.fontU = Unit(io.DisplaySize);
    for (int i = 0; i < F_Count; i++)
    {
        const bool title = i >= F_Title && g.fonts.title.data[0] && g.fonts.title.size[0] > 0;
        const FontFiles& f = title ? g.fonts.title : g.fonts.body;
        const ImWchar* ranges = i == F_Logo ? kLogoRanges : g.fonts.ranges;
        ImFontConfig cfg;
        cfg.FontDataOwnedByAtlas = false;
        cfg.SizePixels = Max(8.0f, floorf(kFontUnits[i] * g.fontU + 0.5f));
        g.font[i] = nullptr;
        for (int k = 0; k < 3; k++)
            if (f.data[k] && f.size[k] > 0)
            {
                cfg.MergeMode = g.font[i] != nullptr;       // later files fill in the glyphs the first one lacks
                ImFont* font = io.Fonts->AddFontFromMemoryTTF((void*)f.data[k], f.size[k], cfg.SizePixels, &cfg, ranges);
                if (!g.font[i])
                    g.font[i] = font;
            }
        if (!g.font[i])
            g.font[i] = io.Fonts->AddFontDefault(&cfg);
    }
    g.fontsDirty = false;
}

Style& GetStyle() { return g.style; }

static void UpdateTheme()
{
    const Style& s = g.style;
    const int th = s.theme == 1 ? 1 : 0;
    ImVec4 acc = s.accent >= 0 ? kAccent[Min(s.accent, kAccentCount - 1)] : s.custom;
    acc.w = 1.0f;
    const ImVec4 acc2 = s.accent == 0 ? kRed : acc;
    const float lum = 0.299f * acc.x + 0.587f * acc.y + 0.114f * acc.z;
    const ImVec4 on = lum > 0.62f ? ImVec4(0.05f, 0.05f, 0.06f, 1) : ImVec4(1, 1, 1, 1);
    const float k = g.themeSet ? 1.0f - expf(-10.0f * g.dt) : 1.0f;      // colours cross-fade when the theme changes
    g.bg = Lerp4(g.bg, kBg[th], k);
    g.card = Lerp4(g.card, kCard[th], k);
    g.fg = Lerp4(g.fg, kFg[th], k);
    g.accent = Lerp4(g.accent, acc, k);
    g.accent2 = Lerp4(g.accent2, acc2, k);
    g.onAccent = Lerp4(g.onAccent, on, k);
    g.themeSet = true;
}

// ---------------------------------------------------------------------------------------------------------------------
// gradients, logo, dock icons

// Recolours the vertices added since `from` with a linear gradient between lo and hi (x, or y when vertical).
// Shapes are drawn white first; the alpha of each vertex is kept, so anti-aliased edges survive.
void Shade(int from, ImU32 c0, ImU32 c1, float lo, float hi, bool vertical)
{
    ImDrawList* dl = g.dl;
    const float span = hi - lo;
    for (int i = from; i < dl->VtxBuffer.Size; i++)
    {
        ImDrawVert& v = dl->VtxBuffer[i];
        const float t = span != 0 ? ((vertical ? v.pos.y : v.pos.x) - lo) / span : 0.0f;
        v.col = Fade(LerpCol(c0, c1, t), (float)(v.col >> 24) / 255.0f);
    }
}

void Gradient(const Rect& r, ImU32 c0, ImU32 c1, bool vertical, float rounding, ImDrawFlags flags)
{
    if (r.w() <= 0 || r.h() <= 0)
        return;
    const int from = g.dl->VtxBuffer.Size;
    g.dl->AddRectFilled(r.a, r.b, IM_COL32_WHITE, Min(rounding, Min(r.w(), r.h()) * 0.5f), flags);
    Shade(from, c0, c1, vertical ? r.a.y : r.a.x, vertical ? r.b.y : r.b.x, vertical);
}

// Filled shape in the accent: flat, or the blue-to-red gradient. lo..hi is the x range the gradient spans,
// so a part of a bar gets the matching part of the gradient.
void AccFill(const Rect& r, float rounding, float a, float lo, float hi)
{
    if (a <= 0.004f || r.w() <= 0 || r.h() <= 0)
        return;
    if (lo == hi)
    {
        lo = r.a.x;
        hi = r.b.x;
    }
    const int from = g.dl->VtxBuffer.Size;
    g.dl->AddRectFilled(r.a, r.b, IM_COL32_WHITE, Min(rounding, Min(r.w(), r.h()) * 0.5f));
    Shade(from, Acc(a), Acc2(a), lo, hi, false);
}

// The hexagon of the logo, open on the left where the wordmark sits. t 0..1 draws it on from its upper end.
static void Logo(ImVec2 c, float r, float t, float alpha, float words)
{
    if (alpha <= 0.004f || r < 1)
        return;
    const ImU32 blue = ToU32(kAccent[0], 1.0f), red = ToU32(kRed, 1.0f);
    const ImVec2 v[6] = { ImVec2(-0.866f, -0.5f), ImVec2(0, -1), ImVec2(0.866f, -0.5f), ImVec2(0.866f, 0.5f), ImVec2(0, 1), ImVec2(-0.866f, 0.5f) };
    ImVec2 p[34];
    float len[34];
    int n = 0;
    p[n++] = ImVec2(c.x + v[0].x * r, c.y + v[0].y * r);
    for (int i = 1; i <= 4; i++)                    // round corners: a quadratic curve through each one
        for (int k = 0; k < 8; k++)
        {
            const float s = k / 7.0f, w0 = (1 - s) * (1 - s) * 0.36f, w2 = s * s * 0.36f;
            const float x = v[i].x + (v[i - 1].x - v[i].x) * w0 + (v[i + 1].x - v[i].x) * w2;
            const float y = v[i].y + (v[i - 1].y - v[i].y) * w0 + (v[i + 1].y - v[i].y) * w2;
            p[n++] = ImVec2(c.x + x * r, c.y + y * r);
        }
    p[n++] = ImVec2(c.x + v[5].x * r, c.y + v[5].y * r);
    len[0] = 0;
    for (int i = 1; i < n; i++)
        len[i] = len[i - 1] + sqrtf((p[i].x - p[i - 1].x) * (p[i].x - p[i - 1].x) + (p[i].y - p[i - 1].y) * (p[i].y - p[i - 1].y));
    const float upTo = len[n - 1] * Clamp01(t);
    int m = 1;
    while (m < n && len[m] <= upTo)
        m++;
    if (m < n && len[m] > len[m - 1])               // the last, partial segment
    {
        const float f = (upTo - len[m - 1]) / (len[m] - len[m - 1]);
        p[m] = ImVec2(p[m - 1].x + (p[m].x - p[m - 1].x) * f, p[m - 1].y + (p[m].y - p[m - 1].y) * f);
        m++;
    }
    if (m >= 2)
    {
        const int from = g.dl->VtxBuffer.Size;
        g.dl->AddPolyline(p, m, IM_COL32(255, 255, 255, (int)(255 * Clamp01(alpha))), 0, Max(1.5f, 0.125f * r));
        Shade(from, blue, red, c.y - 0.55f * r, c.y + 0.55f * r, true);
    }
    const float w = words > 0.004f ? TextSize(F_Logo, "услуги").x : 0.0f;
    if (w > 0)
    {
        const float px = g.fontPx[F_Logo] * 1.56f * r / w, x = floorf(c.x - 0.93f * r);
        g.dl->AddText(g.font[F_Logo], px, ImVec2(x, floorf(c.y - 0.20f * r - px * 0.86f)), Fade(blue, alpha * words), "гос");
        g.dl->AddText(g.font[F_Logo], px, ImVec2(x, floorf(c.y + 0.16f * r - px * 0.86f)), Fade(red, alpha * words), "услуги");
    }
}

// Line icons of the dock. s is half the icon size.
static void DrawGlyph(Glyph glyph, ImVec2 c, float s, ImU32 col, float th)
{
    ImDrawList* dl = g.dl;
    if ((col >> 24) == 0)
        return;
    #define UI_P(dx, dy) ImVec2(c.x + (dx) * s, c.y + (dy) * s)
    switch (glyph)
    {
    case Glyph_Home:
    {
        const ImVec2 roof[3] = { UI_P(-1, -0.05f), UI_P(0, -0.95f), UI_P(1, -0.05f) };
        const ImVec2 walls[4] = { UI_P(-0.68f, -0.3f), UI_P(-0.68f, 0.9f), UI_P(0.68f, 0.9f), UI_P(0.68f, -0.3f) };
        dl->AddPolyline(roof, 3, col, 0, th);
        dl->AddPolyline(walls, 4, col, 0, th);
        break;
    }
    case Glyph_Aim:
        dl->AddCircle(c, s * 0.68f, col, 0, th);
        for (int k = 0; k < 4; k++)
        {
            const float dx = k == 0 ? 1.0f : k == 1 ? -1.0f : 0.0f, dy = k == 2 ? 1.0f : k == 3 ? -1.0f : 0.0f;
            dl->AddLine(UI_P(dx * 0.4f, dy * 0.4f), UI_P(dx * 1.05f, dy * 1.05f), col, th);
        }
        break;
    case Glyph_Eye:
        dl->PathLineTo(UI_P(-1.05f, 0));
        dl->PathBezierQuadraticCurveTo(UI_P(0, -1.25f), UI_P(1.05f, 0), 12);
        dl->PathBezierQuadraticCurveTo(UI_P(0, 1.25f), UI_P(-1.05f, 0), 12);
        dl->PathStroke(col, ImDrawFlags_Closed, th);
        dl->AddCircleFilled(c, s * 0.3f, col);
        break;
    case Glyph_Ruble:
        dl->PathLineTo(UI_P(-0.35f, 1));
        dl->PathLineTo(UI_P(-0.35f, -0.95f));
        dl->PathLineTo(UI_P(0.2f, -0.95f));
        dl->PathArcTo(UI_P(0.2f, -0.4f), s * 0.55f, -0.5f * kPi, 0.5f * kPi, 10);
        dl->PathLineTo(UI_P(-0.8f, 0.15f));
        dl->PathStroke(col, 0, th);
        dl->AddLine(UI_P(-0.8f, 0.6f), UI_P(0.35f, 0.6f), col, th);
        break;
    case Glyph_Doc:
        dl->AddRect(UI_P(-0.72f, -1), UI_P(0.72f, 1), col, s * 0.22f, 0, th);
        for (int k = -1; k <= 1; k++)
            dl->AddLine(UI_P(-0.34f, k * 0.42f), UI_P(k == 1 ? 0.05f : 0.34f, k * 0.42f), col, th);
        break;
    case Glyph_Palette:
        dl->AddCircle(c, s * 0.95f, col, 0, th);
        dl->AddCircleFilled(UI_P(-0.4f, -0.25f), s * 0.17f, col);
        dl->AddCircleFilled(UI_P(0.1f, -0.5f), s * 0.17f, col);
        dl->AddCircleFilled(UI_P(0.45f, -0.05f), s * 0.17f, col);
        dl->AddCircle(UI_P(0.1f, 0.42f), s * 0.2f, col, 0, th);
        break;
    case Glyph_User:
        dl->AddCircle(UI_P(0, -0.48f), s * 0.42f, col, 0, th);
        dl->PathArcTo(UI_P(0, 1.05f), s * 0.85f, 1.08f * kPi, 1.92f * kPi, 14);
        dl->PathStroke(col, 0, th);
        break;
    case Glyph_Gear:
        dl->AddCircle(c, s * 0.5f, col, 0, th);
        for (int k = 0; k < 8; k++)
        {
            const float a = k * kPi / 4, x = cosf(a), y = sinf(a);
            dl->AddLine(UI_P(x * 0.7f, y * 0.7f), UI_P(x * 1.02f, y * 1.02f), col, th * 1.2f);
        }
        break;
    case Glyph_Info:
        dl->AddCircle(c, s * 0.95f, col, 0, th);
        dl->AddLine(UI_P(0, -0.1f), UI_P(0, 0.5f), col, th);
        dl->AddCircleFilled(UI_P(0, -0.45f), th * 0.7f, col);
        break;
    }
    #undef UI_P
}

// ---------------------------------------------------------------------------------------------------------------------
// geometry

static Rect Panel() { return Rect(g.px.x, g.py.x, g.px.x + g.size.x, g.py.x + g.size.y); }

// The collapsed menu is a small button that sits exactly where the collapse button is, so one spot toggles both ways.
static Rect ChipRect()
{
    const Rect P = Panel();
    const ImVec2 c(P.b.x - 31 * g.u, P.a.y + 23 * g.u);
    const float h = kChip * g.u * 0.5f;
    return Rect(c.x - h, c.y - h, c.x + h, c.y + h);
}

// The dock at rest: a pill centred under the panel.
static Rect DockRect()
{
    const Rect P = Panel();
    const float u = g.u, w = (g.count * (kTile + kTileGap) - kTileGap + 14) * u;
    return Rect(P.mid().x - w * 0.5f, P.b.y + kDockGap * u, P.mid().x + w * 0.5f, P.b.y + (kDockGap + kDock) * u);
}

// Centre and size of every dock tile right now. Tiles near dockX are larger, as in the macOS dock,
// and the row is shifted so that the spot under the finger stays under the finger while it grows.
static void DockLayout(float* cx, float* size)
{
    const Rect D = DockRect();
    const float u = g.u, tile = kTile * u, gap = kTileGap * u, step = tile + gap, reach = 2.3f * step;
    const float rest = g.count * step - gap, left = D.mid().x - rest * 0.5f;
    float total = -gap;
    for (int i = 0; i < g.count; i++)
    {
        const float d = fabsf(left + tile * 0.5f + step * i - g.dockX);
        const float close = d < reach ? 0.5f + 0.5f * cosf(kPi * d / reach) : 0.0f;
        size[i] = tile * (1.0f + (kMag - 1.0f) * g.dockT * close);
        total += size[i] + gap;
    }
    const float p = Clamp01((g.dockX - left) / rest);
    float x = left + p * rest - p * total;
    for (int i = 0; i < g.count; i++)
    {
        cx[i] = x + size[i] * 0.5f;
        x += size[i] + gap;
    }
}

// The tile at x, -1 if x is outside the row.
static int DockAt(float x)
{
    float cx[kMaxPages], size[kMaxPages];
    DockLayout(cx, size);
    const float half = kTileGap * g.u * 0.5f;
    for (int i = 0; i < g.count; i++)
        if (x >= cx[i] - size[i] * 0.5f - half && x < cx[i] + size[i] * 0.5f + half)
            return i;
    return -1;
}

static void ClampSize()
{
    const float u = g.u, m = 6 * u, below = (kDockGap + kDock) * u;
    const float maxW = Max(120 * u, g.screen.x * 0.72f), maxH = Max(120 * u, g.screen.y - 2 * m - below);
    g.size.x = Clamp(g.size.x, Min(Max(250.0f, g.count * (kTile + kTileGap) + 20) * u, maxW), maxW);
    g.size.y = Clamp(g.size.y, Min(200 * u, maxH), maxH);
}

// ---------------------------------------------------------------------------------------------------------------------
// state changes

void SetPage(int index)
{
    if (!g.started)
    {
        g.page = Max(index, 0);
        return;
    }
    index = Clamp(index, 0, g.count - 1);
    if (index == g.page)
        return;
    g.prev = g.page;
    g.switchDir = index > g.page ? 1.0f : -1.0f;
    g.switchT = 0;
    g.page = index;
    g.pages[index].appear = -0.09f;         // the new rows wait until the old ones are gone
    g.kbId = g.openId = 0;
}

void SetOpen(bool open)
{
    if (!g.started)
    {
        g.startOpen = open;
        return;
    }
    if (g.open == open)
        return;
    g.open = open;
    g.kbId = 0;
    if (open)
    {
        g.switchDir = 1;
        g.pages[g.page].appear = -0.12f;    // rows come in once the panel has grown
    }
}

void Splash()
{
    g.splashT = 0;
    g.kbId = g.openId = 0;
}

int GetPage() { return g.page; }
bool IsOpen() { return g.started ? g.open : g.startOpen; }
void ResetLayout() { g.placed = false; }
bool WantsInput() { return g.owner > Own_Outside; }

void Toast(const char* text)
{
    snprintf(g.toast, sizeof(g.toast), "%s", text);
    g.toastT = 2.2f;
}

// ---------------------------------------------------------------------------------------------------------------------
// frame

static void BeginFrame(int count)
{
    ImGuiIO& io = ImGui::GetIO();
    g.dl = ImGui::GetForegroundDrawList();
    g.dt = Clamp(io.DeltaTime, 0.0005f, 0.05f);
    g.time = fmodf(g.time + g.dt, 3600.0f);
    g.screen = io.DisplaySize;
    g.alpha = 1.0f;
    g.clipN = 0;
    g.interactive = false;

    // The size slider is applied once the finger is up: a new size means new fonts.
    if (g.style.scale != g.scaleSeen)
        g.scaleUi = g.style.scale * 100.0f;
    else if (g.owner != Own_Widget && !g.down && fabsf(g.scaleUi * 0.01f - g.style.scale) > 0.004f)
        g.style.scale = g.scaleUi * 0.01f;
    g.scaleSeen = g.style.scale;

    g.u = Unit(g.screen);
    if (fabsf(g.u - g.fontU) > 0.004f)
        g.fontsDirty = true;
    for (int i = 0; i < F_Count; i++)
        g.fontPx[i] = Max(8.0f, floorf(kFontUnits[i] * g.u + 0.5f));
    UpdateTheme();

    if (g.count != count)
    {
        g.count = count;
        g.page = Clamp(g.page, 0, count - 1);
        g.prev = -1;
        for (int i = 0; i < kMaxPages; i++)
            g.pages[i] = PageState();
    }
    const float below = (kDockGap + kDock) * g.u;
    if (!g.placed)
    {
        g.size = ImVec2(g.screen.x * 0.40f, g.screen.y * 0.80f - below);
        ClampSize();
        g.pos = ImVec2(g.screen.x - g.size.x - 20 * g.u, (g.screen.y - g.size.y - below) * 0.5f);
        g.px.snap(g.pos.x);
        g.py.snap(g.pos.y);
        g.placed = true;
    }
    ClampSize();
    if (!g.started)
    {
        g.started = true;
        SetOpen(g.startOpen);
    }

    // One pointer, tracked by hand: the position jumps between touches, so ImGui's own delta is no use here.
    const ImVec2 m = io.MousePos;
    const bool valid = m.x > -1e5f && m.y > -1e5f;
    g.hover = valid && io.MouseSource == ImGuiMouseSource_Mouse;
    if (valid)
        g.pointer = m;
    g.pressed = valid && io.MouseClicked[0];
    g.released = io.MouseReleased[0] && g.owner != Own_None;
    g.down = valid && io.MouseDown[0] && (g.pressed || g.owner != Own_None);
    if (g.pressed)
    {
        g.press = g.mouse = m;
        g.delta = g.vel = ImVec2(0, 0);
        g.held = 0;
        g.moved = false;
        g.hDrag = 0;
    }
    else if (g.down)
    {
        g.delta = ImVec2(m.x - g.mouse.x, m.y - g.mouse.y);
        g.mouse = m;
        g.held += g.dt;
        g.vel.x += (g.delta.x / g.dt - g.vel.x) * 0.4f;
        g.vel.y += (g.delta.y / g.dt - g.vel.y) * 0.4f;
        const float dx = m.x - g.press.x, dy = m.y - g.press.y, slop = 7 * g.u;
        if (dx * dx + dy * dy > slop * slop)
            g.moved = true;
    }
    else
    {
        g.delta = ImVec2(0, 0);
        if (g.released && valid)
            g.mouse = m;
    }
}

// The dock with some room around it: touches that start here belong to the dock.
static bool OnDock(ImVec2 p)
{
    const Rect D = DockRect();
    const float u = g.u;
    return g.open && g.splashT >= kSplash && p.x >= D.a.x - 10 * u && p.x < D.b.x + 10 * u && p.y >= D.a.y - 4 * u && p.y < D.b.y + 8 * u;
}

// Decides what a touch is: where it lands picks the owner, the first real movement may turn it into a drag.
static void Touch()
{
    if (g.todo == Todo_Close) SetOpen(false);
    g.todo = Todo_None;

    const float u = g.u;
    if (g.pressed)
    {
        const Rect P = Panel();
        g.owner = Own_Outside;
        if (!g.open)
        {
            if (ChipRect().pad(-6 * u, -6 * u).has(g.press))
                g.owner = Own_Chip;
        }
        else if (OnDock(g.press))
            g.owner = Own_Dock;
        else if (P.has(g.press))
        {
            if (g.kbId && g.press.y >= P.b.y - kKeys * u * g.kbT)
                g.owner = Own_Keyboard;
            else if (g.press.x > P.b.x - 28 * u && g.press.y > P.b.y - 28 * u)
            {
                g.owner = Own_Resize;
                g.grab = g.size;
            }
            else if (g.press.y < P.a.y + kHead * u || g.splashT < kSplash)
                g.owner = Own_Header;
            else
            {
                g.owner = Own_Content;
                g.pages[g.page].scrollV = 0;
            }
        }
    }
    else if (g.down)
    {
        const ImVec2 d(g.mouse.x - g.press.x, g.mouse.y - g.press.y);
        if (g.moved)
        {
            if (g.owner == Own_Content)
            {
                if (fabsf(d.x) > fabsf(d.y) && g.hDrag)     // a sideways drag that began on a slider
                {
                    g.owner = Own_Widget;
                    g.ownerId = g.hDrag;
                }
                else
                    g.owner = Own_Scroll;
            }
            else if (g.owner == Own_Header || g.owner == Own_Chip)
                g.owner = Own_Move;
        }

        PageState& c = g.pages[g.page];
        if (g.owner == Own_Move)
        {
            g.pos.x += g.delta.x;
            g.pos.y += g.delta.y;
        }
        else if (g.owner == Own_Resize)
        {
            g.size = ImVec2(g.grab.x + d.x, g.grab.y + d.y);
            ClampSize();
        }
        else if (g.owner == Own_Scroll)
        {
            const float maxS = Max(0.0f, c.contentH - c.viewH);
            const bool past = c.scroll < 0 || c.scroll > maxS;
            c.scroll -= g.delta.y * (past ? 0.4f : 1.0f);       // rubber band past the ends
            c.scrollV = -g.vel.y;
        }
    }

    if (g.released)
    {
        if (g.owner == Own_Move)
        {
            g.pos.x += g.vel.x * 0.12f;         // a short glide
            g.pos.y += g.vel.y * 0.12f;
        }
        else if (g.owner == Own_Chip)
            SetOpen(true);
        else if (g.owner == Own_Dock && g.mouse.y > DockRect().a.y - 44 * u)
        {
            const int i = DockAt(g.mouse.x);    // the page under the finger when it lets go
            if (i >= 0)
                SetPage(i);
        }
        // A tap anywhere but on a text field or the keyboard closes the keyboard (the field clears this flag).
        if (!g.moved && g.owner != Own_Keyboard)
            g.kbDismiss = true;
    }
}

// Advances everything that moves on its own: panel position, open / close, splash, dock, page change, scrolling.
static void Layout()
{
    const float u = g.u, m = 6 * u, below = (kDockGap + kDock) * u;

    // Panel: glued to the finger while dragged, otherwise settling inside the screen together with its dock.
    const bool dragging = g.owner == Own_Move && g.down;
    if (!dragging)
    {
        if (g.open)
        {
            g.pos.x = Clamp(g.pos.x, m, Max(m, g.screen.x - g.size.x - m));
            g.pos.y = Clamp(g.pos.y, m, Max(m, g.screen.y - g.size.y - below - m));
        }
        else    // collapsed: only the button has to stay on screen
        {
            g.pos.x = Clamp(g.pos.x, m + 52 * u - g.size.x, g.screen.x - g.size.x + 10 * u - m);
            g.pos.y = Clamp(g.pos.y, m - 2 * u, Max(m - 2 * u, g.screen.y - 44 * u - m));
        }
        g.px.step(g.pos.x, g.dt, 170.0f, 1.0f);
        g.py.step(g.pos.y, g.dt, 170.0f, 1.0f);
    }
    else
    {
        g.px.snap(g.pos.x);
        g.py.snap(g.pos.y);
    }

    // grow runs 0..1000: 0 is the small button, 1000 the full panel. Opening overshoots a little, closing does not.
    g.grow.step(g.open ? 1000.0f : 0.0f, g.dt, g.open ? 240.0f : 300.0f, g.open ? 0.80f : 1.0f);
    g.kbT = Approach(g.kbT, g.kbId ? 1.0f : 0.0f, 13);
    g.switchT = Min(1.0f, g.switchT + g.dt / 0.30f);
    if (g.switchT >= 1)
        g.prev = -1;

    // The splash screen plays while the panel is open. As the logo leaves, the rows of the page come in.
    if (g.splashT < kSplash && g.grow.x > 900)
    {
        const float before = g.splashT;
        g.splashT += g.dt;
        if (before < kSplash - 0.3f && g.splashT >= kSplash - 0.3f)
            g.pages[g.page].appear = -0.1f;
    }

    // Dock: zooms in under a finger that is on it (or a mouse over it) and eases back out afterwards.
    const bool finger = g.owner == Own_Dock && g.down, mouse = g.hover && g.owner == Own_None && OnDock(g.pointer);
    if (finger || mouse)
        g.dockX = g.pointer.x;
    g.dockT = Approach(g.dockT, finger || mouse ? 1.0f : 0.0f, finger || mouse ? 16.0f : 7.0f);

    // Scrolling of the open page: inertia, then a pull back inside the limits.
    PageState& c = g.pages[g.page];
    c.appear += g.dt;
    if (g.owner != Own_Scroll)
    {
        c.scroll += c.scrollV * g.dt;
        c.scrollV *= expf(-3.5f * g.dt);
        if (fabsf(c.scrollV) < 4)
            c.scrollV = 0;
        const float lim = Clamp(c.scroll, 0.0f, Max(0.0f, c.contentH - c.viewH));
        if (c.scroll != lim)
        {
            c.scroll += (lim - c.scroll) * (1.0f - expf(-14.0f * g.dt));
            c.scrollV *= expf(-25.0f * g.dt);
            if (fabsf(c.scroll - lim) < 0.5f)
                c.scroll = lim;
        }
    }
}

// ---------------------------------------------------------------------------------------------------------------------
// drawing the menu

static bool HeadButton(ImGuiID id, ImVec2 c, Icon icon)
{
    const float u = g.u;
    const Rect hit(c.x - 18 * u, c.y - 21 * u, c.x + 18 * u, c.y + 21 * u);
    const float hold = Anim(id, Held(hit, Own_Header) ? 1.0f : 0.0f, 18);
    g.dl->AddCircleFilled(c, 15 * u, Ink(0.10f * hold));
    DrawIcon(icon, c, 7 * u, Ink(0.78f), 1.7f * u);
    return Tapped(hit, Own_Header);
}

// Small logo, title of the open page and the collapse button. On a page change the old title leaves as the new one arrives.
static void TitleBar(const Page* pages, const Rect& P)
{
    const float u = g.u, t = g.switchT, a = g.alpha;
    const Rect H(P.a.x, P.a.y, P.b.x - 52 * u, P.a.y + kHead * u);
    const float x = H.a.x + (kPad + 30) * u, y = H.mid().y - g.fontPx[F_Title] * 0.5f;
    Logo(ImVec2(H.a.x + (kPad + 11) * u, H.mid().y), 11 * u, 1.0f, a, 0.0f);
    PushClip(H);
    if (g.prev >= 0 && t < 0.4f)
    {
        g.alpha = a * (1.0f - t / 0.4f);
        Print(F_Title, ImVec2(x, y - g.switchDir * 10 * u * Ease(t / 0.4f)), Ink(1.0f), pages[g.prev].title);
    }
    const float come = g.prev >= 0 ? Ease((t - 0.25f) / 0.6f) : 1.0f;
    g.alpha = a * come;
    Print(F_Title, ImVec2(x, y + g.switchDir * 10 * u * (1.0f - come)), Ink(1.0f), pages[g.page].title);
    g.alpha = a;
    PopClip();
    if (HeadButton(0xD0720000u, ImVec2(P.b.x - 31 * u, P.a.y + 23 * u), Icon_Minus))
        g.todo = Todo_Close;
}

// Runs the widgets of one page. `live` is the open page; a page that is leaving is drawn without touches.
static void Content(const Page& page, PageState& c, const Rect& view, int index, float alpha, float shift, bool live)
{
    const float u = g.u;
    c.viewH = view.h();
    g.view = view;
    g.seed = Hash(page.title, 77u + (ImGuiID)index);
    g.cx = view.a.x + kPad * u;
    g.cw = view.w() - 2 * kPad * u;
    g.cy = view.a.y - c.scroll + shift;
    g.row = g.cols = g.foldN = 0;
    g.cardOpen = false;
    g.groupA = 1.0f;
    g.base = g.alpha = alpha;
    g.appear = live ? c.appear : 99.0f;
    g.rowDir = live ? g.switchDir : 0.0f;
    const bool was = g.interactive;
    g.interactive = was && live;
    const float y0 = g.cy;
    PushClip(view);
    page.draw();
    EndCard();                                  // forgive a missing EndCard() or EndFold()
    while (g.foldN > 0)
        EndFold();
    g.cols = 0;
    PopClip();
    g.interactive = was;
    c.contentH = g.cy - y0 + 10 * u;
}

// Rows fade out where they scroll under the title or the bottom edge, plus a thin position bar.
static void ScrollHints(const PageState& c, const Rect& view)
{
    const float u = g.u, maxS = Max(0.0f, c.contentH - c.viewH), fade = 12 * u;
    const ImU32 none = ToU32(g.bg, 0.0f);
    const float ft = Clamp01(c.scroll / fade), fb = Clamp01((maxS - c.scroll) / fade);
    if (ft > 0.01f)
        g.dl->AddRectFilledMultiColor(ImVec2(view.a.x + 1, view.a.y), ImVec2(view.b.x - 1, view.a.y + fade), Paper(ft), Paper(ft), none, none);
    if (fb > 0.01f)
        g.dl->AddRectFilledMultiColor(ImVec2(view.a.x + 1, view.b.y - fade), ImVec2(view.b.x - 1, view.b.y), none, none, Paper(fb), Paper(fb));
    if (maxS > 1)
    {
        const bool scrolling = g.owner == Own_Scroll || fabsf(c.scrollV) > 30;
        const float show = Anim(0xD0770000u, scrolling ? 1.0f : 0.0f, 7);
        const float h = Max(18 * u, view.h() * view.h() / c.contentH);
        const float y = view.a.y + 3 * u + (view.h() - 6 * u - h) * Clamp01(c.scroll / maxS);
        Fill(Rect(view.b.x - 5.5f * u, y, view.b.x - 3.5f * u, y + h), Ink(0.30f * show), u);
    }
}

// Splash screen inside the panel: the logo draws itself, the wordmark fades in, a small arc spins below.
static void SplashScreen(const Rect& P, float alpha)
{
    const float u = g.u, t = g.splashT, r = Min(54 * u, Min(P.w(), P.h()) * 0.26f);
    const ImVec2 c(P.mid().x + 0.03f * r, P.mid().y - 8 * u);
    const float s = Clamp01(t / 0.95f);
    Logo(c, r, s * s * (3 - 2 * s), alpha, Clamp01((t - 0.45f) / 0.45f));
    g.dl->PathArcTo(ImVec2(P.mid().x, c.y + r + 34 * u), 7 * u, g.time * 7.0f, g.time * 7.0f + 1.7f, 12);
    g.dl->PathStroke(ToU32(kAccent[1], alpha), 0, 2 * u);
}

// The dock: page icons on tiles that grow under the finger; the tile of the open page is filled with the accent.
static void Dock(const Page* pages, float alpha)
{
    float cx[kMaxPages], size[kMaxPages];
    DockLayout(cx, size);
    const Rect D = DockRect();
    const float u = g.u, base = D.b.y - 9 * u, lift = (1.0f - alpha) * 12 * u;
    const Rect pill(cx[0] - size[0] * 0.5f - 7 * u, D.a.y + lift, cx[g.count - 1] + size[g.count - 1] * 0.5f + 7 * u, D.b.y + lift);
    g.alpha = alpha;
    const float dark = (g.fg.x > g.bg.x ? 0.20f : 0.09f) * alpha;
    for (int s = 0; s < 5; s++)
    {
        const float d = (s + 0.5f) * 1.4f * u, f = 1.0f - s / 5.0f;
        g.dl->AddRect(ImVec2(pill.a.x - d, pill.a.y - d + 1.5f * u), ImVec2(pill.b.x + d, pill.b.y + d + 1.5f * u),
                      IM_COL32(0, 0, 0, (int)(255 * dark * f * f)), 15 * u + d, 0, 1.4f * u + 1.0f);
    }
    Fill(pill, CardCol(), 15 * u);
    Stroke(pill, Ink(0.09f), 15 * u, 1.0f);

    int best = 0;
    for (int i = 0; i < g.count; i++)
    {
        const float s = size[i], sel = Anim(0xD0760000u + (ImGuiID)i, i == g.page ? 1.0f : 0.0f, 13);
        const Rect t(cx[i] - s * 0.5f, base - s + lift, cx[i] + s * 0.5f, base + lift);
        Fill(t, Ink(0.07f * (1 - sel)), s * 0.3f);
        AccFill(t, s * 0.3f, sel * alpha);
        DrawGlyph(pages[i].icon, t.mid(), s * 0.26f, LerpCol(Ink(0.74f), OnAcc(), sel), Max(1.2f, s * 0.052f));
        g.dl->AddCircleFilled(ImVec2(cx[i], D.b.y - 4.5f * u + lift), 1.6f * u, Acc(sel));
        if (size[i] > size[best])
            best = i;
    }

    // name of the page under the finger
    const float show = Clamp01(((size[best] / (kTile * u) - 1.0f) / (kMag - 1.0f) - 0.45f) * 3.0f) * alpha;
    if (show > 0.01f)
    {
        const char* name = pages[best].title;
        const float w = TextSize(F_Small, name).x * 0.5f + 9 * u, y = base - size[best] - 8 * u;
        const Rect tag(cx[best] - w, y - 20 * u, cx[best] + w, y);
        g.alpha = show;
        Fill(tag, Ink(0.94f), 10 * u);
        Print(F_Small, ImVec2(cx[best] - TextSize(F_Small, name).x * 0.5f, tag.mid().y - g.fontPx[F_Small] * 0.5f), Paper(), name);
    }
    g.alpha = 1.0f;
}

// The small button and the panel are one shape: it grows from the button into the panel and back.
static void DrawMenu(const Page* pages)
{
    const float u = g.u, e = g.grow.x * 0.001f, k = Clamp01(e);
    const Rect P = Panel(), chip = ChipRect();
    const float press = Anim(0xD0740000u, g.owner == Own_Chip && g.down ? 1.0f : 0.0f, 18) * 1.5f * u * (1 - k);
    const Rect R(floorf(chip.a.x + (P.a.x - chip.a.x) * e + press + 0.5f), floorf(chip.a.y + (P.a.y - chip.a.y) * e + press + 0.5f),
                 floorf(chip.b.x + (P.b.x - chip.b.x) * e - press + 0.5f), floorf(chip.b.y + (P.b.y - chip.b.y) * e - press + 0.5f));
    const float rad = Min((0.75f + 0.25f * k) * g.style.rounding * u, Min(R.w(), R.h()) * 0.5f);

    g.alpha = 1.0f;
    const float dark = g.fg.x > g.bg.x ? 0.22f : 0.10f;
    for (int s = 0; s < 6; s++)
    {
        const float d = (s + 0.5f) * 1.5f * u, f = 1.0f - s / 6.0f;
        g.dl->AddRect(ImVec2(R.a.x - d, R.a.y - d + 1.5f * u), ImVec2(R.b.x + d, R.b.y + d + 1.5f * u),
                      IM_COL32(0, 0, 0, (int)(255 * dark * f * f)), rad + d, 0, 1.5f * u + 1.0f);
    }
    g.dl->AddRectFilled(R.a, R.b, Paper(), rad);
    g.dl->AddRect(R.a, R.b, Ink(0.10f), rad, 0, 1.0f);
    Logo(R.mid(), 11 * u, 1.0f, 1.0f - Clamp01(e * 3), 0.0f);      // the collapsed button shows the logo

    // The content keeps its final place and is revealed as the shape grows over it.
    const float a = Clamp01((e - 0.6f) / 0.35f);
    const float logoA = a * (1.0f - Clamp01((g.splashT - (kSplash - 0.4f)) / 0.3f));
    const float uiA = a * Clamp01((g.splashT - (kSplash - 0.3f)) / 0.3f);
    if (a > 0.01f)
    {
        PushClip(R);
        if (logoA > 0.01f)
            SplashScreen(P, logoA);
        if (uiA > 0.01f)
        {
            g.base = g.alpha = uiA;
            g.interactive = g.open && e > 0.97f && g.splashT >= kSplash;
            TitleBar(pages, P);
            AccFill(Rect(P.a.x + kPad * u, P.a.y + (kHead - 3) * u, P.b.x - kPad * u, P.a.y + (kHead - 1.5f) * u), u, uiA);

            const Rect view(P.a.x, P.a.y + kHead * u, P.b.x, P.b.y - Max(kFoot * u, kKeys * u * Ease(g.kbT)));
            if (view.h() > 2)
            {
                const float t = g.switchT;
                if (g.prev >= 0 && t < 0.35f && pages[g.prev].draw)
                    Content(pages[g.prev], g.pages[g.prev], view, g.prev, uiA * (1.0f - t / 0.35f), -g.switchDir * 14 * u * Ease(t / 0.35f), false);
                if (pages[g.page].draw)
                    Content(pages[g.page], g.pages[g.page], view, g.page, uiA, 0.0f, true);
                g.alpha = uiA;
                ScrollHints(g.pages[g.page], view);
            }

            // resize grip: a short arc that follows the corner
            g.alpha = uiA * (1.0f - g.kbT);
            const float rr = Max(g.style.rounding * u, 12 * u);
            const float act = Anim(0xD0710000u, g.owner == Own_Resize ? 1.0f : 0.0f, 14);
            g.dl->PathArcTo(ImVec2(P.b.x - rr, P.b.y - rr), rr - 5 * u, 0.13f * kPi, 0.37f * kPi);
            g.dl->PathStroke(LerpCol(Ink(0.32f), Acc(), act), 0, 1.7f * u);

            if (g.kbT > 0.01f)
            {
                g.alpha = uiA;
                Keyboard(P);
            }
        }
        PopClip();
        if (uiA > 0.01f)
            Dock(pages, uiA);
    }
    if (g.kbId && !g.kbSeen)
        g.kbId = 0;                             // the text field is gone (scrolled away, folded, other page)
    g.kbSeen = false;
    g.interactive = false;
    g.alpha = 1.0f;
}

static void DrawToast()
{
    if (g.toastT <= 0)
        return;
    g.toastT -= g.dt;
    if (!g.open)
        return;
    const float u = g.u, a = Min(Ease((2.2f - g.toastT) / 0.25f), Ease(g.toastT / 0.3f)) * Clamp01(g.grow.x * 0.001f);
    const Rect P = Panel();
    const float w = Min(TextSize(F_Body, g.toast).x + 28 * u, P.w() - 16 * u), h = 30 * u, mid = P.mid().x;
    const float y = P.b.y - kFoot * u - 8 * u - h + (1 - a) * 14 * u;
    const Rect r(mid - w * 0.5f, y, mid + w * 0.5f, y + h);
    g.alpha = a;
    Fill(r, Ink(0.96f), h * 0.5f);              // inverted colours, so it reads as a message and not as a control
    PushClip(r.pad(12 * u, 0));
    Print(F_Body, ImVec2(r.a.x + 14 * u, r.mid().y - g.fontPx[F_Body] * 0.5f), Paper(), g.toast);
    PopClip();
    g.alpha = 1.0f;
}

void Menu(const Page* pages, int count)
{
    if (!pages || count <= 0 || !g.font[F_Body])
        return;
    BeginFrame(Min(count, kMaxPages));
    Touch();
    Layout();
    DrawMenu(pages);
    DrawToast();

    if (g.kbDismiss)
        g.kbId = 0;
    g.kbDismiss = false;
    if (!g.down)
        g.owner = Own_None;
}
}
