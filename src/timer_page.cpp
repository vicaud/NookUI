// Onglet Minuteur : règle graduée qu'on fait glisser, puis vue « en cours ».
#include "app.h"
#include "widgets.h"

#include <algorithm>
#include <cmath>
#include <cstdio>

#if defined(_WIN32)
#include <windows.h>
#endif

namespace
{
constexpr float kTickSpacing = 16.0f;  // distance entre deux minutes (Vibrance)
constexpr float kRulerInset = 56.0f;   // marge gauche/droite de la règle
constexpr float kMinMinutes = 1.0f;
constexpr float kMaxMinutes = 120.0f;
// Centre vertical de la rangée de boutons en mode « en cours ».
constexpr float kRowCentre = sizes::kTimerActiveSize.y - 14.0f - 20.0f;

// Couleur d'accent avec une transparence donnée (0..1).
std::string orange(float alpha)
{
    return colours::accent(std::clamp(alpha, 0.0f, 1.0f));
}

void build_dial(UiWindowContext& view)
{
    const float width = expanded_size().x;
    const float centre = width * 0.5f;
    const float half = centre - kRulerInset;
    const float value = app.dialValue;

    const int first = std::max(0, static_cast<int>(std::floor(value - half / kTickSpacing)));
    const int last = std::min(static_cast<int>(kMaxMinutes), static_cast<int>(std::ceil(value + half / kTickSpacing)));
    for (int minute = first; minute <= last; ++minute)
    {
        const float x = centre + (static_cast<float>(minute) - value) * kTickSpacing;
        const float distance = std::abs(x - centre) / half;
        if (distance > 1.0f) continue;
        // Les graduations s'effacent vers les bords, comme dans Vibrance.
        const float alpha = 1.0f - std::pow(distance, 2.4f);
        iblock(view, orange(alpha * 0.95f), 1.25f)
            .at(UiAlignment::eTopCenter).offset(x - centre, 86.5f).size(2.5f, 37.5f).layer(2);
        if (minute % 5 == 0 && minute > 0)
        {
            itext(view, std::to_string(minute), 14.0f, orange(alpha))
                .at(UiAlignment::eTopCenter).offset(x - centre, 66.5f).layer(2);
        }
    }

    // Repère central.
    if (app.iconPointer.valid())
    {
        const entt::entity pointer = view.ui.media(app.iconPointer, { 12.0f, 12.0f });
        view.ui.place(pointer).inside(app.island)
            .at(UiAlignment::eTopCenter).offset(0.0f, 133.0f).size(12.0f, 12.0f).layer(3);
        ui_tint_icon_media(view.ui.scene(), pointer, colours::accent());
    }
}

void build_timer_setup(UiWindowContext& view)
{
    build_dial(view);

    UiButtonOptions start = pill_button(colours::accent_soft(), colours::accent_soft_hover(), colours::accent());
    start.cornerRadius = 20.0f;
    start.fontSize = 17.0f;
    start.backgroundColor = colours::accent_dark();
    start.hoveredBackgroundColor = colours::accent_dark_hover();
    start.pressedBackgroundColor = colours::accent_dark_hover();
    start.onClick = [](const PointerInputEvent&) {
        app.timer.start(now_seconds());
        app.rebuildRequested = true;
    };
    add_button(view, tr("D\xC3\xA9marrer"), { 142.0f, 40.0f }, UiAlignment::eBottomLeft, { 21.0f, -16.0f }, std::move(start));

    // Durées favorites (réglables dans les réglages), entre le bouton et le temps.
    // Chaque bouton prend la largeur de son texte (sinon « 15 min » devenait
    // « 15 … »).
    float favouriteX = 180.0f;
    for (int i = 0; i < 3; ++i)
    {
        const int minutes = app.settings.favourites[static_cast<std::size_t>(i)];
        const bool current = static_cast<int>(app.timer.selected_seconds() / 60u) == minutes;
        UiButtonOptions favourite = pill_button(current ? colours::accent_soft() : colours::fg(0x14),
            current ? colours::accent_soft_hover() : colours::fg(0x24), current ? colours::accent() : colours::fg(0xCC));
        favourite.cornerRadius = 15.0f;
        favourite.fontSize = 13.0f;
        favourite.onClick = [minutes](const PointerInputEvent&) {
            app.timer.select_minutes(static_cast<std::uint32_t>(minutes));
            app.dialTarget = static_cast<float>(minutes);
            app.dialSnapping = true;
            app.rebuildRequested = true;
        };
        const std::string label = std::to_string(minutes) + " min";
        const float w = std::max(56.0f, std::ceil(ui_text_width(view.fontAtlas, label, 13.0f)) + 30.0f);
        add_button(view, label.c_str(), { w, 30.0f }, UiAlignment::eTopLeft,
            { favouriteX, 155.0f }, std::move(favourite));
        favouriteX += w + 6.0f;
    }

    app.shownLiveText = timer_display_text();
    // Grand temps à droite, sur la même ligne que le bouton (mesuré sur Vibrance).
    app.liveText = tighten_spaces(view, itext(view, app.shownLiveText, 52.0f, colours::accent())
        .at(UiAlignment::eTopRight).offset(-27.0f, 145.0f).layer(2), 5.0f).entity();
}

void build_timer_running(UiWindowContext& view)
{
    const CountdownTimerStatus status = app.timer.status();
    const bool finished = status == CountdownTimerStatus::eFinished;
    const bool paused = status == CountdownTimerStatus::ePaused;

    if (!finished)
    {
        icon_button(view, paused ? app.iconPlay : app.iconPause, false, true,
            UiAlignment::eBottomLeft, { 18.0f, -14.0f },
            [](const PointerInputEvent&) {
                app.timer.toggle_pause(now_seconds());
                app.rebuildRequested = true;
            },
            40.0f, 16.0f, colours::accent_soft(), colours::accent_soft_hover(), colours::accent());
    }
    icon_button(view, app.iconClose, false, true,
        UiAlignment::eBottomLeft, { finished ? 18.0f : 66.0f, -14.0f },
        [](const PointerInputEvent&) {
            app.timer.cancel();
            app.rebuildRequested = true;
        },
        40.0f, 14.0f, colours::fg(0x1F), colours::fg(0x33), colours::text());

    const char* label = finished ? tr("Termin\xC3\xA9") : (paused ? tr("En pause") : tr("Minuteur"));
    // Ancré par le haut des majuscules : « Minuteur » et « En pause » restent
    // exactement à la même hauteur, centrés sur les boutons.
    weight(view, itext(view, label, 16.0f, finished ? colours::red() : colours::accent())
        .at(UiAlignment::eTopLeft).offset(finished ? 74.0f : 122.0f, kRowCentre - 6.0f).layer(2), 600.0f);

    app.shownLiveText = timer_display_text();
    // Temps aligné sur le centre des boutons.
    app.liveText = tighten_spaces(view, itext(view, app.shownLiveText, 42.0f, finished ? colours::red() : colours::accent())
        .at(UiAlignment::eTopRight).offset(-24.0f, kRowCentre - 15.0f).layer(2), 4.0f).entity();
}
} // namespace

void build_timer(UiWindowContext& view)
{
    app.lastTimerStatus = app.timer.status();
    if (app.timer.active()) build_timer_running(view);
    else build_timer_setup(view);
}

void timer_dial_update(double dt)
{
    static bool wasDown = false;
    static float startX = 0.0f;
    static float startValue = 0.0f;
    static bool moved = false;

    const bool usable = app.tab == Tab::eTimer && app.mode == IslandMode::eExpanded &&
        !app.timer.active() && island_content_ready();
    if (!usable)
    {
        app.dialDragging = false;
        app.dialSnapping = false;
        app.dialValue = static_cast<float>(app.timer.selected_seconds()) / 60.0f;
        wasDown = false;
        return;
    }

#if defined(_WIN32)
    const bool down = (GetAsyncKeyState(VK_LBUTTON) & 0x8000) != 0;
    POINT cursor {};
    GetCursorPos(&cursor);
    const glm::vec2 origin = island_screen_origin();
    // En unités de mise en page (l'île ouverte peut être réduite ou agrandie).
    const float factor = std::max(app.settings.openScale * screen_factor(), 0.1f);
    const glm::vec2 local {
        (static_cast<float>(cursor.x) - origin.x) / app.scale / factor,
        (static_cast<float>(cursor.y) - origin.y) / app.scale / factor };
    const bool overRuler = local.x >= kRulerInset && local.x <= expanded_size().x - kRulerInset &&
        local.y >= 42.0f && local.y <= 116.0f;

    if (down && !wasDown && overRuler)
    {
        app.dialDragging = true;
        app.dialSnapping = false;
        startX = local.x;
        startValue = app.dialValue;
        moved = false;
    }
    else if (down && app.dialDragging)
    {
        const float dx = local.x - startX;
        if (std::abs(dx) > 3.0f) moved = true;
        if (moved)
        {
            app.dialValue = std::clamp(startValue - dx / kTickSpacing, kMinMinutes, kMaxMinutes);
            app.timer.select_minutes(static_cast<std::uint32_t>(std::lround(app.dialValue)));
            app.rebuildRequested = true;
        }
    }
    else if (!down && app.dialDragging)
    {
        app.dialDragging = false;
        float target = std::round(app.dialValue);
        if (!moved)
        {
            // Simple clic sur une graduation : on va jusqu'à elle.
            target = std::round(startValue + (startX - expanded_size().x * 0.5f) / kTickSpacing);
        }
        target = std::clamp(target, kMinMinutes, kMaxMinutes);
        app.dialTarget = target;
        app.dialSnapping = true;
        app.timer.select_minutes(static_cast<std::uint32_t>(target));
    }
    wasDown = down;
#endif

    if (app.dialSnapping)
    {
        const float k = 1.0f - std::exp(-static_cast<float>(dt) * 16.0f);
        app.dialValue += (app.dialTarget - app.dialValue) * k;
        if (std::abs(app.dialTarget - app.dialValue) < 0.01f)
        {
            app.dialValue = app.dialTarget;
            app.dialSnapping = false;
        }
        app.rebuildRequested = true;
    }
    else if (!app.dialDragging)
    {
        app.dialValue = static_cast<float>(app.timer.selected_seconds()) / 60.0f;
    }
}
