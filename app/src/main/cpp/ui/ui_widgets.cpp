// Gos UI widgets. Each one takes a row from the page's layout cursor, handles its touches and draws itself.
#include "ui_internal.h"
#include <ctype.h>

namespace ui
{
static ImGuiID Id(const char* label) { return Hash(label, g.seed); }

// ---------------------------------------------------------------------------------------------------------------------
// layout and shared pieces

// Takes the next row (or the next cell after Columns) and sets the alpha the widget draws with.
static Rect Row(float units)
{
    const float u = g.u, h = units * u;
    Rect r;
    bool first = true;
    if (g.cols > 0)
    {
        const float gap = 8 * u, w = (g.cw - gap * (g.cols - 1)) / g.cols, x = g.cx + g.col * (w + gap);
        r = Rect(x, g.cy, x + w, g.cy + h);
        first = g.col == 0;
        g.colH = Max(g.colH, h);
        if (++g.col >= g.cols)
        {
            g.cy += g.colH;
            g.cols = 0;
        }
    }
    else
    {
        r = Rect(g.cx, g.cy, g.cx + g.cw, g.cy + h);
        g.cy += h;
    }
    if (first)
        g.row++;
    // Rows of a page that was just opened come in one after another.
    const float t = Ease((g.appear - Min(g.row - 1, 14) * 0.028f) / 0.26f);
    g.alpha = g.base * g.groupA * t;
    return r.move(0, (1 - t) * 12 * u * g.rowDir);
}

static bool Visible(const Rect& r) { return r.b.y > g.clip.a.y && r.a.y < g.clip.b.y && g.alpha > 0.004f; }

static void Label(const Rect& r, const char* label, float ink = 0.92f)
{
    Print(F_Body, ImVec2(r.a.x, r.mid().y - g.fontPx[F_Body] * 0.5f), Ink(ink), label, LabelEnd(label));
}

static void PrintRight(int font, float x, float midY, ImU32 col, const char* s)
{
    Print(font, ImVec2(x - TextSize(font, s).x, midY - g.fontPx[font] * 0.5f), col, s);
}

static void PrintCenter(int font, const Rect& r, ImU32 col, const char* s, const char* end = nullptr)
{
    Print(font, ImVec2(r.mid().x - TextSize(font, s, end).x * 0.5f, r.mid().y - g.fontPx[font] * 0.5f), col, s, end);
}

// Soft highlight behind a row while a finger rests on it. Returns the 0..1 press amount.
static float Press(ImGuiID id, const Rect& r)
{
    const float hold = Anim(id ^ 0x70E55u, Held(r) ? 1.0f : 0.0f, 18);
    Fill(r.pad(-8 * g.u, g.u), Ink(0.07f * hold), 10 * g.u);
    return hold;
}

// Small label above a full-width control. A "##hidden" label takes no space.
static void Caption(const char* label)
{
    if (LabelEnd(label) == label)
        return;
    const Rect r = Row(22);
    if (Visible(r))
        Print(F_Small, ImVec2(r.a.x, r.b.y - g.fontPx[F_Small] - 3 * g.u), Ink(0.5f), label, LabelEnd(label));
}

// "v" shape; angle 0 points down, -pi/2 points right.
static void Chevron(ImVec2 c, float s, float angle, ImU32 col, float th)
{
    const float cs = cosf(angle), sn = sinf(angle);
    const ImVec2 src[3] = { ImVec2(-s, -s * 0.5f), ImVec2(0, s * 0.5f), ImVec2(s, -s * 0.5f) };
    ImVec2 p[3];
    for (int i = 0; i < 3; i++)
        p[i] = ImVec2(c.x + src[i].x * cs - src[i].y * sn, c.y + src[i].x * sn + src[i].y * cs);
    g.dl->AddPolyline(p, 3, col, 0, th);
}

// Check mark that draws itself as t goes 0..1.
static void CheckMark(ImVec2 c, float s, ImU32 col, float t, float th)
{
    if (t <= 0.01f)
        return;
    const ImVec2 p0(c.x - s, c.y + s * 0.05f), p1(c.x - s * 0.3f, c.y + s * 0.7f), p2(c.x + s, c.y - s * 0.65f);
    const float l1 = sqrtf((p1.x - p0.x) * (p1.x - p0.x) + (p1.y - p0.y) * (p1.y - p0.y));
    const float l2 = sqrtf((p2.x - p1.x) * (p2.x - p1.x) + (p2.y - p1.y) * (p2.y - p1.y));
    const float d = (l1 + l2) * Clamp01(t);
    ImVec2 p[3] = { p0, p1, p2 };
    int n = 3;
    if (d <= l1)
    {
        p[1] = ImVec2(p0.x + (p1.x - p0.x) * d / l1, p0.y + (p1.y - p0.y) * d / l1);
        n = 2;
    }
    else
        p[2] = ImVec2(p1.x + (p2.x - p1.x) * (d - l1) / l2, p1.y + (p2.y - p1.y) * (d - l1) / l2);
    g.dl->AddPolyline(p, n, col, 0, th);
}

static bool PressedOn(const Rect& r)
{
    return g.interactive && g.pressed && g.owner == Own_Content && r.has(g.press) && g.clip.has(g.press);
}

static void Claim(ImGuiID id)
{
    g.owner = Own_Widget;
    g.ownerId = id;
}

static bool Owns(ImGuiID id) { return g.interactive && g.owner == Own_Widget && g.ownerId == id; }

// ---------------------------------------------------------------------------------------------------------------------
// text rows

void Header(const char* text)
{
    const Rect r = Row(g.row == 0 ? 22 : 30);
    if (Visible(r))
        Print(F_Small, ImVec2(r.a.x, r.b.y - g.fontPx[F_Small] - 4 * g.u), Ink(0.5f), text, LabelEnd(text));
}

void Text(const char* text)
{
    const float px = g.fontPx[F_Body];
    const ImVec2 size = g.font[F_Body]->CalcTextSizeA(px, FLT_MAX, g.cw, text);
    const Rect r = Row(size.y / g.u + 12);
    if (Visible(r))
        g.dl->AddText(g.font[F_Body], px, ImVec2(floorf(r.a.x), floorf(r.a.y + 6 * g.u)), Ink(0.62f), text, nullptr, g.cw);
}

void Value(const char* label, const char* value)
{
    const Rect r = Row(32);
    if (!Visible(r))
        return;
    Label(r, label, 0.6f);
    PrintRight(F_Body, r.b.x, r.mid().y, Ink(0.92f), value);
}

void Progress(const char* label, float fraction)
{
    const ImGuiID id = Id(label);
    const float u = g.u;
    const Rect r = Row(42);
    if (!Visible(r))
        return;
    const float t = Anim(id, Clamp01(fraction), 10), y = r.b.y - 10 * u;
    char text[16];
    snprintf(text, sizeof(text), "%d%%", (int)(Clamp01(fraction) * 100 + 0.5f));
    Print(F_Body, ImVec2(r.a.x, r.a.y + 7 * u), Ink(0.92f), label, LabelEnd(label));
    Print(F_Body, ImVec2(r.b.x - TextSize(F_Body, text).x, r.a.y + 7 * u), Ink(0.5f), text);
    Fill(Rect(r.a.x, y - 1.5f * u, r.b.x, y + 1.5f * u), Ink(0.13f), 1.5f * u);
    AccFill(Rect(r.a.x, y - 1.5f * u, r.a.x + r.w() * t, y + 1.5f * u), 1.5f * u, g.alpha, r.a.x, r.b.x);
}

void Separator()
{
    const Rect r = Row(14);
    if (Visible(r))
        g.dl->AddLine(ImVec2(r.a.x, floorf(r.mid().y)), ImVec2(r.b.x, floorf(r.mid().y)), Ink(0.09f), 1.0f);
}

void Space(float units) { g.cy += units * g.u; }

void Columns(int count)
{
    g.cols = Clamp(count, 1, 6);
    g.col = 0;
    g.colH = 0;
}

// A card collects the rows between BeginCard() and EndCard() on a white tile. Its height is only known at the end,
// so the rows go to a second draw channel and the tile is drawn under them afterwards.
void BeginCard(const char* title)
{
    EndCard();
    const float u = g.u;
    g.cols = 0;
    g.cy += (g.row == 0 ? 4 : 10) * u;
    const float t = Ease((g.appear - Min(g.row, 14) * 0.028f) / 0.26f);     // arrives together with its first row
    g.cardOpen = true;
    g.cardY = g.cy;
    g.cardA = g.base * g.groupA * t;
    g.cardShift = (1 - t) * 12 * u * g.rowDir;
    g.cardFold = g.foldN;
    g.dl->ChannelsSplit(2);
    g.dl->ChannelsSetCurrent(1);
    g.cx += kCardPad * u;
    g.cw -= 2 * kCardPad * u;
    g.cy += 5 * u;
    if (title && LabelEnd(title) != title)
    {
        const Rect r = Row(30);
        if (Visible(r))
            Print(F_Head, ImVec2(r.a.x, r.mid().y - g.fontPx[F_Head] * 0.5f), Ink(1.0f), title, LabelEnd(title));
    }
}

void EndCard()
{
    if (!g.cardOpen)
        return;
    while (g.foldN > g.cardFold)
        EndFold();
    const float u = g.u;
    g.cols = 0;
    g.cy += 5 * u;
    g.cx -= kCardPad * u;
    g.cw += 2 * kCardPad * u;
    g.dl->ChannelsSetCurrent(0);
    g.alpha = g.cardA;
    Fill(Rect(g.cx, g.cardY + g.cardShift, g.cx + g.cw, g.cy + g.cardShift), CardCol(), 12 * u);
    g.dl->ChannelsMerge();
    g.cardOpen = false;
}

// ---------------------------------------------------------------------------------------------------------------------
// on / off

bool Toggle(const char* label, bool* v)
{
    const ImGuiID id = Id(label);
    const float u = g.u;
    const Rect r = Row(38);
    if (!Visible(r))
        return false;
    const bool tap = Tapped(r);
    if (tap)
        *v = !*v;
    const float on = Bounce(id, *v ? 1.0f : 0.0f), k = Clamp01(on), hold = Press(id, r);
    Label(r, label);
    const Rect t(r.b.x - 38 * u, r.mid().y - 11 * u, r.b.x, r.mid().y + 11 * u);
    Fill(t, Ink(0.16f * (1 - k)), 11 * u);
    AccFill(t, 11 * u, k * g.alpha);
    // the knob stretches towards the other side while the finger is down
    const float kr = 8 * u, stretch = 5 * u * hold, cx = t.a.x + 11 * u + (t.w() - 22 * u) * on;
    Fill(Rect(cx - kr - stretch * k, t.mid().y - kr, cx + kr + stretch * (1 - k), t.mid().y + kr), LerpCol(CardCol(), OnAcc(), k), kr);
    return tap;
}

bool Checkbox(const char* label, bool* v)
{
    const ImGuiID id = Id(label);
    const float u = g.u;
    const Rect r = Row(36);
    if (!Visible(r))
        return false;
    const bool tap = Tapped(r);
    if (tap)
        *v = !*v;
    const float on = Anim(id, *v ? 1.0f : 0.0f, 12), s = 9 * u;
    Press(id, r);
    const ImVec2 c(r.a.x + s, r.mid().y);
    const Rect box(c.x - s, c.y - s, c.x + s, c.y + s);
    Stroke(box, Ink(0.34f * (1 - on)), 5.5f * u, 1.5f * u);
    AccFill(box, 5.5f * u, on * g.alpha);
    CheckMark(c, 4.6f * u, OnAcc(), on * 1.3f - 0.3f, 1.8f * u);
    Print(F_Body, ImVec2(box.b.x + 10 * u, r.mid().y - g.fontPx[F_Body] * 0.5f), Ink(0.92f), label, LabelEnd(label));
    return tap;
}

bool Radio(const char* label, int* v, int value)
{
    const ImGuiID id = Id(label);
    const float u = g.u;
    const Rect r = Row(36);
    if (!Visible(r))
        return false;
    const bool tap = Tapped(r) && *v != value;
    if (tap)
        *v = value;
    const float on = Bounce(id, *v == value ? 1.0f : 0.0f), k = Clamp01(on);
    Press(id, r);
    const ImVec2 c(r.a.x + 9 * u, r.mid().y);
    g.dl->AddCircle(c, 8.2f * u, LerpCol(Ink(0.34f), Acc(), k), 0, 1.5f * u);
    g.dl->AddCircleFilled(c, 4.6f * u * Max(on, 0.0f), Acc(k));
    Print(F_Body, ImVec2(c.x + 19 * u, r.mid().y - g.fontPx[F_Body] * 0.5f), Ink(0.92f), label, LabelEnd(label));
    return tap;
}

// ---------------------------------------------------------------------------------------------------------------------
// sliders

struct SliderGeo
{
    Rect r;
    float x0, x1, y;        // thumb travel and track centre line
};

static SliderGeo SliderRow()
{
    SliderGeo s;
    s.r = Row(48);
    s.x0 = s.r.a.x + 9 * g.u;
    s.x1 = s.r.b.x - 9 * g.u;
    s.y = s.r.b.y - 14 * g.u;
    return s;
}

// Sliders move relative to where the finger went down, from anywhere on the row; a tap jumps to that spot.
// The drag starts only once the touch turns out to be horizontal, so scrolling across sliders still works.
static bool Slide(ImGuiID id, const SliderGeo& s, float* t, bool* active)
{
    float& raw = Var(id ^ 0x51DEu, *t);         // unrounded position, keeps integer sliders smooth
    if (PressedOn(s.r))
    {
        g.hDrag = id;
        raw = *t;
    }
    *active = Owns(id) && g.down;
    const float before = *t;
    if (*active)
    {
        raw = Clamp01(raw + g.delta.x / (s.x1 - s.x0));
        *t = raw;
    }
    else if (Tapped(s.r))
        *t = Clamp01((g.mouse.x - s.x0) / (s.x1 - s.x0));
    return *t != before;
}

static void SliderDraw(const SliderGeo& s, ImGuiID id, const char* label, const char* text, float t0, float t1, bool range, bool active)
{
    const float u = g.u, act = Anim(id + 11, active ? 1.0f : 0.0f, 16);
    const float a0 = Anim(id + 12, t0, active ? 45.0f : 16.0f), a1 = Anim(id + 13, t1, active ? 45.0f : 16.0f);
    const float xa = s.x0 + (s.x1 - s.x0) * a0, xb = s.x0 + (s.x1 - s.x0) * a1, rad = (6.5f + 2.5f * act) * u;
    Print(F_Body, ImVec2(s.r.a.x, s.r.a.y + 8 * u), Ink(0.92f), label, LabelEnd(label));
    Print(F_Body, ImVec2(s.r.b.x - TextSize(F_Body, text).x, s.r.a.y + 8 * u), Ink(0.5f + 0.5f * act), text);
    Fill(Rect(s.r.a.x, s.y - 2 * u, s.r.b.x, s.y + 2 * u), Ink(0.13f), 2 * u);
    AccFill(Rect(range ? xa : s.r.a.x, s.y - 2 * u, xb, s.y + 2 * u), 2 * u, g.alpha, s.r.a.x, s.r.b.x);
    // each thumb has the colour of the gradient at its place
    if (range)
        g.dl->AddCircleFilled(ImVec2(xa, s.y), rad, LerpCol(Acc(), Acc2(), (xa - s.r.a.x) / s.r.w()));
    g.dl->AddCircleFilled(ImVec2(xb, s.y), rad, LerpCol(Acc(), Acc2(), (xb - s.r.a.x) / s.r.w()));
}

bool Slider(const char* label, float* v, float lo, float hi, const char* fmt)
{
    const ImGuiID id = Id(label);
    const SliderGeo s = SliderRow();
    if (!Visible(s.r) || hi <= lo)
        return false;
    float t = Clamp01((*v - lo) / (hi - lo));
    bool active;
    const bool changed = Slide(id, s, &t, &active);
    if (changed)
        *v = lo + (hi - lo) * t;
    char text[32];
    snprintf(text, sizeof(text), fmt, *v);
    SliderDraw(s, id, label, text, 0, t, false, active);
    return changed;
}

bool SliderInt(const char* label, int* v, int lo, int hi, const char* fmt)
{
    const ImGuiID id = Id(label);
    const SliderGeo s = SliderRow();
    if (!Visible(s.r) || hi <= lo)
        return false;
    float t = Clamp01((float)(*v - lo) / (float)(hi - lo));
    bool active, changed = false;
    if (Slide(id, s, &t, &active))
    {
        const int nv = lo + (int)floorf(t * (float)(hi - lo) + 0.5f);
        changed = nv != *v;
        *v = nv;
    }
    char text[32];
    snprintf(text, sizeof(text), fmt, *v);
    SliderDraw(s, id, label, text, 0, (float)(*v - lo) / (float)(hi - lo), false, active);
    return changed;
}

bool Range(const char* label, float* from, float* to, float lo, float hi, const char* fmt)
{
    const ImGuiID id = Id(label);
    const SliderGeo s = SliderRow();
    if (!Visible(s.r) || hi <= lo)
        return false;
    float t[2] = { Clamp01((*from - lo) / (hi - lo)), Clamp01((*to - lo) / (hi - lo)) };
    float& which = Var(id + 3, 0.0f);           // the thumb nearest to where the finger went down
    if (PressedOn(s.r))
    {
        const float x = (g.press.x - s.x0) / (s.x1 - s.x0);
        which = (fabsf(x - t[0]) < fabsf(x - t[1]) || (t[0] == t[1] && x < t[0])) ? 0.0f : 1.0f;
    }
    const int k = which > 0.5f ? 1 : 0;
    bool active;
    const bool changed = Slide(id + (ImGuiID)k, s, &t[k], &active);
    if (changed)
    {
        t[k] = k == 0 ? Min(t[0], t[1]) : Max(t[0], t[1]);     // thumbs do not cross
        Var((id + (ImGuiID)k) ^ 0x51DEu) = t[k];
        *from = lo + (hi - lo) * t[0];
        *to = lo + (hi - lo) * t[1];
    }
    char a[24], b[24], text[56];
    snprintf(a, sizeof(a), fmt, *from);
    snprintf(b, sizeof(b), fmt, *to);
    snprintf(text, sizeof(text), "%s - %s", a, b);
    SliderDraw(s, id, label, text, t[0], t[1], true, active);
    return changed;
}

bool Stepper(const char* label, int* v, int lo, int hi, int step)
{
    const ImGuiID id = Id(label);
    const float u = g.u, size = 28 * u;
    const Rect r = Row(40);
    if (!Visible(r))
        return false;
    Label(r, label);
    const Rect plus(r.b.x - size, r.mid().y - size * 0.5f, r.b.x, r.mid().y + size * 0.5f), minus = plus.move(-(size + 38 * u), 0);
    int dir = 0;
    for (int k = 0; k < 2; k++)
    {
        const Rect b = k ? plus : minus, hit = b.pad(-5 * u, -6 * u);
        const bool can = k ? *v < hi : *v > lo;
        float& rep = Var(id + 20 + (ImGuiID)k, 0.0f);
        if (Tapped(hit) && g.held < 0.4f)
            dir = k ? 1 : -1;
        if (Held(hit) && g.held > 0.4f)         // keep it pressed to count quickly
        {
            rep += g.dt;
            if (rep > 0.07f)
            {
                rep = 0;
                dir = k ? 1 : -1;
            }
        }
        const float hold = Anim(id + 30 + (ImGuiID)k, Held(hit) && can ? 1.0f : 0.0f, 20), dim = Anim(id + 40 + (ImGuiID)k, can ? 1.0f : 0.35f, 12);
        Fill(b, Ink((0.10f + 0.10f * hold) * dim), 9 * u);
        DrawIcon(k ? Icon_Plus : Icon_Minus, b.mid(), 5 * u, Ink(0.9f * dim), 1.6f * u);
    }
    const int nv = Clamp(*v + dir * step, lo, hi);
    float& bump = Var(id + 1, 0.0f);            // the number hops in the direction of the change
    const bool changed = nv != *v;
    if (changed)
    {
        bump = nv > *v ? 1.0f : -1.0f;
        *v = nv;
    }
    bump = Approach(bump, 0.0f, 14);
    char text[16];
    snprintf(text, sizeof(text), "%d", *v);
    const Rect mid(minus.b.x, r.a.y, plus.a.x, r.b.y);
    PrintCenter(F_Body, mid.move(0, -bump * 6 * u), Ink(1.0f - 0.5f * fabsf(bump)), text);
    return changed;
}

// ---------------------------------------------------------------------------------------------------------------------
// choices

bool Segmented(const char* label, int* index, const char* const* items, int count)
{
    const ImGuiID id = Id(label);
    const float u = g.u;
    Caption(label);
    const Rect row = Row(36);
    if (!Visible(row) || count <= 0)
        return false;
    const Rect box(row.a.x, row.a.y + 2 * u, row.b.x, row.b.y - 4 * u);
    const float sw = box.w() / count;
    bool changed = false;
    for (int k = 0; k < count; k++)
        if (Tapped(Rect(box.a.x + sw * k, row.a.y, box.a.x + sw * (k + 1), row.b.y)) && *index != k)
        {
            *index = k;
            changed = true;
        }
    const float pos = Bounce(id, (float)*index);    // the highlight slides between segments
    Fill(box, Ink(0.09f), 10 * u);
    AccFill(Rect(box.a.x + sw * pos + 3 * u, box.a.y + 3 * u, box.a.x + sw * (pos + 1) - 3 * u, box.b.y - 3 * u), 7.5f * u, g.alpha, box.a.x, box.b.x);
    for (int k = 0; k < count; k++)
        PrintCenter(F_Body, Rect(box.a.x + sw * k, box.a.y, box.a.x + sw * (k + 1), box.b.y),
                    LerpCol(Ink(0.6f), OnAcc(), 1.0f - fabsf(pos - k)), items[k]);
    return changed;
}

bool Dropdown(const char* label, int* index, const char* const* items, int count)
{
    const ImGuiID id = Id(label);
    const float u = g.u;
    const Rect r = Row(38);
    const float open = Anim(id, g.openId == id ? 1.0f : 0.0f, 13);
    bool changed = false;
    if (Visible(r))
    {
        if (Tapped(r))
            g.openId = g.openId == id ? 0 : id;
        Press(id, r);
        Label(r, label);
        Chevron(ImVec2(r.b.x - 6 * u, r.mid().y), 4.5f * u, kPi * open, Ink(0.55f), 1.6f * u);
        if (*index >= 0 && *index < count)
            PrintRight(F_Body, r.b.x - 20 * u, r.mid().y, Ink(0.55f), items[*index]);
    }
    if (open > 0.005f)      // the list opens in place and pushes the rows below down
    {
        const Rect area = Row((count * 32.0f + 10) * Ease(open));
        const Rect box(area.a.x, area.a.y + 2 * u, area.b.x, area.b.y - 4 * u);
        if (box.h() > 1 && Visible(area))
        {
            Fill(box, Ink(0.06f), 10 * u);
            PushClip(box);
            for (int k = 0; k < count; k++)
            {
                const Rect it(box.a.x, box.a.y + 2 * u + k * 32 * u, box.b.x, box.a.y + 2 * u + (k + 1) * 32 * u);
                if (Tapped(it))
                {
                    changed = *index != k;
                    *index = k;
                    g.openId = 0;
                }
                const float sel = Anim(id + 50 + (ImGuiID)k, *index == k ? 1.0f : 0.0f, 14);
                const float hold = Anim(id + 150 + (ImGuiID)k, Held(it) ? 1.0f : 0.0f, 18);
                Fill(it.pad(3 * u, u), Ink(0.07f * hold), 8 * u);
                Print(F_Body, ImVec2(it.a.x + 12 * u, it.mid().y - g.fontPx[F_Body] * 0.5f), Ink(0.6f + 0.4f * sel), items[k]);
                CheckMark(ImVec2(it.b.x - 16 * u, it.mid().y), 4.2f * u, Acc(), sel, 1.7f * u);
            }
            PopClip();
        }
    }
    return changed;
}

bool Chips(const char* label, unsigned* mask, const char* const* items, int count)
{
    const ImGuiID id = Id(label);
    const float u = g.u, h = 28 * u, gap = 6 * u, padX = 12 * u;
    Caption(label);
    count = Min(count, 32);
    int lines = 1;
    float x = 0;
    for (int k = 0; k < count; k++)             // first pass: how many lines the chips wrap into
    {
        const float w = TextSize(F_Body, items[k]).x + 2 * padX;
        if (x > 0 && x + w > g.cw)
        {
            x = 0;
            lines++;
        }
        x += w + gap;
    }
    const Rect area = Row(lines * 34.0f + 4);
    bool changed = false;
    x = 0;
    float y = area.a.y + 2 * u;
    for (int k = 0; k < count; k++)
    {
        const float w = TextSize(F_Body, items[k]).x + 2 * padX;
        if (x > 0 && x + w > area.w())
        {
            x = 0;
            y += h + gap;
        }
        const Rect c(area.a.x + x, y, area.a.x + x + w, y + h);
        x += w + gap;
        if (!Visible(c))
            continue;
        if (Tapped(c.pad(-3 * u, -3 * u)))
        {
            *mask ^= 1u << k;
            changed = true;
        }
        const float on = Anim(id + 1 + (ImGuiID)k, (*mask >> k) & 1u ? 1.0f : 0.0f, 14);
        const float hold = Anim(id + 100 + (ImGuiID)k, Held(c.pad(-3 * u, -3 * u)) ? 1.0f : 0.0f, 18);
        Fill(c.pad(hold * u, hold * 0.7f * u), LerpCol(Ink(0.10f + 0.06f * hold), Acc(), on), h * 0.5f);
        PrintCenter(F_Body, c, LerpCol(Ink(0.8f), OnAcc(), on), items[k]);
    }
    return changed;
}

bool Swatches(const char* label, int* index, const ImU32* colors, int count, const ImU32* colors2)
{
    const ImGuiID id = Id(label);
    const float u = g.u;
    Caption(label);
    const Rect r = Row(38);
    if (!Visible(r) || count <= 0)
        return false;
    const float cell = Min(34 * u, r.w() / count);
    bool changed = false;
    for (int k = 0; k < count; k++)
    {
        const ImVec2 c(r.a.x + cell * (k + 0.5f), r.mid().y);
        if (Tapped(Rect(c.x - cell * 0.5f, r.a.y, c.x + cell * 0.5f, r.b.y)) && *index != k)
        {
            *index = k;
            changed = true;
        }
        const float on = Bounce(id + 1 + (ImGuiID)k, *index == k ? 1.0f : 0.0f);
        const ImU32 col = Fade(colors[k], g.alpha), col2 = Fade(colors2 ? colors2[k] : colors[k], g.alpha);
        const int from = g.dl->VtxBuffer.Size;
        g.dl->AddCircleFilled(c, (9.5f - 2.5f * on) * u, IM_COL32_WHITE);
        g.dl->AddCircle(c, 12 * u, IM_COL32(255, 255, 255, (int)(255 * Clamp01(on))), 0, 1.6f * u);
        Shade(from, col, col2, c.x - 12 * u, c.x + 12 * u, false);
    }
    return changed;
}

bool Color(const char* label, float rgba[4], bool alpha)
{
    const ImGuiID id = Id(label);
    const float u = g.u;
    const Rect r = Row(38);
    const float open = Anim(id, g.openId == id ? 1.0f : 0.0f, 13);
    bool changed = false;

    // Hue and saturation are remembered here, so they survive when the colour goes grey or black.
    float& H = Var(id + 2, 0.0f), &S = Var(id + 3, 0.0f), &V = Var(id + 4, 0.0f);
    float& cr = Var(id + 5, -1.0f), &cg = Var(id + 6, -1.0f), &cb = Var(id + 7, -1.0f);
    if (cr != rgba[0] || cg != rgba[1] || cb != rgba[2])
    {
        float h, s, v;
        ImGui::ColorConvertRGBtoHSV(rgba[0], rgba[1], rgba[2], h, s, v);
        if (s > 0.001f) H = h;
        if (v > 0.001f) S = s;
        V = v;
        cr = rgba[0], cg = rgba[1], cb = rgba[2];
    }
    const ImU32 solid = Fade(ImGui::ColorConvertFloat4ToU32(ImVec4(rgba[0], rgba[1], rgba[2], 1.0f)), g.alpha);

    if (Visible(r))
    {
        if (Tapped(r))
            g.openId = g.openId == id ? 0 : id;
        Press(id, r);
        Label(r, label);
        const ImVec2 c(r.b.x - 10 * u, r.mid().y);
        char hex[12];
        snprintf(hex, sizeof(hex), "#%02X%02X%02X", (int)(rgba[0] * 255 + 0.5f), (int)(rgba[1] * 255 + 0.5f), (int)(rgba[2] * 255 + 0.5f));
        PrintRight(F_Small, c.x - 18 * u, r.mid().y, Ink(0.5f), hex);
        g.dl->AddCircleFilled(c, 10 * u, solid);
        g.dl->AddCircle(c, 10 * u, Ink(0.22f), 0, 1.0f);
    }
    if (open > 0.005f)
    {
        const Rect area = Row((4.0f + 84 + 10 + 16 + (alpha ? 8 + 16 : 0) + 10) * Ease(open));
        if (!Visible(area))
            return changed;
        PushClip(area);
        const Rect sv(area.a.x, area.a.y + 4 * u, area.b.x, area.a.y + 88 * u);
        const Rect hb(area.a.x, sv.b.y + 10 * u, area.b.x, sv.b.y + 26 * u);
        const Rect ab(area.a.x, hb.b.y + 8 * u, area.b.x, hb.b.y + 24 * u);
        const float bx0 = area.a.x + 8 * u, bw = area.w() - 16 * u;     // thumb travel on the two bars

        // These take the finger at touch-down: the square needs vertical drags too.
        if (PressedOn(sv)) Claim(id + 10);
        if (PressedOn(hb.pad(0, -5 * u))) Claim(id + 11);
        if (alpha && PressedOn(ab.pad(0, -5 * u))) Claim(id + 12);
        bool edit = false;
        if (Owns(id + 10))
        {
            S = Clamp01((g.mouse.x - sv.a.x) / sv.w());
            V = 1.0f - Clamp01((g.mouse.y - sv.a.y) / sv.h());
            edit = true;
        }
        if (Owns(id + 11))
        {
            H = Clamp01((g.mouse.x - bx0) / bw);
            edit = true;
        }
        if (Owns(id + 12))
        {
            rgba[3] = Clamp01((g.mouse.x - bx0) / bw);
            changed = true;
        }
        if (edit)
        {
            ImGui::ColorConvertHSVtoRGB(H, S, V, rgba[0], rgba[1], rgba[2]);
            cr = rgba[0], cg = rgba[1], cb = rgba[2];
            changed = true;
        }

        const ImU32 white = Fade(IM_COL32_WHITE, g.alpha), black = Fade(IM_COL32_BLACK, g.alpha), ring = Fade(IM_COL32_BLACK, 0.35f * g.alpha);
        float hr, hg, hbl;
        ImGui::ColorConvertHSVtoRGB(H, 1, 1, hr, hg, hbl);
        Gradient(sv, white, Fade(ImGui::ColorConvertFloat4ToU32(ImVec4(hr, hg, hbl, 1)), g.alpha), false, 9 * u);
        Gradient(sv, black & 0x00FFFFFFu, black, true, 9 * u);
        const ImVec2 sp(sv.a.x + sv.w() * S, sv.a.y + sv.h() * (1 - V));
        g.dl->AddCircle(sp, 7.5f * u, ring, 0, 1.0f);
        g.dl->AddCircle(sp, 6 * u, white, 0, 2 * u);

        // hue bar: six pieces, each a plain linear gradient
        for (int k = 0; k < 6; k++)
        {
            float c0[3], c1[3];
            ImGui::ColorConvertHSVtoRGB(k / 6.0f, 1, 1, c0[0], c0[1], c0[2]);
            ImGui::ColorConvertHSVtoRGB((k + 1) / 6.0f, 1, 1, c1[0], c1[1], c1[2]);
            const Rect p(hb.a.x + hb.w() * k / 6.0f, hb.a.y, hb.a.x + hb.w() * (k + 1) / 6.0f + (k < 5 ? 1.0f : 0.0f), hb.b.y);
            Gradient(p, Fade(ImGui::ColorConvertFloat4ToU32(ImVec4(c0[0], c0[1], c0[2], 1)), g.alpha),
                     Fade(ImGui::ColorConvertFloat4ToU32(ImVec4(c1[0], c1[1], c1[2], 1)), g.alpha), false,
                     k == 0 || k == 5 ? 8 * u : 0.0f, k == 0 ? ImDrawFlags_RoundCornersLeft : k == 5 ? ImDrawFlags_RoundCornersRight : 0);
        }
        const ImVec2 hp(bx0 + bw * H, hb.mid().y);
        g.dl->AddCircleFilled(hp, 7 * u, white);
        g.dl->AddCircle(hp, 7 * u, ring, 0, 1.0f);

        if (alpha)
        {
            Fill(ab, Ink(0.10f), 8 * u);
            Gradient(ab, solid & 0x00FFFFFFu, solid, false, 8 * u);
            const ImVec2 ap(bx0 + bw * Clamp01(rgba[3]), ab.mid().y);
            g.dl->AddCircleFilled(ap, 7 * u, white);
            g.dl->AddCircle(ap, 7 * u, ring, 0, 1.0f);
        }
        PopClip();
    }
    return changed;
}

// ---------------------------------------------------------------------------------------------------------------------
// text input and the built-in keyboard

// Edits the text of the active field. '\b' erases the last character.
static bool Type(char ch)
{
    if (!g.kbBuf || g.kbCap < 2)
        return false;
    const int len = (int)strlen(g.kbBuf);
    if (ch == '\b')
    {
        if (len == 0)
            return false;
        g.kbBuf[len - 1] = 0;
        return true;
    }
    if (len + 1 >= g.kbCap)
        return false;
    g.kbBuf[len] = ch;
    g.kbBuf[len + 1] = 0;
    return true;
}

bool Input(const char* label, char* buf, int bufSize)
{
    const ImGuiID id = Id(label);
    const float u = g.u;
    const Rect r = Row(40);
    if (!Visible(r) || !buf || bufSize < 2)
        return false;
    if (Tapped(r))
    {
        g.kbId = g.kbId == id ? 0 : id;
        g.kbShift = g.kbSym = false;
        g.kbDismiss = false;
    }
    const bool active = g.kbId == id;
    bool changed = false;
    if (active)
    {
        g.kbSeen = true;
        g.kbBuf = buf;
        g.kbCap = bufSize;
        changed = g.kbChanged;
        g.kbChanged = false;
        // keep the field above the keyboard
        const float over = r.b.y + 6 * u - g.view.b.y;
        if (over > 0 && g.owner != Own_Scroll)
            g.pages[g.page].scroll += over * (1.0f - expf(-16.0f * g.dt));
        // characters from a hardware keyboard, or fed by the host through ImGuiIO
        ImGuiIO& io = ImGui::GetIO();
        for (int i = 0; i < io.InputQueueCharacters.Size; i++)
        {
            const unsigned ch = io.InputQueueCharacters[i];
            if (ch >= 32 && ch < 127 && Type((char)ch))
                changed = true;
        }
        if (ImGui::IsKeyPressed(ImGuiKey_Backspace, true) && Type('\b'))
            changed = true;
        if (ImGui::IsKeyPressed(ImGuiKey_Enter, false))
            g.kbId = 0;
    }
    const float focus = Anim(id, active ? 1.0f : 0.0f, 14);
    Press(id, r);
    Label(r, label);
    const Rect f(r.a.x + r.w() * 0.44f, r.a.y + 5 * u, r.b.x, r.b.y - 5 * u);
    Fill(f, Ink(0.09f), 9 * u);
    Stroke(f, Acc(focus), 9 * u, 1.5f * u);
    PushClip(f.pad(9 * u, 0));
    const float tw = TextSize(F_Body, buf).x, room = f.w() - 21 * u;
    const float x = f.a.x + 9 * u - Max(0.0f, tw - room);       // a long text keeps its end in view
    const float ty = f.mid().y - g.fontPx[F_Body] * 0.5f;
    Print(F_Body, ImVec2(x, ty), Ink(0.95f), buf);
    if (active && fmodf(g.time, 1.0f) < 0.55f)
        g.dl->AddLine(ImVec2(x + tw + 1.5f * u, ty + u), ImVec2(x + tw + 1.5f * u, ty + g.fontPx[F_Body] - u), Acc(), 1.5f * u);
    PopClip();
    return changed;
}

// A key fires on release, so sliding off it cancels. `repeat` keys also fire while held.
static bool Key(int code, const Rect& k, const char* text, int icon, bool accent, bool repeat)
{
    const float u = g.u;
    const bool over = g.owner == Own_Keyboard && k.pad(-2 * u, -2 * u).has(g.mouse);
    bool fire = over && g.released && !(repeat && g.held > 0.4f);
    if (repeat && over && g.down && g.held > 0.4f)
    {
        g.kbRepeat += g.dt;
        if (g.kbRepeat > 0.07f)
        {
            g.kbRepeat = 0;
            fire = true;
        }
    }
    const float hold = Anim(0x4B000000u + (ImGuiID)code, over && g.down ? 1.0f : 0.0f, 24);
    Fill(k, accent ? LerpCol(Acc(), Ink(0.5f), hold * 0.5f) : LerpCol(Ink(0.10f), Acc(), hold), 7 * u);
    const ImU32 col = accent ? OnAcc() : LerpCol(Ink(0.92f), OnAcc(), hold);
    if (icon >= 0)
        DrawIcon((Icon)icon, k.mid(), 5.5f * u, col, 1.6f * u);
    else
        PrintCenter(text[1] ? F_Small : F_Body, k, col, text);
    return fire;
}

// The keyboard slides up inside the panel, so text can be typed where the system keyboard is not available.
void Keyboard(const Rect& R)
{
    static const char* const kRows[2][3] = { { "qwertyuiop", "asdfghjkl", "zxcvbnm" }, { "1234567890", "-_.,:;!?@", "()/+=*#" } };
    const float u = g.u, pad = 8 * u, gap = 4 * u, kh = 27 * u;
    const Rect sheet(R.a.x, R.b.y - kKeys * u * Ease(g.kbT), R.b.x, R.b.y);
    const float kw = (sheet.w() - 2 * pad - 9 * gap) / 10, cell = kw + gap, x0 = sheet.a.x + pad;
    PushClip(sheet);
    Fill(sheet, Ink(0.045f), g.style.rounding * u, ImDrawFlags_RoundCornersBottom);
    g.dl->AddLine(sheet.a, ImVec2(sheet.b.x, sheet.a.y), Ink(0.10f), 1.0f);

    char typed = 0;
    float y = sheet.a.y + pad;
    for (int row = 0; row < 3; row++, y += kh + gap)
    {
        const char* s = kRows[g.kbSym ? 1 : 0][row];
        const int len = (int)strlen(s);
        float x = x0 + (10 - len) * cell * 0.5f;
        for (int i = 0; i < len; i++, x += cell)
        {
            const char ch = g.kbShift && !g.kbSym ? (char)toupper((unsigned char)s[i]) : s[i];
            const char text[2] = { ch, 0 };
            if (Key(s[i], Rect(x, y, x + kw, y + kh), text, -1, false, false))
                typed = ch;
        }
    }
    const float y3 = sheet.a.y + pad + 2 * (kh + gap), y4 = y3 + kh + gap;
    if (!g.kbSym && Key(1, Rect(x0, y3, x0 + 1.5f * cell - gap, y3 + kh), "", Icon_Shift, g.kbShift, false))
        g.kbShift = !g.kbShift;
    if (Key(2, Rect(x0 + 8.5f * cell, y3, x0 + 10 * cell - gap, y3 + kh), "", Icon_Erase, false, true))
        typed = '\b';
    if (Key(3, Rect(x0, y4, x0 + 2 * cell - gap, y4 + kh), g.kbSym ? "abc" : "123", -1, false, false))
        g.kbSym = !g.kbSym;
    if (Key(4, Rect(x0 + 2 * cell, y4, x0 + 7 * cell - gap, y4 + kh), "space", -1, false, false))
        typed = ' ';
    if (Key(5, Rect(x0 + 7 * cell, y4, x0 + 8 * cell - gap, y4 + kh), ".", -1, false, false))
        typed = '.';
    if (Key(6, Rect(x0 + 8 * cell, y4, x0 + 10 * cell - gap, y4 + kh), "", Icon_Check, true, false))
        g.kbId = 0;

    // kbSeen: the field was drawn this frame, so its buffer pointer is fresh
    if (typed && g.kbId && g.kbSeen && Type(typed))
    {
        g.kbChanged = true;
        if (typed != '\b')
            g.kbShift = false;
    }
    PopClip();
}

// ---------------------------------------------------------------------------------------------------------------------
// buttons

static void ButtonFace(const Rect& b, ButtonStyle style, float hold)
{
    const float rad = 11 * g.u;
    if (style == Button_Accent)
    {
        AccFill(b, rad, g.alpha);
        Fill(b, Paper(0.20f * hold), rad);
    }
    else if (style == Button_Outline)
    {
        Fill(b, Ink(0.08f * hold), rad);
        Stroke(b, Ink(0.24f), rad, 1.2f * g.u);
    }
    else
        Fill(b, Ink(0.10f + 0.09f * hold), rad);
}

// Shared by all buttons: takes a row, returns the face rectangle (it shrinks a little while pressed).
static bool ButtonRow(ImGuiID id, Rect* face, Rect* hit, float* hold)
{
    const float u = g.u;
    const Rect r = Row(44);
    *hit = Rect(r.a.x, r.a.y + 4 * u, r.b.x, r.b.y - 4 * u);
    if (!Visible(r))
        return false;
    *hold = Anim(id, Held(*hit) ? 1.0f : 0.0f, 20);
    *face = hit->pad(1.5f * u * *hold, u * *hold);
    return true;
}

bool Button(const char* label, ButtonStyle style)
{
    Rect face, hit;
    float hold;
    if (!ButtonRow(Id(label), &face, &hit, &hold))
        return false;
    ButtonFace(face, style, hold);
    PrintCenter(F_Body, face, style == Button_Accent ? OnAcc() : Ink(0.95f), label, LabelEnd(label));
    return Tapped(hit);
}

bool IconButton(const char* id, Icon icon, ButtonStyle style)
{
    Rect face, hit;
    float hold;
    if (!ButtonRow(Id(id), &face, &hit, &hold))
        return false;
    ButtonFace(face, style, hold);
    DrawIcon(icon, face.mid(), 6 * g.u, style == Button_Accent ? OnAcc() : Ink(0.95f), 1.7f * g.u);
    return Tapped(hit);
}

bool HoldButton(const char* label, float seconds)
{
    const ImGuiID id = Id(label);
    Rect face, hit;
    float hold;
    if (!ButtonRow(id, &face, &hit, &hold))
        return false;
    float& fill = Var(id + 1, 0.0f), &done = Var(id + 2, 0.0f);
    bool fired = false;
    if (Held(hit) && done == 0)
    {
        fill += g.dt / Max(seconds, 0.1f);
        if (fill >= 1)
        {
            fill = 1;
            done = 1;                           // fires once per press
            fired = true;
        }
    }
    else if (!Held(hit))
    {
        fill = Approach(fill, 0.0f, done != 0 ? 5.0f : 10.0f);
        if (fill <= 0)
            done = 0;
    }
    ButtonFace(face, Button_Outline, hold);
    PrintCenter(F_Body, face, Ink(0.95f), label, LabelEnd(label));
    if (fill > 0.001f)                          // the accent colour floods in from the left, the text inverts under it
    {
        PushClip(Rect(face.a.x, face.a.y, face.a.x + face.w() * fill, face.b.y));
        AccFill(face, 11 * g.u, g.alpha);
        PrintCenter(F_Body, face, OnAcc(), label, LabelEnd(label));
        PopClip();
    }
    return fired;
}

// ---------------------------------------------------------------------------------------------------------------------
// collapsible group

bool BeginFold(const char* label, bool openByDefault)
{
    const ImGuiID id = Id(label);
    const float u = g.u;
    const Rect r = Row(38);
    float& state = Var(id + 1, openByDefault ? 1.0f : 0.0f);
    const float a = Anim(id, state, 12);
    if (Visible(r))
    {
        if (Tapped(r))
            state = state > 0.5f ? 0.0f : 1.0f;
        Press(id, r);
        Label(r, label);
        Chevron(ImVec2(r.b.x - 6 * u, r.mid().y), 4.5f * u, -kPi * 0.5f * (1 - a), Ink(0.55f), 1.6f * u);
    }
    if ((a < 0.005f && state < 0.5f) || g.foldN >= IM_ARRAYSIZE(g.folds))
        return false;
    // The content is laid out at full height and clipped to the animated one (height measured last frame).
    Fold& f = g.folds[g.foldN++];
    f.id = id;
    f.y = g.cy;
    f.t = Ease(a);
    f.groupA = g.groupA;
    g.groupA *= a;
    PushClip(Rect(g.clip.a.x, g.cy, g.clip.b.x, g.cy + Var(id + 2, 0.0f) * f.t));
    return true;
}

void EndFold()
{
    if (g.foldN <= 0)
        return;
    const Fold f = g.folds[--g.foldN];
    Var(f.id + 2, 0.0f) = g.cy - f.y;
    g.cy = f.y + (g.cy - f.y) * f.t;
    g.groupA = f.groupA;
    PopClip();
}

// ---------------------------------------------------------------------------------------------------------------------
// palette

void StyleEditor()
{
    Style& s = g.style;
    static const char* const kThemes[] = { "Светлая", "Тёмная" };
    BeginCard("Оформление");
    Segmented("Тема", &s.theme, kThemes, 2);

    ImU32 colors[kAccentCount], colors2[kAccentCount];
    for (int i = 0; i < kAccentCount; i++)
        colors[i] = colors2[i] = ToU32(kAccent[i], 1.0f);
    colors2[0] = ToU32(kAccent[2], 1.0f);       // the first dot is the gradient
    if (s.accent >= 0)
        s.custom = g.accent;                    // the picker starts from whatever is in use
    Swatches("Акцент", &s.accent, colors, kAccentCount, colors2);
    if (Color("Свой цвет", &s.custom.x, false))
        s.accent = -1;
    EndCard();

    BeginCard("Размеры");
    Slider("Размер", &g.scaleUi, 80, 130, "%.0f%%");
    Slider("Скругление", &s.rounding, 2, 24, "%.0f");
    EndCard();
}
}
