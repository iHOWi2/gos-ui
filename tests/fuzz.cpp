// Random-touch fuzzer for Gos UI: looks for crashes (UBSan), broken vertices and broken layout invariants.
#include "imgui.h"
#include "imgui_internal.h"
#include "menu.h"
#include "ui/ui_internal.h"
#include <cstdio>
#include <cstdlib>
#include <cmath>
#include <vector>
static std::vector<unsigned char> ReadFile(const char* p){ std::vector<unsigned char> d; FILE* f=fopen(p,"rb"); if(!f) return d; fseek(f,0,SEEK_END); long n=ftell(f); fseek(f,0,SEEK_SET); d.resize(n); if(fread(d.data(),1,n,f)!=(size_t)n) d.clear(); fclose(f); return d; }
static void Atlas(){ ImGuiIO& io=ImGui::GetIO(); io.Fonts->Clear(); ui::AddFonts(); io.Fonts->Build(); unsigned char* px; int w,h; io.Fonts->GetTexDataAsRGBA32(&px,&w,&h); }
static const ImWchar RANGES[] = { 0x0020, 0x00FF, 0x0400, 0x045F, 0x2013, 0x2014, 0x20BD, 0x20BD, 0x2116, 0x2116, 0 };
int main(int argc, char** argv)
{
    if (argc < 3) { fprintf(stderr, "usage: fuzz WIDTH HEIGHT [SEED] [FRAMES]\n"); return 2; }
    int W = atoi(argv[1]), H = atoi(argv[2]); unsigned seed = argc > 3 ? atoi(argv[3]) : 1; int frames = argc > 4 ? atoi(argv[4]) : 20000;
    if (W <= 0 || H <= 0 || frames < 2000) return 2;
    const unsigned initialSeed = seed;
    static std::vector<unsigned char> F[5] = { ReadFile("app/src/main/assets/fonts/GolosText-500-latin.ttf"), ReadFile("app/src/main/assets/fonts/GolosText-500-cyrillic.ttf"), ReadFile("app/src/main/assets/fonts/GolosText-500-latin-ext.ttf"), ReadFile("app/src/main/assets/fonts/GolosText-600-latin.ttf"), ReadFile("app/src/main/assets/fonts/GolosText-600-cyrillic.ttf") };
    for (const auto& font : F)
        if (font.empty()) { fprintf(stderr, "Missing test font: run scripts/fetch_deps.sh first\n"); return 1; }
    ImGui::CreateContext(); { ImGuiIO& io = ImGui::GetIO(); io.IniFilename = nullptr; io.DisplaySize = ImVec2((float)W,(float)H); }
    ui::Fonts f;
    for (int i = 0; i < 5; i++) { ui::FontFiles& d = i < 3 ? f.body : f.title; d.data[i < 3 ? i : i - 3] = F[i].data(); d.size[i < 3 ? i : i - 3] = (int)F[i].size(); }
    f.ranges = RANGES;
    ui::Init(f);
    ui::Ctx& g = ui::g;
    auto PR = [&]() { return ui::Rect(g.px.x, g.py.x, g.px.x + g.size.x, g.py.x + g.size.y); };
    auto rnd = [&]() { seed = seed*1664525u+1013904223u; return ((seed>>8)&0xFFFF)/65535.0f; };
    bool down=false, mouse=false; float mx=0,my=0; int rebuilds=0, maxv=0, still=0, settled=0; long vt=0;
    int seen[ui::kMaxPages]={}, opens=0, docks=0, zoom=0, hov=0, sw=0, kb=0, moves=0, resizes=0, chips=0, scrolls=0, widgets=0, splash=0, toasts=0;
    for (int fr=0; fr<frames; fr++)
    {
        ImGuiIO& io = ImGui::GetIO();
        io.DeltaTime = 1.0f/120.0f + rnd()*rnd()*0.06f;
        const ImGuiMouseSource src = mouse ? ImGuiMouseSource_Mouse : ImGuiMouseSource_TouchScreen;
        float r = rnd();
        const ui::Rect P = PR();
        const float dockY = P.b.y + (8 + 24) * g.u;
        // Give every gesture stream a quiet window so settling checks actually run.
        const bool quiet = fr % 2000 >= 1500;
        if (fr % 2000 == 1500)
        {
            io.AddMouseButtonEvent(0, false);
            io.AddMouseSourceEvent(ImGuiMouseSource_TouchScreen);
            io.AddMousePosEvent(-FLT_MAX, -FLT_MAX);
            down = false;
            mouse = false;
        }
        if (!quiet)
        {
        // touches aimed mostly at the menu, with different gesture shapes
        if (!down && r < 0.10f)
        {
            const float k = rnd();
            if (k < 0.28f) { mx = P.mid().x + (rnd()-0.5f)*290*g.u; my = dockY + (rnd()-0.5f)*50*g.u; }                    // the dock
            else if (k < 0.36f) { mx = P.b.x - 31*g.u + (rnd()-0.5f)*40*g.u; my = P.a.y + 23*g.u + (rnd()-0.5f)*40*g.u; }  // collapse button / collapsed button
            else if (k < 0.42f) { mx = P.b.x - rnd()*30*g.u; my = P.b.y - rnd()*30*g.u; }                                  // resize corner
            else if (g.kbId && k < 0.70f) { mx = P.a.x + g.size.x*rnd(); my = P.b.y - ui::kKeys*g.u*rnd(); }              // keyboard keys
            else if (k < 0.90f) { mx = P.a.x + g.size.x*(rnd()*1.1f-0.05f); my = P.a.y - 30 + (g.size.y+40)*rnd(); }       // the panel
            else { mx = W*rnd(); my = H*rnd(); }
            io.AddMouseSourceEvent(src); io.AddMousePosEvent(mx,my); io.AddMouseButtonEvent(0,true); down=true;
        }
        else if (down && r < 0.22f) { io.AddMouseButtonEvent(0,false); down=false; }
        else if (down && r < 0.70f)
        {
            float k = rnd();
            if (k < 0.4f) mx += (rnd()-0.5f)*W*0.10f; else if (k < 0.8f) my += (rnd()-0.5f)*H*0.12f; else { mx += (rnd()-0.5f)*W*0.06f; my += (rnd()-0.5f)*H*0.06f; }
            io.AddMouseSourceEvent(src); io.AddMousePosEvent(mx,my);
        }
        else if (!down && mouse && r < 0.60f)   // a mouse wanders without pressing, often over the dock
        {
            if (rnd() < 0.5f) { mx = P.mid().x + (rnd()-0.5f)*300*g.u; my = dockY + (rnd()-0.5f)*40*g.u; } else { mx += (rnd()-0.5f)*W*0.05f; my += (rnd()-0.5f)*H*0.05f; }
            io.AddMouseSourceEvent(src); io.AddMousePosEvent(mx,my);
        }
        // outside changes
        float e = rnd();
        if (e < 0.0010f) ui::GetStyle().theme = rnd() < 0.5f ? 0 : 1;
        else if (e < 0.0020f) ui::GetStyle().accent = (int)(rnd()*9) - 1;
        else if (e < 0.0030f) ui::GetStyle().rounding = 30*rnd();
        else if (e < 0.0036f) ui::GetStyle().scale = 0.8f + 0.5f*rnd();
        else if (e < 0.0046f) ui::SetOpen(rnd() < 0.6f);
        else if (e < 0.0050f) ui::ResetLayout();
        else if (e < 0.0056f) { io.DisplaySize = rnd() < 0.5f ? ImVec2((float)W,(float)H) : ImVec2((float)H,(float)W); }   // rotation / resize
        else if (e < 0.0070f) io.AddInputCharacter('a' + (int)(rnd()*25));
        else if (e < 0.0085f) ui::SetPage((int)(rnd()*8) - 1);
        else if (e < 0.0090f) ui::Splash();
        else if (e < 0.0096f && !down) { mouse = !mouse; if (!mouse) { io.AddMouseSourceEvent(ImGuiMouseSource_TouchScreen); io.AddMousePosEvent(-FLT_MAX,-FLT_MAX); } }
        // now and then: jump to the page with the text field and tap it, so the keyboard gets fuzzed too
        if (fr % 1500 == 700 && !down) { ui::SetOpen(true); ui::SetPage(4); g.pages[4].scroll = 0; g.splashT = ui::kSplash; }
        if (fr % 1500 == 760 && !down && g.open && g.page == 4)
        { mx = P.b.x - 60*g.u; my = P.a.y + (85+20)*g.u; io.AddMouseSourceEvent(src); io.AddMousePosEvent(mx,my); io.AddMouseButtonEvent(0,true); io.AddMouseButtonEvent(0,false); }
        if (fr % 4001 == 4000) { ImGui::DestroyContext(); ImGui::CreateContext(); ImGuiIO& io2 = ImGui::GetIO(); io2.IniFilename=nullptr; io2.DisplaySize=ImVec2((float)W,(float)H); ui::Init(f); down=false; mouse=false; still=0; }
        }
        if (ui::FontsDirty()) { Atlas(); rebuilds++; }
        ImGui::NewFrame(); Menu::Draw(); ImGui::Render();
        ImDrawData* dd = ImGui::GetDrawData(); vt += dd->TotalVtxCount; if (dd->TotalVtxCount > maxv) maxv = dd->TotalVtxCount;
        for (int n=0;n<dd->CmdListsCount;n++) for (const ImDrawVert& v : dd->CmdLists[n]->VtxBuffer) if (!(v.pos.x==v.pos.x) || !(v.pos.y==v.pos.y) || fabsf(v.pos.x) > 1e6f || fabsf(v.pos.y) > 1e6f) { printf("BAD VERTEX frame %d\n", fr); return 1; }
        // invariants
        if (g.page < 0 || g.page >= g.count || g.prev < -1 || g.prev >= g.count) { printf("BAD PAGE %d\n", g.page); return 1; }
        const ui::PageState& c = g.pages[g.page];
        if (!(c.scroll == c.scroll) || fabsf(c.scroll) > 1e5f) { printf("BAD SCROLL frame %d %f\n", fr, c.scroll); return 1; }
        if (g.clipN != 0 || g.foldN != 0 || g.cardOpen || g.dl->_Splitter._Count > 1) { printf("UNBALANCED clip %d fold %d card %d channels %d frame %d\n", g.clipN, g.foldN, (int)g.cardOpen, g.dl->_Splitter._Count, fr); return 1; }
        if (!(g.dockT >= 0 && g.dockT <= 1) || !(g.dockX == g.dockX)) { printf("BAD DOCK frame %d %f %f\n", fr, g.dockT, g.dockX); return 1; }
        seen[g.page]++; opens += g.open; docks += g.owner == ui::Own_Dock; zoom += g.dockT > 0.5f; hov += g.hover && g.dockT > 0.5f && g.owner == ui::Own_None; sw += g.prev >= 0; kb += g.kbId != 0;
        moves += g.owner == ui::Own_Move; resizes += g.owner == ui::Own_Resize; chips += g.owner == ui::Own_Chip; scrolls += g.owner == ui::Own_Scroll; widgets += g.owner == ui::Own_Widget;
        splash += g.splashT < ui::kSplash; toasts += g.toastT > 0;
        // After 400 idle frames the menu must be on screen and all animations settled.
        still = down || g.owner != ui::Own_None ? 0 : still + 1;
        if (still > 400)
        {
            settled++;
            const ImVec2 sc = ImGui::GetIO().DisplaySize; const ui::Rect Q = PR(); const float u = g.u;
            if (g.open)
            {
                if (Q.a.x < -1 || Q.a.y < -1 || Q.b.x > sc.x + 1 || Q.b.y + 56 * u > sc.y + 1)
                { printf("PANEL OFF SCREEN frame %d: %.0f,%.0f %.0fx%.0f (+dock %.0f) on %.0fx%.0f\n", fr, Q.a.x, Q.a.y, g.size.x, g.size.y, 56 * u, sc.x, sc.y); return 1; }
                if (g.grow.x < 999) { printf("PANEL NOT GROWN frame %d %.1f\n", fr, g.grow.x); return 1; }
                if (254 * u > g.size.x + 1) { printf("DOCK WIDER THAN PANEL frame %d\n", fr); return 1; }
                const float maxS = c.contentH > c.viewH ? c.contentH - c.viewH : 0;
                if ((c.scroll < -1 || c.scroll > maxS + 1) && !g.kbId && g.splashT >= ui::kSplash) { printf("SCROLL OUT frame %d %.1f max %.1f\n", fr, c.scroll, maxS); return 1; }
                if (g.splashT < ui::kSplash) { printf("SPLASH STUCK frame %d %.2f\n", fr, g.splashT); return 1; }
            }
            else
            {
                const float cx = Q.b.x - 31 * u, cy = Q.a.y + 23 * u, h = 21 * u;
                if (cx - h < -1 || cy - h < -1 || cx + h > sc.x + 1 || cy + h > sc.y + 1) { printf("BUTTON OFF SCREEN frame %d: %.0f,%.0f on %.0fx%.0f\n", fr, cx, cy, sc.x, sc.y); return 1; }
                if (g.grow.x > 1) { printf("PANEL NOT GONE frame %d %.1f\n", fr, g.grow.x); return 1; }
            }
            if (g.prev >= 0) { printf("STUCK PAGE CHANGE frame %d\n", fr); return 1; }
            if (!g.hover && g.dockT > 0.01f) { printf("DOCK STUCK ZOOMED frame %d %.2f\n", fr, g.dockT); return 1; }
        }
    }
    if (settled == 0) { printf("NO SETTLING CHECKS\n"); return 1; }
    printf("fuzz %dx%d seed %u frames %d ok: settled %d rebuilds %d, avg vtx %ld max %d | open %d dock %d zoom %d hover %d switching %d kb %d move %d resize %d chip %d scroll %d widget %d splash %d toast %d | page", W, H, initialSeed, frames, settled, rebuilds, vt/frames, maxv, opens, docks, zoom, hov, sw, kb, moves, resizes, chips, scrolls, widgets, splash, toasts);
    for (int i = 0; i < 6; i++) printf(" %d", seen[i]);
    printf("\n");
    ImGui::DestroyContext(); return 0;
}
