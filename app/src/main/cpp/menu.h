// Demo menu built with Gos UI. It shows every widget; none of the settings does anything.
#pragma once
#include "imgui.h"

namespace Menu
{
    // Optional picture drawn behind the menu, so it can be judged over something that looks like a game.
    void SetBackground(ImTextureID tex, int width, int height);

    // Call every frame between ImGui::NewFrame() and ImGui::Render().
    void Draw();
}
