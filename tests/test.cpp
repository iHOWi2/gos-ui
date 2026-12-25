// Headless harness for Gos UI: scripted touches, software raster to PPM, state checks.
#include "imgui.h"
#include "menu.h"
#include "ui/ui_internal.h"
#include <cstdio>
#include <cstdlib>
#include <cmath>
#include <vector>
#include <string>
#include <cstring>

struct Tex { int w = 0, h = 0; const unsigned char* px = nullptr; };
static Tex TEXS[16];
static int W = 2460, H = 1080;
static std::vector<float> FB;
static bool DUMP = false;
static const char* ONLY = "";

static void Raster(ImDrawData* dd)
{
    FB.assign(W * H * 3, 0.0f);
    for (int n = 0; n < dd->CmdListsCount; n++)
    {
        const ImDrawList* cl = dd->CmdLists[n];
        for (const ImDrawCmd& cmd : cl->CmdBuffer)
        {
            const Tex& tex = TEXS[(int)cmd.GetTexID() & 15];
            int cx0 = (int)cmd.ClipRect.x, cy0 = (int)cmd.ClipRect.y, cx1 = (int)cmd.ClipRect.z, cy1 = (int)cmd.ClipRect.w;
            if (cx0 < 0) cx0 = 0;
            if (cy0 < 0) cy0 = 0;
            if (cx1 > W) cx1 = W;
            if (cy1 > H) cy1 = H;
            for (unsigned i = 0; i + 2 < cmd.ElemCount; i += 3)
            {
                const ImDrawVert* v[3];
                for (int k = 0; k < 3; k++) v[k] = &cl->VtxBuffer[cmd.VtxOffset + cl->IdxBuffer[cmd.IdxOffset + i + k]];
                float minx = fminf(v[0]->pos.x, fminf(v[1]->pos.x, v[2]->pos.x)), maxx = fmaxf(v[0]->pos.x, fmaxf(v[1]->pos.x, v[2]->pos.x));
                float miny = fminf(v[0]->pos.y, fminf(v[1]->pos.y, v[2]->pos.y)), maxy = fmaxf(v[0]->pos.y, fmaxf(v[1]->pos.y, v[2]->pos.y));
                int x0 = (int)floorf(minx), x1 = (int)ceilf(maxx), y0 = (int)floorf(miny), y1 = (int)ceilf(maxy);
                if (x0 < cx0) x0 = cx0;
                if (y0 < cy0) y0 = cy0;
                if (x1 > cx1) x1 = cx1;
                if (y1 > cy1) y1 = cy1;
                float ax = v[0]->pos.x, ay = v[0]->pos.y, bx = v[1]->pos.x, by = v[1]->pos.y, cx = v[2]->pos.x, cy = v[2]->pos.y;
                float den = (by - cy) * (ax - cx) + (cx - bx) * (ay - cy);
                if (fabsf(den) < 1e-9f) continue;
                for (int y = y0; y < y1; y++) for (int x = x0; x < x1; x++)
                {
                    float px = x + 0.5f, py = y + 0.5f;
                    float w0 = ((by - cy) * (px - cx) + (cx - bx) * (py - cy)) / den;
                    float w1 = ((cy - ay) * (px - cx) + (ax - cx) * (py - cy)) / den;
                    float w2 = 1 - w0 - w1;
                    if (w0 < 0 || w1 < 0 || w2 < 0) continue;
                    float c[4];
                    for (int k = 0; k < 4; k++)
                        c[k] = (w0 * ((v[0]->col >> (8 * k)) & 255) + w1 * ((v[1]->col >> (8 * k)) & 255) + w2 * ((v[2]->col >> (8 * k)) & 255)) / 255.0f;
                    float u = w0 * v[0]->uv.x + w1 * v[1]->uv.x + w2 * v[2]->uv.x, vv = w0 * v[0]->uv.y + w1 * v[1]->uv.y + w2 * v[2]->uv.y;
                    float t[4] = { 1, 1, 1, 1 };
                    if (tex.px)
                    {
                        int tx = (int)(u * tex.w), ty = (int)(vv * tex.h);
                        if (tx < 0) tx = 0;
                        if (ty < 0) ty = 0;
                        if (tx >= tex.w) tx = tex.w - 1;
                        if (ty >= tex.h) ty = tex.h - 1;
                        for (int k = 0; k < 4; k++) t[k] = tex.px[(ty * tex.w + tx) * 4 + k] / 255.0f;
                    }
                    float a = c[3] * t[3];
                    float* d = &FB[(y * W + x) * 3];
                    for (int k = 0; k < 3; k++) d[k] = d[k] * (1 - a) + c[k] * t[k] * a;
                }
            }
        }
    }
}
static void SavePPM(const char* name)
{
    FILE* f = fopen(name, "wb");
    fprintf(f, "P6\n%d %d\n255\n", W, H);
    std::vector<unsigned char> b(W * H * 3);
    for (size_t i = 0; i < b.size(); i++) { float v = FB[i] * 255.0f; b[i] = (unsigned char)(v < 0 ? 0 : v > 255 ? 255 : v); }
    fwrite(b.data(), 1, b.size(), f);
    fclose(f);
}
static std::vector<unsigned char> ReadFile(const char* p)
{
    std::vector<unsigned char> d;
    FILE* f = fopen(p, "rb");
    if (!f) return d;
    fseek(f, 0, SEEK_END); long n = ftell(f); fseek(f, 0, SEEK_SET);
    d.resize(n);
    if (fread(d.data(), 1, n, f) != (size_t)n) d.clear();
    fclose(f);
    return d;
}
static int REBUILDS = 0;
static void RebuildAtlas()
{
    ImGuiIO& io = ImGui::GetIO();
    io.Fonts->Clear();
    ui::AddFonts();
    io.Fonts->Build();
    unsigned char* px; int tw, th;
    io.Fonts->GetTexDataAsRGBA32(&px, &tw, &th);
    io.Fonts->SetTexID((ImTextureID)1);
    TEXS[1] = Tex{ tw, th, px };
    REBUILDS++;
}

static int FRAME = 0, FAILS = 0;
static void Frame()
{
    ImGuiIO& io = ImGui::GetIO();
    io.DeltaTime = 1.0f / 60.0f;
    if (ui::FontsDirty()) RebuildAtlas();
    ImGui::NewFrame();
    Menu::Draw();
    ImGui::Render();
    FRAME++;
}
static void Run(int n) { for (int i = 0; i < n; i++) Frame(); }
static void Snap(const char* name)
{
    ImDrawData* dd = ImGui::GetDrawData();
    printf("[%4d] %-14s vtx %5d  page %d open %d splash %.2f dock %.2f  panel %.0f,%.0f %.0fx%.0f\n", FRAME, name, dd->TotalVtxCount, ui::g.page, (int)ui::g.open,
           ui::g.splashT, ui::g.dockT, ui::g.px.x, ui::g.py.x, ui::g.size.x, ui::g.size.y);
    char key[40]; snprintf(key, sizeof(key), ",%s,", name);
    if (DUMP && strstr(ONLY, key)) { Raster(dd); char nm[64]; snprintf(nm, sizeof(nm), "s_%s.ppm", name); SavePPM(nm); }
}
static void Pos(float x, float y) { ImGuiIO& io = ImGui::GetIO(); io.AddMouseSourceEvent(ImGuiMouseSource_TouchScreen); io.AddMousePosEvent(x, y); }
static void Down(float x, float y) { Pos(x, y); ImGui::GetIO().AddMouseButtonEvent(0, true); }
static void Up() { ImGui::GetIO().AddMouseButtonEvent(0, false); }
static void Tap(float x, float y) { Down(x, y); Run(3); Up(); Run(1); }
static void Drag(float x0, float y0, float x1, float y1, int frames, int hold = 6)
{
    Down(x0, y0); Run(1);
    for (int i = 1; i <= frames; i++) { Pos(x0 + (x1 - x0) * i / frames, y0 + (y1 - y0) * i / frames); Run(1); }
    Run(hold);
    Up(); Run(1);
}
static void Flick(float x0, float y0, float x1, float y1, int frames) { Drag(x0, y0, x1, y1, frames, 0); }
#define CHECK(cond, ...) do { if (!(cond)) { FAILS++; printf("FAIL [%d] %s : ", FRAME, #cond); printf(__VA_ARGS__); printf("\n"); } } while (0)

static void CheckWordmark(float x, float y, float width)
{
    const float height = width * 22.0f / 124.0f;
    int blue = 0, red = 0;
    float right = x;
    for (const ImDrawList* dl : ImGui::GetDrawData()->CmdLists)
        for (const ImDrawVert& v : dl->VtxBuffer)
            if (v.pos.x >= x - 1 && v.pos.x <= x + width + 1 && v.pos.y >= y - 1 && v.pos.y <= y + height + 1)
            {
                blue += v.col == IM_COL32(0, 102, 179, 255);
                red += v.col == IM_COL32(238, 47, 83, 255);
                if (v.col == IM_COL32(238, 47, 83, 255)) right = fmaxf(right, v.pos.x);
            }
    CHECK(blue > 100 && red > 100 && right > x + width * 0.98f,
          "complete SVG wordmark: blue %d red %d width %.1f/%.1f", blue, red, right - x, width);
}

static const ImWchar RANGES[] = { 0x0020, 0x00FF, 0x0400, 0x045F, 0x2013, 0x2014, 0x20BD, 0x20BD, 0x2116, 0x2116, 0 };
int main(int argc, char** argv)
{
    if (argc > 2) { W = atoi(argv[1]); H = atoi(argv[2]); }
    DUMP = argc > 3 && argv[3][0] != '0';
    if (DUMP) ONLY = argv[3];
    static std::vector<unsigned char> F[5] = { ReadFile("app/src/main/assets/fonts/GolosText-500-latin.ttf"), ReadFile("app/src/main/assets/fonts/GolosText-500-cyrillic.ttf"), ReadFile("app/src/main/assets/fonts/GolosText-500-latin-ext.ttf"), ReadFile("app/src/main/assets/fonts/GolosText-600-latin.ttf"), ReadFile("app/src/main/assets/fonts/GolosText-600-cyrillic.ttf") };
    for (const auto& font : F)
        if (font.empty()) { fprintf(stderr, "Missing test font: run scripts/fetch_deps.sh first\n"); return 1; }
    ImGui::CreateContext();
    ImGuiIO& io = ImGui::GetIO();
    io.IniFilename = nullptr;
    io.DisplaySize = ImVec2((float)W, (float)H);
    ui::Fonts f;
    for (int i = 0; i < 5; i++) { ui::FontFiles& d = i < 3 ? f.body : f.title; d.data[i < 3 ? i : i - 3] = F[i].data(); d.size[i < 3 ? i : i - 3] = (int)F[i].size(); }
    f.ranges = RANGES;
    ui::Init(f);
    ui::Ctx& g = ui::g;
    static const unsigned char grey[4] = { 96, 100, 112, 255 };
    TEXS[2] = Tex{ 1, 1, grey };
    Menu::SetBackground((ImTextureID)2, 16, 9);

    auto PX = [&](float ux) { return g.px.x + ux * g.u; };                    // panel-relative, in UI units
    auto PR = [&](float ux) { return g.px.x + g.size.x - ux * g.u; };
    auto PY = [&](float uy) { return g.py.x + uy * g.u; };
    auto PB = [&](float uy) { return g.py.x + g.size.y - uy * g.u; };
    auto TileX = [&](int i) { return g.px.x + g.size.x * 0.5f + 40 * g.u * (i - (g.count - 1) * 0.5f); };
    auto TileY = [&]() { return PB(0) + (8 + 23) * g.u; };
    auto Page = [&](int i) { Tap(TileX(i), TileY()); };
    auto OnScreen = [&]() { return g.px.x >= -1 && g.py.x >= -1 && g.px.x + g.size.x <= W + 1 && g.py.x + g.size.y + 56 * g.u <= H + 1; };

    Run(2);  Snap("splash02");
    CHECK(g.font[ui::F_Body]->FindGlyphNoFallback(0x20BD) && g.font[ui::F_Body]->FindGlyphNoFallback(0x0436) && g.font[ui::F_Head]->FindGlyphNoFallback(0x0416), "glyphs");
    Run(20); Snap("splash22");
    Run(35); Snap("splash57");
    Run(40); Snap("splash97");
    {
        const float width = fminf(204 * g.u, g.size.x - 48 * g.u);
        const float height = width * 22.0f / 124.0f;
        CheckWordmark(g.px.x + (g.size.x - width) * 0.5f,
                      g.py.x + (g.size.y - height) * 0.5f - 8 * g.u, width);
    }
    CHECK(g.splashT < ui::kSplash, "splash still on %.2f", g.splashT);
    Tap(TileX(2), TileY()); Run(5);
    CHECK(g.page == 0, "dock is off during the splash");
    Run(12); Snap("fade");
    Run(60); Snap("home");
    const float u = g.u;
    CHECK(g.splashT >= ui::kSplash && g.open && g.page == 0, "splash over");
    CheckWordmark(PX(ui::kPad), PY(6), 112 * u);
    CHECK(fabsf(g.size.x / W - 0.40f) < 0.01f && OnScreen(), "width share %.3f", g.size.x / W);
    printf("u %.3f panel %.0fx%.0fu\n", u, g.size.x / u, g.size.y / u);

    // dock: press on the third tile, slide to the fifth, let go
    Down(TileX(2), TileY()); Run(8); Snap("dock_press");
    CHECK(g.owner == ui::Own_Dock && g.dockT > 0.6f, "dock zoom %.2f", g.dockT);
    for (int i = 1; i <= 10; i++) { Pos(TileX(2) + (TileX(4) - TileX(2)) * i / 10, TileY() - 6 * u); Run(1); }
    Run(6); Snap("dock_slide");
    Up(); Run(3); Snap("dock_release"); Run(70); Snap("documents");
    CHECK(g.page == 4 && g.dockT == 0 && g.prev == -1, "page %d dock %.2f", g.page, g.dockT);

    // Documents: text field and the built-in keyboard
    Tap(PR(60), PY(85 + 20)); Run(40); Snap("keyboard");
    CHECK(g.kbId != 0, "keyboard open");
    {
        const float pad = 8 * u, gap = 4 * u, kh = 27 * u, kw = (g.size.x - 2 * pad - 9 * gap) / 10, cell = kw + gap;
        const float sy = PB(ui::kKeys) + pad;
        auto key = [&](int row, float col) { Tap(g.px.x + pad + col * cell + kw * 0.5f, sy + row * (kh + gap) + kh * 0.5f); Run(3); };
        key(2, 9.0f); key(2, 9.0f);                          // erase x2 -> "Play"
        key(0, 0); key(0, 1);                                // "qw"
        key(3, 0.5f); key(0, 4);                             // 123, "5"
        Snap("keyboard2");
        key(3, 9.0f);                                        // done
    }
    Run(40);
    printf("name = '%s'\n", g.kbBuf ? g.kbBuf : "?");
    CHECK(g.kbBuf && std::string(g.kbBuf) == "Playqw5" && g.kbId == 0, "typed text");
    Tap(PX(60), PY(85 + 40 + 22)); Run(12); Snap("toast");
    CHECK(g.toastT > 0 && strstr(g.toast, "сохран"), "toast '%s'", g.toast);
    Run(150);

    // Aim: sliders
    Page(1); Run(4); Snap("switch04"); Run(70); Snap("aim");
    CHECK(g.page == 1, "page %d", g.page);
    Down(PX(150), PY(85 + 24)); Run(1);
    for (int i = 1; i <= 10; i++) { Pos(PX(150) - 6 * u * i, PY(85 + 24) + 0.3f * i); Run(1); }
    Snap("slider_drag");
    CHECK(g.owner == ui::Own_Widget, "slider owns the drag, owner %d", g.owner);
    Up(); Run(30);
    Drag(PR(90), PY(85 + 48 * 3 + 30), PR(90) - 40 * u, PY(85 + 48 * 3 + 30), 8); Run(30); Snap("aim2");
    Flick(PX(100), PB(60), PX(100), PB(60) - 120 * u, 8); Run(60); Snap("aim_scrolled");
    CHECK(g.pages[1].scroll > 10, "scroll %.1f", g.pages[1].scroll);

    // Visuals: colour picker
    Page(2); Run(70); Snap("visuals");
    Tap(PX(60), PY(85 + 38 + 19)); Run(40);
    Drag(PX(50), PY(85 + 76 + 30), PX(160), PY(85 + 76 + 60), 10); Run(20); Snap("color");
    Tap(PX(60), PY(85 + 38 + 19)); Run(40);

    // Taxes: scroll to the button and pay
    Page(3); Run(70); Snap("taxes");
    CHECK(g.page == 3, "page %d", g.page);
    Flick(PX(100), PB(40), PX(100), PB(40) - 190 * u, 8); Run(70); Snap("taxes2");
    Tap(PX(120), PY(411) - g.pages[3].scroll); Run(14); Snap("paid");
    CHECK(g.toastT > 0 && strstr(g.toast, "Оплачено"), "toast '%s' scroll %.0fu", g.toast, g.pages[3].scroll / u);
    Run(150);
    Down(PX(120), PY(411 + 88) - g.pages[3].scroll); Run(30); Snap("hold_mid"); Run(40); Up(); Run(20); Snap("fined");
    CHECK(strstr(g.toast, "Штраф"), "toast '%s'", g.toast);
    Run(150);

    // Style: dark theme, flat blue accent, bigger
    Page(5); Run(70); Snap("style");
    Tap(PR(70), PY(85 + 22 + 18)); Run(6); Snap("theme_mid"); Run(60); Snap("dark");
    CHECK(ui::GetStyle().theme == 1, "dark theme");
    CheckWordmark(PX(ui::kPad), PY(6), 112 * u);
    { const float cell = fminf(34 * u, (g.size.x - 48 * u) / 8); Tap(PX(24) + cell * 1.5f, PY(85 + 58 + 22 + 19)); } Run(40); Snap("dark_blue");
    CHECK(ui::GetStyle().accent == 1, "accent %d", ui::GetStyle().accent);
    ui::GetStyle().accent = 0;
    Page(0); Run(70); Snap("home_dark");
    ui::GetStyle().theme = 0;

    // move by the title, resize by the corner, collapse and reopen
    { const float x0 = g.px.x; Drag(PX(120), PY(20), PX(120) - 0.2f * W, PY(20) + 40, 14); Run(50); Snap("moved"); CHECK(g.px.x < x0 - 0.15f * W && OnScreen(), "moved by the title"); }
    {
        const float w0 = g.size.x, h0 = g.size.y;
        const float minWidth = fmaxf(250.0f, g.count * (ui::kTile + ui::kTileGap) + 20) * u;
        Drag(PR(8), PB(8), PR(8) - 50 * u, PB(8) - 40 * u, 12);
        Run(40); Snap("resized");
        CHECK(fabsf(g.size.x - fmaxf(minWidth, w0 - 50 * u)) < u &&
              g.size.y < h0 - 8 * u && OnScreen(),
              "resized to %.1fx%.1f, minimum width %.1f", g.size.x, g.size.y, minWidth);
    }
    Tap(PR(31), PY(23)); Run(4); Snap("close04"); Run(60); Snap("closed");
    CHECK(!g.open && g.grow.x < 1, "closed");
    Tap(PR(31), PY(23)); Run(6); Snap("reopen_mid"); Run(60); Snap("reopened");
    CHECK(g.open && g.splashT >= ui::kSplash, "reopened without the splash");
    ui::Splash(); Run(30); Snap("splash_again"); Run(120);
    CHECK(g.splashT >= ui::kSplash, "splash over again");

    printf("fails %d, rebuilds %d\n", FAILS, REBUILDS);
    ImGui::DestroyContext();
    return FAILS ? 1 : 0;
}
