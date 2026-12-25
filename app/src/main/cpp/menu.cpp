// Demo menu: six pages that together use every widget. Replace the page functions with your own.
// Nothing here does anything in a game; the "taxes" are only arithmetic on the values of the other pages.
#include "menu.h"
#include "ui/ui.h"
#include <math.h>
#include <stdio.h>

namespace
{
    struct State
    {
        // Главная
        bool enabled = true, notify = true, startSmall = false, remember = true;
        int mode = 1, profile = 0, slot = 3, side = 0;
        // Наведение
        float strength = 65, smoothing = 4.5f, distFrom = 40, distTo = 260, curve = 0.35f;
        int samples = 8;
        bool adaptive = true;
        // Обзор
        bool outline = true, glow = false;
        float outlineColor[4] = { 0.05f, 0.30f, 0.83f, 1.0f }, fillColor[4] = { 0.93f, 0.18f, 0.33f, 0.45f };
        unsigned layers = 0x0B;
        int textSize = 1;
        // Налоги
        bool selfEmployed = false;
        int fines = 0, paid = 0;
        // Документы
        char name[24] = "Player";
        int counter = 0;
        // Оформление
        int backdrop = 0;
    };
    State s;

    ImTextureID bgTex = 0;
    int bgW = 0, bgH = 0;

    // "12 350 ₽"
    const char* Roubles(int value, char* buf, int size)
    {
        if (value >= 1000)
            snprintf(buf, size, "%d %03d ₽", value / 1000, value % 1000);
        else
            snprintf(buf, size, "%d ₽", value);
        return buf;
    }

    void Home()
    {
        static const char* const modes[] = { "Выкл", "Авто", "Вручную" };
        static const char* const profiles[] = { "Обычный", "Легит", "Рейдж", "Свой" };
        ui::BeginCard("Здравствуйте!");
        ui::Text("Проведите пальцем по панели внизу, чтобы выбрать раздел. Меню двигается за заголовок, "
                 "размер меняется за правый нижний угол.");
        ui::EndCard();

        ui::BeginCard("Основное");
        ui::Toggle("Услуга активна", &s.enabled);
        ui::Toggle("Уведомления", &s.notify);
        ui::Segmented("Режим", &s.mode, modes, 3);
        ui::Dropdown("Профиль", &s.profile, profiles, 4);
        ui::Stepper("Слот", &s.slot, 1, 9);
        ui::EndCard();

        ui::BeginCard("Запуск");
        ui::Checkbox("Запускать свёрнутым", &s.startSmall);
        ui::Checkbox("Помнить положение", &s.remember);
        ui::Header("Рука");
        ui::Radio("Правая", &s.side, 0);
        ui::Radio("Левая", &s.side, 1);
        ui::EndCard();
    }

    void Aim()
    {
        ui::BeginCard("Параметры");
        ui::Slider("Сила", &s.strength, 0, 100, "%.0f%%");
        ui::Slider("Плавность", &s.smoothing, 1, 10, "%.1f");
        ui::SliderInt("Точек", &s.samples, 1, 16);
        ui::Range("Дистанция", &s.distFrom, &s.distTo, 0, 400, "%.0f м");
        ui::EndCard();

        ui::BeginCard();
        ui::Progress("Нагрузка", 0.5f + 0.4f * sinf((float)ImGui::GetTime() * 0.7f));
        if (ui::BeginFold("Дополнительно"))
        {
            ui::Slider("Кривая", &s.curve, 0, 1, "%.2f");
            ui::Toggle("Адаптивно", &s.adaptive);
            ui::EndFold();
        }
        ui::EndCard();
    }

    void Visuals()
    {
        static const char* const layers[] = { "Имена", "Здоровье", "Дистанция", "Значки", "Линии", "Рамки" };
        static const char* const sizes[] = { "Мелкий", "Средний", "Крупный" };
        ui::BeginCard("Подсветка");
        ui::Toggle("Обводка", &s.outline);
        ui::Color("Цвет обводки", s.outlineColor, false);
        ui::Toggle("Свечение", &s.glow);
        ui::Color("Цвет заливки", s.fillColor);
        ui::EndCard();

        ui::BeginCard("Надписи");
        ui::Chips("Слои", &s.layers, layers, 6);
        ui::Dropdown("Размер текста", &s.textSize, sizes, 3);
        ui::EndCard();
    }

    // The joke page: every setting of the other pages is "taxed".
    void Taxes()
    {
        const int rate = s.selfEmployed ? 4 : 13;
        int layers = 0;
        for (unsigned m = s.layers; m; m >>= 1)
            layers += (int)(m & 1u);
        const int aim = s.enabled ? (int)(s.strength * 10 * rate) : 0;
        const int esp = (s.outline ? 350 : 0) + (s.glow ? 350 : 0) + layers * 150;
        const int rage = s.profile == 2 ? 5000 : 0;
        const int total = aim + esp + rage + s.fines;
        const int due = total > s.paid ? total - s.paid : 0;
        char label[48], text[24];

        ui::BeginCard("Начисления");
        snprintf(label, sizeof(label), "Налог на аим, %d%%", rate);
        ui::Value(label, Roubles(aim, text, sizeof(text)));
        ui::Value("Госпошлина за обзор", Roubles(esp, text, sizeof(text)));
        ui::Value("Сбор за режим «Рейдж»", Roubles(rage, text, sizeof(text)));
        ui::Value("Штрафы", Roubles(s.fines, text, sizeof(text)));
        ui::Separator();
        ui::Value("К оплате", Roubles(due, text, sizeof(text)));
        ui::Value("Срок оплаты", due > 0 ? "вчера" : "—");
        ui::Progress("До блокировки счёта", due / 20000.0f);
        ui::EndCard();

        ui::BeginCard();
        ui::Checkbox("Я самозанятый, ставка 4%", &s.selfEmployed);
        if (ui::Button("Оплатить", ui::Button_Accent))
        {
            s.paid = total;
            ui::Toast(due > 0 ? "Оплачено. Чек уже в налоговой" : "Задолженности нет. Пока");
        }
        if (ui::Button("Подать жалобу", ui::Button_Outline))
            ui::Toast("Жалоба принята, ждите 30 дней");
        if (ui::HoldButton("Удерживайте, чтобы уклониться"))
        {
            s.fines += 5000;
            ui::Toast("Замечено. Штраф 5 000 ₽");
        }
        ui::EndCard();
    }

    void Documents()
    {
        ui::BeginCard("Профиль");
        ui::Input("Имя", s.name, sizeof(s.name));
        ui::Columns(2);
        if (ui::Button("Сохранить", ui::Button_Accent))
            ui::Toast("Профиль сохранён");
        if (ui::Button("Загрузить"))
            ui::Toast("Профиль загружен");
        if (ui::Button("Скопировать в буфер", ui::Button_Outline))
            ui::Toast("Скопировано");
        if (ui::HoldButton("Удерживайте для сброса"))
        {
            s = State();
            ui::Toast("Настройки сброшены");
        }
        ui::EndCard();

        ui::BeginCard("Быстрые действия");
        ui::Columns(4);
        if (ui::IconButton("add", ui::Icon_Plus))
            s.counter++;
        if (ui::IconButton("remove", ui::Icon_Minus))
            s.counter--;
        if (ui::IconButton("apply", ui::Icon_Check, ui::Button_Accent))
            ui::Toast("Заявление отправлено");
        if (ui::IconButton("clear", ui::Icon_Reset, ui::Button_Outline))
            s.counter = 0;
        char text[32];
        snprintf(text, sizeof(text), "%d", s.counter);
        ui::Value("Заявлений подано", text);
        ui::EndCard();
    }

    void Look()
    {
        static const char* const backdrops[] = { "Картинка", "Тёмный", "Светлый" };
        ui::StyleEditor();
        ui::BeginCard("Демо");
        ui::Segmented("Фон", &s.backdrop, backdrops, 3);
        if (ui::Button("Показать заставку"))
            ui::Splash();
        if (ui::Button("Вернуть положение и размер", ui::Button_Outline))
            ui::ResetLayout();
        char text[32];
        snprintf(text, sizeof(text), "%.1f мс", 1000.0f / (ImGui::GetIO().Framerate > 1 ? ImGui::GetIO().Framerate : 60.0f));
        ui::Value("Кадр", text);
        ui::Value("Dear ImGui", IMGUI_VERSION);
        ui::EndCard();
    }

    // Fills the screen behind the menu: the picture (cropped to cover) or a flat colour.
    void DrawBackdrop()
    {
        ImDrawList* dl = ImGui::GetBackgroundDrawList();
        const ImVec2 size = ImGui::GetIO().DisplaySize;
        if (s.backdrop == 0 && bgTex && bgW > 0 && bgH > 0)
        {
            const float screen = size.x / size.y, pic = (float)bgW / (float)bgH;
            ImVec2 uv0(0, 0), uv1(1, 1);
            if (pic > screen)
            {
                uv0.x = 0.5f - 0.5f * screen / pic;
                uv1.x = 0.5f + 0.5f * screen / pic;
            }
            else
            {
                uv0.y = 0.5f - 0.5f * pic / screen;
                uv1.y = 0.5f + 0.5f * pic / screen;
            }
            dl->AddImage(bgTex, ImVec2(0, 0), size, uv0, uv1);
        }
        else
            dl->AddRectFilled(ImVec2(0, 0), size, s.backdrop == 2 ? IM_COL32(214, 220, 230, 255) : IM_COL32(0, 0, 0, 255));
    }
}

void Menu::SetBackground(ImTextureID tex, int width, int height)
{
    bgTex = tex;
    bgW = width;
    bgH = height;
}

void Menu::Draw()
{
    static const ui::Page pages[] = {
        { "Главная", ui::Glyph_Home, Home }, { "Наведение", ui::Glyph_Aim, Aim }, { "Обзор", ui::Glyph_Eye, Visuals },
        { "Налоги", ui::Glyph_Ruble, Taxes }, { "Документы", ui::Glyph_Doc, Documents }, { "Оформление", ui::Glyph_Palette, Look },
    };
    DrawBackdrop();
    ui::Menu(pages, IM_ARRAYSIZE(pages));
}
