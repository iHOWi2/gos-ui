// Gos UI: a compact touch menu for Dear ImGui in the style of the Gosuslugi portal.
//
// One panel of white cards on a grey sheet, and under it a dock like the one in macOS: the page icons grow
// under the finger (or the mouse) and shrink back when it leaves. Slide along the dock and let go to open a page.
// Drag the title to move the menu, drag the corner to resize it, tap the minus to collapse it into a small button.
// The full SVG wordmark appears on the splash screen and in the title bar; the collapsed button uses its compact symbol.
// Everything is drawn with ImDrawList and read from ImGuiIO, so the only dependency is imgui.h.
//
// Minimal use:
//     static void General() { ui::BeginCard("Main"); ui::Toggle("Enabled", &enabled); ui::EndCard(); }
//     static const ui::Page pages[] = { { "General", ui::Glyph_Home, General }, { "Style", ui::Glyph_Palette, ui::StyleEditor } };
//     ui::Menu(pages, 2);          // every frame, between ImGui::NewFrame() and ImGui::Render()
#pragma once
#include "imgui.h"

namespace ui
{
    // ---- setup ------------------------------------------------------------------------------------------------

    // A font can be given in up to three files that are merged in order (for example Latin, Cyrillic and
    // a file with the rouble sign), which is how font CDNs usually split them.
    struct FontFiles
    {
        const void* data[3] = {};
        int size[3] = {};
    };

    struct Fonts
    {
        FontFiles body;                     // text. Empty falls back to the built-in ImGui font.
        FontFiles title;                    // page and card titles, the logo. Empty falls back to body.
        const ImWchar* ranges = nullptr;    // glyph ranges, null = Basic Latin + Latin-1
    };

    // Call once after ImGui::CreateContext(). The font data must stay alive as long as the context.
    void Init(const Fonts& fonts);

    // The fonts are baked for the current UI size. Before ImGui::NewFrame():
    //     if (ui::FontsDirty()) { io.Fonts->Clear(); /* your own fonts */ ui::AddFonts(); io.Fonts->Build(); /* recreate the font texture */ }
    bool FontsDirty();
    void AddFonts();

    // ---- style ------------------------------------------------------------------------------------------------

    struct Style
    {
        int theme = 0;                                      // 0 light, 1 dark
        int accent = 0;                                     // 0 blue-to-red gradient, 1..7 preset colour, -1 custom
        ImVec4 custom = ImVec4(0.05f, 0.30f, 0.83f, 1.0f);  // accent colour used when accent == -1
        float scale = 1.0f;                                 // size of everything, 0.8 .. 1.3
        float rounding = 16.0f;                             // panel corner radius, in UI units
    };
    Style& GetStyle();
    void StyleEditor();                     // ready-made palette (theme, accent, size, rounding) for a page

    // ---- menu -------------------------------------------------------------------------------------------------

    enum Glyph { Glyph_Home, Glyph_Aim, Glyph_Eye, Glyph_Ruble, Glyph_Doc, Glyph_Palette, Glyph_User, Glyph_Gear, Glyph_Info };

    struct Page
    {
        const char* title;
        Glyph icon;                         // shown in the dock
        void (*draw)();                     // calls widgets; only runs while the page is shown
    };

    void Menu(const Page* pages, int count);    // draws and handles the whole menu, up to 8 pages
    int GetPage();
    void SetPage(int index);
    bool IsOpen();
    void SetOpen(bool open);                // false collapses the menu into its small button
    void Splash();                          // plays the splash screen again
    void ResetLayout();                     // default position and size
    bool WantsInput();                      // true while the current touch belongs to the menu
    void Toast(const char* text);           // short message at the bottom of the panel

    // ---- widgets (inside Page::draw) --------------------------------------------------------------------------
    // Labels work like in ImGui: text after "##" is not shown but makes the id unique.

    enum ButtonStyle { Button_Default, Button_Accent, Button_Outline };
    enum Icon { Icon_Plus, Icon_Minus, Icon_Check, Icon_Close, Icon_Reset, Icon_Shift, Icon_Erase };

    void BeginCard(const char* title = nullptr);            // white card; the widgets up to EndCard() go inside
    void EndCard();
    void Header(const char* text);                          // small group title
    void Text(const char* text);                            // wrapped paragraph
    void Value(const char* label, const char* value);       // read-only row
    void Progress(const char* label, float fraction);
    void Separator();
    void Space(float units);
    void Columns(int count);                                // the next `count` widgets share one row

    bool Toggle(const char* label, bool* v);
    bool Checkbox(const char* label, bool* v);
    bool Radio(const char* label, int* v, int value);
    bool Slider(const char* label, float* v, float lo, float hi, const char* fmt = "%.0f");
    bool SliderInt(const char* label, int* v, int lo, int hi, const char* fmt = "%d");
    bool Range(const char* label, float* from, float* to, float lo, float hi, const char* fmt = "%.0f");
    bool Stepper(const char* label, int* v, int lo, int hi, int step = 1);
    bool Segmented(const char* label, int* index, const char* const* items, int count);
    bool Dropdown(const char* label, int* index, const char* const* items, int count);
    bool Chips(const char* label, unsigned* mask, const char* const* items, int count);     // multi-select, bit per item
    // Colour dots. With `colors2` a dot whose two colours differ is drawn as a gradient between them.
    bool Swatches(const char* label, int* index, const ImU32* colors, int count, const ImU32* colors2 = nullptr);
    bool Color(const char* label, float rgba[4], bool alpha = true);
    bool Input(const char* label, char* buf, int bufSize);  // opens the built-in keyboard (Latin letters and digits)
    bool Button(const char* label, ButtonStyle style = Button_Default);
    bool IconButton(const char* id, Icon icon, ButtonStyle style = Button_Default);
    bool HoldButton(const char* label, float seconds = 0.8f);   // fires after being held
    bool BeginFold(const char* label, bool openByDefault = false);  // collapsible group; call EndFold() if it returns true
    void EndFold();
}
