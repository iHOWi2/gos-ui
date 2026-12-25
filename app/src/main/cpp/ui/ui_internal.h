// Internals shared by ui_core.cpp and ui_widgets.cpp. Code that only builds a menu needs ui.h alone.
#pragma once
#include "ui.h"
#include <math.h>
#include <stdio.h>
#include <string.h>

namespace ui
{
    const int kMaxPages = 8;
    const int kAccentCount = 8;
    extern const ImVec4 kAccent[kAccentCount];      // [0] is not used: accent 0 follows the text colour

    // Layout constants in UI units. One unit is 1/400 of the screen height at scale 1.
    const float kHead = 46, kFoot = 12, kPad = 12, kChip = 42, kKeys = 136;        // panel: title bar, bottom margin, side padding, collapsed button, keyboard
    const float kDock = 48, kDockGap = 8, kTile = 34, kTileGap = 6, kMag = 1.75f;   // dock: height, gap to the panel, icon tile, gap between tiles, largest zoom
    const float kCardPad = 12;
    const float kSplash = 1.9f;                                                     // length of the splash screen, seconds

    const float kPi = 3.14159265f;
    template <typename T> inline T Min(T a, T b) { return a < b ? a : b; }
    template <typename T> inline T Max(T a, T b) { return a > b ? a : b; }
    template <typename T> inline T Clamp(T v, T lo, T hi) { return v < lo ? lo : v > hi ? hi : v; }

    struct Rect
    {
        ImVec2 a, b;                                // top-left, bottom-right
        Rect() {}
        Rect(float x0, float y0, float x1, float y1) : a(x0, y0), b(x1, y1) {}
        float w() const { return b.x - a.x; }
        float h() const { return b.y - a.y; }
        ImVec2 mid() const { return ImVec2((a.x + b.x) * 0.5f, (a.y + b.y) * 0.5f); }
        bool has(ImVec2 p) const { return p.x >= a.x && p.x < b.x && p.y >= a.y && p.y < b.y; }
        Rect pad(float x, float y) const { return Rect(a.x + x, a.y + y, b.x - x, b.y - y); }   // positive shrinks
        Rect move(float x, float y) const { return Rect(a.x + x, a.y + y, b.x + x, b.y + y); }
        Rect clip(const Rect& o) const
        {
            Rect r(Max(a.x, o.a.x), Max(a.y, o.a.y), Min(b.x, o.b.x), Min(b.y, o.b.y));
            r.b.x = Max(r.b.x, r.a.x);
            r.b.y = Max(r.b.y, r.a.y);
            return r;
        }
    };

    // Damped spring. z below 1 overshoots a little, which is what makes things feel alive.
    struct Spring
    {
        float x = 0, v = 0;
        void snap(float to) { x = to; v = 0; }
        void step(float to, float dt, float k = 240.0f, float z = 0.80f);
    };

    // Who owns the finger from touch-down to release.
    enum Owner
    {
        Own_None, Own_Outside,
        Own_Content,                                // on the page, not decided yet: tap, scroll or slider drag
        Own_Scroll,
        Own_Header, Own_Dock, Own_Chip,             // title bar, the dock, the collapsed button
        Own_Move, Own_Resize, Own_Keyboard,
        Own_Widget                                  // a slider or picker took it, see Ctx::ownerId
    };

    enum { F_Small, F_Body, F_Title, F_Head, F_Logo, F_Count };     // F_Head: card titles, F_Logo: wordmark of the splash screen
    enum Todo { Todo_None, Todo_Close };

    struct PageState
    {
        float scroll = 0, scrollV = 0, contentH = 0, viewH = 0;
        float appear = 99;                          // seconds since the page was opened, staggers its rows
    };

    // Fixed table of animation values keyed by widget id. No allocation, references stay valid.
    struct Vars
    {
        enum { N = 4096 };
        ImGuiID key[N] = {};
        float val[N] = {};
        float& at(ImGuiID id, float init);
    };

    struct Fold { ImGuiID id; float y, t, groupA; };

    struct Ctx
    {
        Style style;
        Fonts fonts;
        ImFont* font[F_Count] = {};
        float fontPx[F_Count] = {};
        float fontU = 0;                            // unit the fonts were baked for
        bool fontsDirty = true;
        float scaleUi = 100, scaleSeen = 1;         // size slider value (applied on release) and the last applied scale

        // frame
        ImDrawList* dl = nullptr;
        ImVec2 screen;
        float u = 2.7f, dt = 0.016f, time = 0;
        ImVec4 bg, card, fg, accent, accent2, onAccent;     // theme colours, animated towards the chosen theme
        bool themeSet = false;

        // touch
        ImVec2 mouse, press, delta, vel;
        bool down = false, pressed = false, released = false, moved = false;
        float held = 0;
        int owner = Own_None;
        ImGuiID ownerId = 0, hDrag = 0;             // hDrag: widget that wants horizontal drags starting on it
        ImVec2 pointer;                             // where the pointer is, pressed or not
        bool hover = false;                         // the pointer is a mouse, so it can point without pressing

        // menu
        bool started = false, startOpen = true, open = false, placed = false;
        int count = 0, page = 0, prev = -1;         // prev: the page that is leaving during a page change, else -1
        int todo = Todo_None, todoArg = 0;
        float switchT = 1, switchDir = 1;           // page change progress 0..1 and direction (+1 towards a later page)
        float splashT = 0;                          // seconds of the splash screen played so far
        float dockT = 0, dockX = 0;                 // dock zoom 0..1 and the x it is centred on
        ImVec2 pos, size, grab;                     // where the panel should be; px / py is where it is drawn
        Spring px, py, grow;                        // grow: 0 = collapsed button, 1000 = full panel
        PageState pages[kMaxPages];

        // layout cursor while a page draws its widgets
        Rect view, clip, clips[8];
        int clipN = 0;
        float cx = 0, cw = 0, cy = 0, colH = 0;
        int cols = 0, col = 0, row = 0;
        float alpha = 1, base = 1, groupA = 1, appear = 99, rowDir = 1;
        bool interactive = false;
        ImGuiID seed = 0, openId = 0;               // openId: the one expanded dropdown / colour picker
        Fold folds[4];
        int foldN = 0;
        bool cardOpen = false;                      // between BeginCard() and EndCard()
        float cardY = 0, cardA = 1, cardShift = 0;
        int cardFold = 0;

        // built-in keyboard
        ImGuiID kbId = 0;
        char* kbBuf = nullptr;
        int kbCap = 0;
        float kbT = 0, kbRepeat = 0;
        bool kbShift = false, kbSym = false, kbSeen = false, kbChanged = false, kbDismiss = false;

        char toast[160] = {};
        float toastT = 0;
        Vars vars;
    };
    extern Ctx g;

    // ---- maths and colour
    inline float Clamp01(float v) { return v < 0 ? 0 : v > 1 ? 1 : v; }
    float Ease(float t);                                        // ease-out, 0..1
    float Approach(float v, float to, float speed);             // exponential follow, frame-rate independent
    ImVec4 Lerp4(const ImVec4& a, const ImVec4& b, float t);
    ImU32 ToU32(const ImVec4& c, float alpha);
    ImU32 LerpCol(ImU32 a, ImU32 b, float t);
    ImU32 Fade(ImU32 c, float alpha);
    // Theme colours multiplied by the alpha of the row being drawn. Ink = text, Paper = panel, CardCol = card.
    // Acc and Acc2 are the two ends of the accent gradient; they are equal when the accent is one colour.
    ImU32 Ink(float a = 1.0f);
    ImU32 Paper(float a = 1.0f);
    ImU32 CardCol(float a = 1.0f);
    ImU32 Acc(float a = 1.0f);
    ImU32 Acc2(float a = 1.0f);
    ImU32 OnAcc(float a = 1.0f);

    // ---- per-widget state
    ImGuiID Hash(const char* s, ImGuiID seed);
    const char* LabelEnd(const char* label);
    float& Var(ImGuiID id, float init = 0.0f);
    float Anim(ImGuiID id, float target, float speed = 14.0f);  // smooth value that follows target
    float Bounce(ImGuiID id, float target);                     // same with a spring

    // ---- drawing
    void Fill(const Rect& r, ImU32 col, float rounding = 0.0f, ImDrawFlags flags = 0);
    void Stroke(const Rect& r, ImU32 col, float rounding, float thickness);
    ImVec2 TextSize(int font, const char* s, const char* end = nullptr);
    void Print(int font, ImVec2 pos, ImU32 col, const char* s, const char* end = nullptr);
    void DrawIcon(Icon icon, ImVec2 c, float size, ImU32 col, float thickness);
    void Shade(int fromVertex, ImU32 c0, ImU32 c1, float lo, float hi, bool vertical);
    void Gradient(const Rect& r, ImU32 c0, ImU32 c1, bool vertical, float rounding, ImDrawFlags flags = 0);
    void AccFill(const Rect& r, float rounding, float alpha = 1.0f, float lo = 0.0f, float hi = 0.0f);
    void PushClip(Rect r);                                      // intersects with the current clip, also limits touches
    void PopClip();

    // ---- touch
    bool Tapped(const Rect& r, int owner = Own_Content);
    bool Held(const Rect& r, int owner = Own_Content);

    // ---- menu <-> widgets
    void Keyboard(const Rect& panel);
}
