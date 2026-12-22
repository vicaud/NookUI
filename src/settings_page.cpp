// Réglages : une page d'accueil et quatre sous-pages (Apparence,
// Comportement, Minuteur, Lecteur), comme les Réglages de l'iPhone. Chaque
// changement est appliqué et enregistré immédiatement.
#include "app.h"
#include "widgets.h"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <functional>
#include <string>
#include <vector>

#if defined(_WIN32)
#include <windows.h>
#elif defined(__linux__)
#include "linux_compat.h"
#endif

namespace
{
constexpr float kFirstRow = 50.0f;   // haut de la première ligne
constexpr float kRowHeight = 38.0f;
constexpr float kSideInset = 29.0f;  // mêmes marges que le lecteur
constexpr float kBottomPad = 14.0f;

enum Page { eHome = 0, eAppearance, eBehaviour, eTimerPage, ePlayer, eDisplay, ePlacement, eAlerts, eOpenSize };

int page_rows(int page)
{
    switch (page)
    {
    case eAppearance:
#if defined(_WIN32) || defined(__linux__)
        return app.settings.liquidGlass && app.composition ? 14 : 6;
#else
        return app.settings.liquidGlass && app.composition ? 7 : 6;
#endif
    case eDisplay: return app.settings.displayMode == 2 ? 4 : 3;
    case ePlacement: return 8;
    case eAlerts: return app.settings.autoStandby ? 8 : 7;
    case eOpenSize: return 8;
    case eBehaviour: return 8;
    case eTimerPage: return 4;
    case ePlayer: return 5;
    default: return 10; // + crédits
    }
}

// Défilement : au plus kVisibleRows lignes affichées, les autres sont
// rangées hors de la fenêtre (invisibles) et la molette fait défiler.
constexpr int kVisibleRows = 9;
int scrollRow = 0;
std::function<void(const ScrollInputEvent&)> pendingScroll;

int max_scroll() { return std::max(0, page_rows(app.settingsPage) - kVisibleRows); }

// Haut de la ligne « index » une fois défilée (très loin hors écran si cachée).
float row_top(int index)
{
    const int shown = index - scrollRow;
    if (shown < 0 || shown >= kVisibleRows) return -100000.0f;
    return kFirstRow + kRowHeight * static_cast<float>(shown);
}

float row_centre(int index)
{
    return row_top(index) + kRowHeight * 0.5f;
}

float width()
{
    return expanded_size().x;
}

// Redessin après un changement (après l'animation de l'interrupteur).
void redraw_soon(double delay = 0.25)
{
    app.rebuildAt = now_seconds() + delay;
}

void save_and_redraw()
{
    settings_save();
    redraw_soon();
}

void go_to(int page)
{
    app.settingsPage = page;
    scrollRow = 0;
    app.rebuildRequested = true;
}

void separator(UiWindowContext& view, int index)
{
    if (index <= 0) return;
    iblock(view, colours::fg(0x14), 0.0f).at(UiAlignment::eTopLeft)
        .offset(kSideInset, row_top(index))
        .size(width() - kSideInset * 2.0f, 1.0f).layer(2);
}

void row_label(UiWindowContext& view, int index, const std::string& frenchLabel, bool enabled = true,
    const std::string& frenchNote = {})
{
    const std::string label = tr(frenchLabel.c_str());
    const std::string note = frenchNote.empty() ? std::string() : std::string(tr(frenchNote.c_str()));
    separator(view, index);
    const float centre = row_centre(index);
    weight(view, itext(view, label, 15.0f, enabled ? colours::fg(0xEB) : colours::fg(0x66))
        .at(UiAlignment::eTopLeft).offset(kSideInset, centre - 9.0f).layer(2), 500.0f);
    if (!note.empty())
    {
        const float labelWidth = ui_text_width(view.fontAtlas, label, 15.0f);
        itext(view, note, 13.0f, colours::secondary())
            .at(UiAlignment::eTopLeft).offset(kSideInset + labelWidth + 8.0f, centre - 7.5f).layer(2);
    }
}

// Libellé sur deux lignes : nom + petite remarque grise en dessous.
void stacked_label(UiWindowContext& view, int index, const std::string& frenchLabel, const std::string& frenchNote)
{
    const float centre = row_centre(index);
    weight(view, itext(view, tr(frenchLabel.c_str()), 15.0f, colours::fg(0xEB))
        .at(UiAlignment::eTopLeft).offset(kSideInset, centre - 16.0f).layer(2), 500.0f);
    itext(view, tr(frenchNote.c_str()), 11.0f, colours::secondary())
        .at(UiAlignment::eTopLeft).offset(kSideInset, centre + 2.0f).layer(2);
}

// Bouton texte sans fond (chevrons, retour...).
void text_button(UiWindowContext& view, const std::string& label, glm::vec2 size, UiAlignment alignment,
    glm::vec2 offset, std::function<void()> onClick, std::string_view colour = {}, float fontSize = 15.0f,
    std::string_view fill = "#00000000")
{
    UiButtonOptions options = pill_button(fill, colours::fg(0x1A), colour.empty() ? colours::text() : std::string(colour));
    const std::string translated = tr(label.c_str());
    // Le bouton s'élargit si la traduction est plus longue.
    size.x = std::max(size.x, ui_text_width(view.fontAtlas, translated, fontSize) + 24.0f);
    options.cornerRadius = std::min(size.y * 0.5f, 10.0f);
    options.fontSize = fontSize;
    options.onClick = [onClick = std::move(onClick)](const PointerInputEvent&) { if (onClick) onClick(); };
    const UiControlHandle button = ui_create_text_button(view.ui, view.fontAtlas, translated.c_str(), size, 2, 0, std::move(options));
    view.ui.place(button.root).inside(app.island).at(alignment).offset(offset).size(size).layer(2);
    if (button.label != entt::null) weight(view, view.ui.place(button.label), 500.0f);
}

// Flèche ‹ ou › dessinée (le glyphe texte manquait dans la police).
void chevron_button(UiWindowContext& view, bool left, glm::vec2 offset, std::function<void()> onClick)
{
    icon_button(view, left ? app.iconChevronLeft : app.iconChevronRight, false, true, UiAlignment::eTopRight, offset,
        [onClick = std::move(onClick)](const PointerInputEvent&) { if (onClick) onClick(); },
        28.0f, 13.0f, "#00000000", colours::fg(0x1A));
}

// ------------------------------------------------------------ contrôles ---
void switch_control(UiWindowContext& view, int index, bool checked, bool enabled, std::function<void(bool)> onChanged)
{
    UiSwitchOptions options {};
    options.checked = checked;
    options.enabled = enabled;
    options.minimumWidthRatio = 1.65f; // 46 x 28, proportions iOS
    options.knobInset = 2.5f;
    options.knobWidthRatio = 1.0f;     // pastille ronde
    options.animationDurationSeconds = 0.2f;
    options.offColor = colours::fg(0x29);
    options.offHoveredColor = colours::fg(0x33);
    options.offPressedColor = colours::fg(0x3D);
    options.offOutlineColor = "#00000000";
    options.onColor = colours::accent();
    options.onHoveredColor = colours::accent(0.88f);
    options.onPressedColor = colours::accent(0.78f);
    options.onOutlineColor = "#00000000";
    options.knobColor = "#FFFFFFFF";
    options.trackOutlineWidth = 0.0f;
    options.onChanged = [onChanged = std::move(onChanged)](bool value, const PointerInputEvent&) {
        if (onChanged) onChanged(value);
        settings_save();
    };
    const glm::vec2 size { 46.0f, 28.0f };
    ui_create_switch(view.ui, app.island, UiAlignment::eTopRight,
        { -kSideInset, row_centre(index) - size.y * 0.5f }, size, 2, 0, std::move(options));
}

void switch_row(UiWindowContext& view, int index, const std::string& label, bool checked,
    std::function<void(bool)> onChanged, bool enabled = true, const std::string& note = {})
{
    row_label(view, index, label, enabled, note);
    switch_control(view, index, checked, enabled, std::move(onChanged));
}

// Choix parmi quelques options, en « pastilles » côte à côte.
void segmented_row(UiWindowContext& view, int index, const std::string& label,
    const std::vector<std::string>& frenchOptions, int selected, std::function<void(int)> onSelect, bool enabled = true)
{
    row_label(view, index, label, enabled);
    const float height = 26.0f;
    const float pad = 2.0f;
    std::vector<std::string> options;
    for (const std::string& option : frenchOptions) options.push_back(tr(option.c_str()));
    std::vector<float> widths;
    float total = pad;
    for (const std::string& option : options)
    {
        widths.push_back(std::max(std::ceil(ui_text_width(view.fontAtlas, option, 13.0f)) + 30.0f, 34.0f));
        total += widths.back() + pad;
    }
    const float centre = row_centre(index);
    // Fond commun.
    iblock(view, colours::fg(0x14), (height + pad * 2.0f) * 0.5f).at(UiAlignment::eTopRight)
        .offset(-kSideInset, centre - height * 0.5f - pad).size(total, height + pad * 2.0f).layer(2);
    float right = kSideInset + pad;
    for (int i = static_cast<int>(options.size()) - 1; i >= 0; --i)
    {
        const bool on = i == selected;
        UiButtonOptions button = pill_button(on ? (app.settings.lightTheme ? std::string("#FFFFFFFF") : colours::fg(0x33)) : std::string("#00000000"),
            on ? (app.settings.lightTheme ? std::string("#FFFFFFFF") : colours::fg(0x3D)) : colours::fg(0x14),
            on ? colours::text() : colours::fg(0xB3));
        button.cornerRadius = height * 0.5f;
        button.fontSize = 13.0f;
        button.enabled = enabled;
        button.disabledBackgroundColor = on ? colours::fg(0x1A) : std::string("#00000000");
        button.disabledOutlineColor = "#00000000";
        const int value = i;
        button.onClick = [onSelect, value](const PointerInputEvent&) { if (onSelect) onSelect(value); };
        const glm::vec2 size { widths[static_cast<std::size_t>(i)], height };
        const UiControlHandle handle = ui_create_text_button(view.ui, view.fontAtlas, options[static_cast<std::size_t>(i)].c_str(),
            size, 3, 0, std::move(button));
        view.ui.place(handle.root).inside(app.island).at(UiAlignment::eTopRight)
            .offset(-right, centre - height * 0.5f).size(size).layer(3);
        if (handle.label != entt::null) weight(view, view.ui.place(handle.label), on ? 600.0f : 450.0f);
        right += size.x + pad;
    }
}

// Curseur libre (0..1 affiché), appliqué en direct.
void slider_row(UiWindowContext& view, int index, const std::string& label, float value, float minValue,
    float maxValue, std::function<void(float)> onChange, bool enabled = true)
{
    row_label(view, index, label, enabled);
    UiSliderOptions options {};
    options.value = value;
    options.minValue = minValue;
    options.maxValue = maxValue;
    options.enabled = enabled;
    options.thumbDiameter = 20.0f;
    options.trackColor = colours::fg(0x29);
    options.fillColor = colours::accent();
    options.thumbColor = "#FFFFFFFF";
    options.outlineColor = "#00000000";
    options.thumbOutlineColor = "#00000026";
    options.outlineWidth = 0.0f;
    options.smoothScrubbing = true;
    options.onChanged = [onChange](const SliderInputEvent& event) { if (onChange) onChange(event.value); };
    options.onCommitted = [onChange](const SliderInputEvent& event) {
        if (onChange) onChange(event.value);
        settings_save();
    };
    const glm::vec2 size { 190.0f, 6.0f };
    ui_create_slider(view.ui, app.island, UiAlignment::eTopRight,
        { -kSideInset - 8.0f, row_centre(index) - size.y * 0.5f }, size, 3, 0, std::move(options));
}

// Curseur avec un repère à la valeur par défaut : relâché tout près, il s'y
// cale de lui-même. onChange reçoit la valeur pendant le geste.
void default_slider_row(UiWindowContext& view, int index, const std::string& label, float value, float minValue,
    float maxValue, float defaultValue, std::function<void(float)> onChange, bool enabled = true)
{
    row_label(view, index, label, enabled);
    const glm::vec2 size { 190.0f, 6.0f };
    const float thumb = 20.0f;
    const float right = kSideInset + 8.0f;
    // Repère : un petit trait sous le curseur.
    const float norm = (defaultValue - minValue) / (maxValue - minValue);
    const float tickX = ui_slider_thumb_position(size.x, thumb, norm);
    // (sous la piste, hors de la pastille, pour rester visible)
    iblock(view, enabled ? colours::fg(0xA6) : colours::fg(0x33), 1.0f).at(UiAlignment::eTopRight)
        .offset(-(right + size.x - tickX - 1.0f), row_centre(index) + 11.0f).size(2.0f, 6.0f).layer(4);

    UiSliderOptions options {};
    options.value = value;
    options.minValue = minValue;
    options.maxValue = maxValue;
    options.enabled = enabled;
    options.thumbDiameter = thumb;
    options.trackColor = colours::fg(0x29);
    options.fillColor = colours::accent();
    options.thumbColor = "#FFFFFFFF";
    options.outlineColor = "#00000000";
    options.thumbOutlineColor = "#00000026";
    options.outlineWidth = 0.0f;
    options.smoothScrubbing = true;
    options.onChanged = [onChange](const SliderInputEvent& event) { if (onChange) onChange(event.value); };
    const float snap = (maxValue - minValue) * 0.05f;
    options.onCommitted = [onChange, defaultValue, snap](const SliderInputEvent& event) {
        float v = event.value;
        if (std::abs(v - defaultValue) <= snap)
        {
            v = defaultValue;
            app.rebuildRequested = true; // replace le curseur sur le repère
        }
        if (onChange) onChange(v);
        settings_save();
    };
    ui_create_slider(view.ui, app.island, UiAlignment::eTopRight,
        { -right, row_centre(index) - size.y * 0.5f }, size, 3, 0, std::move(options));
}

// Aperçu du placement : le haut de l'écran à mi-échelle, avec la pilule telle
// qu'elle sera (et sa place par défaut en pointillé léger).
constexpr float kPreviewScale = 0.5f;
constexpr float kPreviewHeight = kRowHeight * 2.0f - 10.0f;

glm::vec4 preview_pill_rect()
{
    const Settings& s = app.settings;
    const float boxWidth = width() - kSideInset * 2.0f;
    const float w = compact_width() * kPreviewScale;
    const float h = compact_height() * kPreviewScale;
    float x = boxWidth * 0.5f - w * 0.5f + s.offsetX * kPreviewScale;
    x = std::clamp(x, 4.0f, boxWidth - w - 4.0f);
    const float y = (s.dock ? 0.0f : s.topGap) * kPreviewScale;
    return { x, y, w, h };
}

void preview_row(UiWindowContext& view, int index)
{
    separator(view, index);
    const float top = row_top(index) + 5.0f;
    const float boxWidth = width() - kSideInset * 2.0f;
    // L'écran : fond clair façon bureau, coins arrondis en bas seulement visibles.
    const entt::entity screen = iblock(view, app.settings.lightTheme ? "#C9D3E0FF" : "#3A4B63FF", 10.0f)
        .at(UiAlignment::eTopLeft).offset(kSideInset, top).size(boxWidth, kPreviewHeight).layer(2).entity();
    if (ShapeStyleComponent* style = view.ui.registry().try_get<ShapeStyleComponent>(screen))
    {
        style->set_gradient(app.settings.lightTheme ? glm::vec4(0.84f, 0.88f, 0.94f, 1.0f) : glm::vec4(0.27f, 0.36f, 0.50f, 1.0f),
            app.settings.lightTheme ? glm::vec4(0.70f, 0.78f, 0.88f, 1.0f) : glm::vec4(0.16f, 0.20f, 0.30f, 1.0f),
            { 0.5f, 0.0f }, { 0.5f, 1.0f });
    }
    // Place par défaut : contour discret.
    const float dw = static_cast<float>(media_active() || activity_running() ? sizes::kCompactActiveWidth : sizes::kCompactWidth) * kPreviewScale;
    const float dh = static_cast<float>(sizes::kCompactHeight) * kPreviewScale;
    const entt::entity ghost = iblock(view, "#00000000", dh * 0.5f).at(UiAlignment::eTopLeft)
        .offset(kSideInset + boxWidth * 0.5f - dw * 0.5f, top + 15.0f * kPreviewScale).size(dw, dh).layer(3).entity();
    if (ShapeStyleComponent* style = view.ui.registry().try_get<ShapeStyleComponent>(ghost))
    {
        style->outlineColor = glm::vec4(1.0f, 1.0f, 1.0f, 0.45f);
        style->outlineWidth = scaled_scalar(1.0f, view.ui.scale());
    }
    // La pilule.
    const glm::vec4 r = preview_pill_rect();
    app.previewPill = iblock(view, "#000000FF", r.w * 0.5f).at(UiAlignment::eTopLeft)
        .offset(kSideInset + r.x, top + r.y).size(r.z, r.w).layer(4).entity();
    if (ShapeComponent* shape = view.ui.registry().try_get<ShapeComponent>(app.previewPill))
    {
        (void)shape;
    }
}

// Met l'aperçu à jour pendant le glissement d'un curseur (sans tout redessiner).
void preview_refresh()
{
    if (!app.scene || app.previewPill == entt::null) return;
    entt::registry& registry = app.scene->registry();
    if (!registry.valid(app.previewPill)) return;
    const glm::vec4 r = preview_pill_rect();
    const float top = row_top(1) + 5.0f;
    if (Layout2DComponent* layout = registry.try_get<Layout2DComponent>(app.previewPill))
    {
        layout->offset = scaled_offset(kSideInset + r.x, top + r.y, app.layoutScale);
        layout->size = scaled_size(r.z, r.w, app.layoutScale);
    }
    if (ShapeComponent* shape = registry.try_get<ShapeComponent>(app.previewPill))
    {
        shape->size = scaled_size(r.z, r.w, app.layoutScale);
        shape->set_corner_radius(scaled_scalar(r.w * 0.5f, app.layoutScale));
    }
    app.scene->mark_dirty(app.previewPill);
}

void page_title(UiWindowContext& view, const std::string& title);

// Aperçu de l'île ouverte sur l'écran de l'utilisateur, à l'échelle exacte
// (proportions de son moniteur, barre des tâches, île du lecteur).
entt::entity openPreviewIsland = entt::null;
glm::vec4 openPreviewScreen { 0.0f };  // x, y, largeur, hauteur de l'écran miniature

glm::vec4 open_preview_rect()
{
    const Settings& s = app.settings;
    const float k = openPreviewScreen.z / std::max(app.monitorSize.x, 1.0f);
    const glm::vec2 island = sizes::kMediaSize * s.openScale * screen_factor() * k;
    const float top = (s.dock ? 0.0f : s.topGap) * k;
    const float x = openPreviewScreen.x + openPreviewScreen.z * 0.5f - island.x * 0.5f + s.offsetX * k;
    return { x, openPreviewScreen.y + top, island.x, island.y };
}

void open_preview(UiWindowContext& view, int firstRow, int rows)
{
    const float areaTop = row_top(firstRow) + 6.0f;
    const float areaH = kRowHeight * static_cast<float>(rows) - 12.0f;
    const float maxW = width() - kSideInset * 2.0f;
    const float aspect = app.monitorSize.x / std::max(app.monitorSize.y, 1.0f);
    float h = areaH;
    float w = h * aspect;
    if (w > maxW) { w = maxW; h = w / aspect; }
    openPreviewScreen = { (width() - w) * 0.5f, areaTop + (areaH - h) * 0.5f, w, h };
    // L'écran : cadre fin, fond d'écran en dégradé, barre des tâches.
    const entt::entity frame = iblock(view, "#2C2C2EFF", 7.0f).at(UiAlignment::eTopLeft)
        .offset(openPreviewScreen.x - 3.0f, openPreviewScreen.y - 3.0f).size(w + 6.0f, h + 6.0f).layer(2).entity();
    (void)frame;
    const entt::entity screen = iblock(view, "#3A4B63FF", 4.0f).at(UiAlignment::eTopLeft)
        .offset(openPreviewScreen.x, openPreviewScreen.y).size(w, h).layer(2).entity();
    if (ShapeStyleComponent* style = view.ui.registry().try_get<ShapeStyleComponent>(screen))
    {
        style->set_gradient({ 0.36f, 0.50f, 0.72f, 1.0f }, { 0.86f, 0.62f, 0.52f, 1.0f }, { 0.2f, 0.0f }, { 0.8f, 1.0f });
    }
    const float bar = std::max(3.0f, h * 0.045f);
    iblock(view, "#1C1C1EE6", 0.0f).at(UiAlignment::eTopLeft).offset(openPreviewScreen.x, openPreviewScreen.y + h - bar)
        .size(w, bar).layer(3);
    // L'île ouverte (vue Lecteur), à l'échelle.
    const glm::vec4 r = open_preview_rect();
    openPreviewIsland = iblock(view, "#000000F2", std::max(r.w * 0.16f, 2.0f)).at(UiAlignment::eTopLeft)
        .offset(r.x, r.y).size(r.z, r.w).layer(4).entity();
    // Dimensions réelles.
    const glm::vec2 real = sizes::kMediaSize * app.settings.openScale * screen_factor();
    itext(view, std::to_string(static_cast<int>(std::lround(real.x))) + " \xC3\x97 " +
        std::to_string(static_cast<int>(std::lround(real.y))) + " px", 11.5f, colours::secondary())
        .at(UiAlignment::eTopRight).offset(-kSideInset, row_centre(0) - 8.0f).layer(2);
}

void open_preview_refresh()
{
    if (!app.scene || openPreviewIsland == entt::null) return;
    entt::registry& registry = app.scene->registry();
    if (!registry.valid(openPreviewIsland)) return;
    const glm::vec4 r = open_preview_rect();
    if (Layout2DComponent* layout = registry.try_get<Layout2DComponent>(openPreviewIsland))
    {
        layout->offset = scaled_offset(r.x, r.y, app.layoutScale);
        layout->size = scaled_size(r.z, r.w, app.layoutScale);
    }
    if (ShapeComponent* shape = registry.try_get<ShapeComponent>(openPreviewIsland))
    {
        shape->size = scaled_size(r.z, r.w, app.layoutScale);
        shape->set_corner_radius(scaled_scalar(std::max(r.w * 0.16f, 2.0f), app.layoutScale));
    }
    app.scene->mark_dirty();
}

void build_open_size(UiWindowContext& view)
{
    page_title(view, "\xC3\x8Ele ouverte");
    open_preview(view, 1, 5);
    default_slider_row(view, 6, "Taille", app.settings.openScale, 0.75f, 1.25f, 1.0f, [](float value) {
        app.settings.openScale = value;
        open_preview_refresh();
    });
    switch_row(view, 7, "Adapter \xC3\xA0 l'\xC3\xA9" "cran", app.settings.fitScreen, [](bool v) {
        app.settings.fitScreen = v;
        save_and_redraw();
        island_request_reposition();
        app.rebuildRequested = true;
    }, true, "r\xC3\xA9" "duit sur les petits \xC3\xA9" "crans");
}

// Pastilles de couleur d'accent.
void accent_row(UiWindowContext& view, int index)
{
    row_label(view, index, "Couleur d'accent");
    const float centre = row_centre(index);
    const float dot = 22.0f;
    const float gap = 10.0f;
    float right = kSideInset + 3.0f;
    for (int i = colours::accent_count() - 1; i >= 0; --i)
    {
        const int saved = app.settings.accent;
        app.settings.accent = i;
        const std::string colour = colours::accent();
        app.settings.accent = saved;
        const bool selected = i == saved;
        if (selected)
        {
            // Anneau autour de la couleur choisie.
            const entt::entity ring = iblock(view, "#00000000", (dot + 8.0f) * 0.5f).at(UiAlignment::eTopRight)
                .offset(-(right - 4.0f), centre - dot * 0.5f - 4.0f).size(dot + 8.0f, dot + 8.0f).layer(2).entity();
            if (ShapeStyleComponent* style = view.ui.registry().try_get<ShapeStyleComponent>(ring))
            {
                style->outlineColor = glm::vec4(colours::accent_rgb(), 1.0f);
                style->outlineWidth = scaled_scalar(2.0f, view.ui.scale());
            }
        }
        UiButtonOptions button = pill_button(colour, colour, colours::text());
        button.cornerRadius = dot * 0.5f;
        const int value = i;
        button.onClick = [value](const PointerInputEvent&) {
            app.settings.accent = value;
            save_and_redraw();
            app.rebuildRequested = true;
        };
        const UiControlHandle handle = ui_create_text_button(view.ui, view.fontAtlas, "", { dot, dot }, 3, 0, std::move(button));
        view.ui.place(handle.root).inside(app.island).at(UiAlignment::eTopRight)
            .offset(-right, centre - dot * 0.5f).size(dot, dot).layer(3);
        right += dot + gap;
    }
}

// Petit sélecteur « ‹ valeur › » (son du minuteur).
void sound_row(UiWindowContext& view, int index)
{
    row_label(view, index, "Son de fin");
    const float centre = row_centre(index);
    const int count = timer_sound_count();
    const auto step = [count](int delta) {
        return [count, delta]() {
            app.settings.timerSound = (app.settings.timerSound + delta + count) % count;
            timer_sound_play(app.settings.timerSound);
            settings_save();
            app.rebuildRequested = true;
        };
    };
    // Écouter.
    icon_button(view, app.iconPlay, false, app.settings.timerSound != 0, UiAlignment::eTopRight,
        { -kSideInset, centre - 14.0f }, [](const PointerInputEvent&) { timer_sound_play(app.settings.timerSound); },
        28.0f, 11.0f, colours::fg(0x1A), colours::fg(0x29));
    chevron_button(view, false, { -kSideInset - 36.0f, centre - 14.0f }, step(1));
    itext(view, timer_sound_name(app.settings.timerSound), 14.0f, colours::text())
        .at(UiAlignment::eTopRight).offset(-kSideInset - 70.0f, centre - 8.5f).layer(2);
    float nameWidth = 0.0f;
    for (int i = 0; i < count; ++i) nameWidth = std::max(nameWidth, ui_text_width(view.fontAtlas, timer_sound_name(i), 14.0f));
    chevron_button(view, true, { -kSideInset - 76.0f - nameWidth, centre - 14.0f }, step(-1));
}

// Trois durées favorites, chacune réglable avec − et +.
void favourites_row(UiWindowContext& view, int index)
{
    row_label(view, index, "Favoris");
    const float centre = row_centre(index);
    float right = kSideInset;
    for (int f = 2; f >= 0; --f)
    {
        const auto change = [f](int direction) {
            return [f, direction]() {
                int& minutes = app.settings.favourites[static_cast<std::size_t>(f)];
                const int stepSize = (direction > 0 ? minutes >= 10 : minutes > 10) ? 5 : 1;
                minutes = std::clamp(minutes + direction * stepSize, 1, 120);
                settings_save();
                app.rebuildRequested = true;
            };
        };
        text_button(view, "+", { 24.0f, 24.0f }, UiAlignment::eTopRight, { -right, centre - 12.0f }, change(1),
            {}, 16.0f, colours::fg(0x14));
        right += 24.0f;
        const std::string value = std::to_string(app.settings.favourites[static_cast<std::size_t>(f)]);
        const float valueWidth = 30.0f;
        itext(view, value, 14.0f, colours::text())
            .at(UiAlignment::eTopRight)
            .offset(-(right + (valueWidth - ui_text_width(view.fontAtlas, value, 14.0f)) * 0.5f), centre - 8.5f).layer(2);
        right += valueWidth;
        text_button(view, "\xE2\x88\x92", { 24.0f, 24.0f }, UiAlignment::eTopRight, { -right, centre - 12.0f }, change(-1),
            {}, 16.0f, colours::fg(0x14));
        right += 24.0f + 12.0f;
    }
}

// Langue de l'interface, en tête des réglages : « ‹ Français › ».
void language_row(UiWindowContext& view, int index)
{
    row_label(view, index, "Langue");
    const float centre = row_centre(index);
    const int count = language_count();
    const auto step = [count](int delta) {
        return [count, delta]() {
            app.settings.language = (app.settings.language + delta + count) % count;
            settings_save();
            app.rebuildRequested = true;
        };
    };
    chevron_button(view, false, { -kSideInset + 4.0f, centre - 14.0f }, step(1));
    float widest = 0.0f;
    for (int i = 0; i < count; ++i) widest = std::max(widest, ui_text_width(view.fontAtlas, language_name(i), 14.0f));
    const std::string name = language_name(app.settings.language);
    const float nameWidth = ui_text_width(view.fontAtlas, name, 14.0f);
    weight(view, itext(view, name, 14.0f, colours::text()).at(UiAlignment::eTopRight)
        .offset(-kSideInset - 26.0f - (widest - nameWidth) * 0.5f, centre - 8.5f).layer(2), 600.0f);
    chevron_button(view, true, { -kSideInset - 34.0f - widest, centre - 14.0f }, step(-1));
}

// Ligne de la page d'accueil, qui ouvre une sous-page.
void page_link(UiWindowContext& view, int index, const std::string& label, const std::string& summary, int page)
{
    separator(view, index);
    const float centre = row_centre(index);
    UiButtonOptions button = pill_button("#00000000", colours::fg(0x0F), colours::text());
    button.cornerRadius = 10.0f;
    button.onClick = [page](const PointerInputEvent&) { go_to(page); };
    const glm::vec2 size { width() - kSideInset * 2.0f + 16.0f, kRowHeight - 4.0f };
    const UiControlHandle handle = ui_create_text_button(view.ui, view.fontAtlas, "", size, 2, 0, std::move(button));
    view.ui.place(handle.root).inside(app.island).at(UiAlignment::eTopLeft)
        .offset(kSideInset - 8.0f, centre - size.y * 0.5f).size(size).layer(2);
    // Les textes laissent passer les clics jusqu'à la ligne.
    const entt::entity title = weight(view, itext(view, tr(label.c_str()), 15.0f, colours::fg(0xEB))
        .at(UiAlignment::eTopLeft).offset(kSideInset, centre - 9.0f).layer(3), 500.0f).entity();
    const entt::entity detail = itext(view, summary + "   \xE2\x80\xBA", 14.0f, colours::secondary())
        .at(UiAlignment::eTopRight).offset(-kSideInset, centre - 8.5f).layer(3).entity();
    view.ui.registry().emplace_or_replace<InputTransparent2DComponent>(title);
    view.ui.registry().emplace_or_replace<InputTransparent2DComponent>(detail);
}

// Titre d'une sous-page, avec retour vers l'accueil.
void page_title(UiWindowContext& view, const std::string& title)
{
    const float centre = row_centre(0);
    text_button(view, std::string("\xE2\x80\xB9  ") + tr("R\xC3\xA9glages"), { 104.0f, 28.0f }, UiAlignment::eTopLeft,
        { kSideInset - 10.0f, centre - 14.0f }, []() { go_to(eHome); }, colours::accent());
    weight(view, itext(view, tr(title.c_str()), 15.0f, colours::text())
        .at(UiAlignment::eTopCenter).offset(0.0f, centre - 9.0f).layer(2), 600.0f);
}

std::string on_off(bool value)
{
    return value ? "Activ\xC3\xA9" : "D\xC3\xA9sactiv\xC3\xA9";
}

// ---------------------------------------------------------------- pages ---
void build_home(UiWindowContext& view)
{
    const Settings& s = app.settings;
    const char* accents[] = { "Orange", "Bleu", "Vert", "Rose", "Violet", "Jaune" };
    const char* modes[] = { "Classique", "Compact", "Veille" };
    language_row(view, 0);
    page_link(view, 1, "Apparence", std::string(tr(s.lightTheme ? "Clair" : "Sombre")) + ", " +
        tr(accents[std::clamp(s.accent, 0, 5)]) + (s.glass && app.composition ? (s.liquidGlass ? ", Liquid" : ", Acrylic") : ""), eAppearance);
    page_link(view, 2, "Affichage", std::string(tr(modes[std::clamp(s.displayMode, 0, 2)])) +
        (s.dock ? std::string(", ") + tr("Dock") : std::string()), eDisplay);
    page_link(view, 3, "Position et taille", std::string(tr("Taille")) + " " +
        std::to_string(static_cast<int>(std::lround(s.pillScale * 100.0f))) + " %", ePlacement);
    page_link(view, 4, "\xC3\x8Ele ouverte", std::string(tr("Taille")) + " " +
        std::to_string(static_cast<int>(std::lround(s.openScale * 100.0f))) + " %", eOpenSize);
    page_link(view, 5, "Comportement", tr(s.openOnHover ? "Ouverture au survol" : "Ouverture au clic"), eBehaviour);
    page_link(view, 6, "Minuteur", std::string(tr("Son : ")) + timer_sound_name(s.timerSound), eTimerPage);
    page_link(view, 7, "Lecteur", tr(s.visualiser ? "Visualiseur affich\xC3\xA9" : "Visualiseur masqu\xC3\xA9"), ePlayer);
    // Crédits, tout en bas.
    {
        const float top = row_top(9) + 6.0f;
        itext(view, tr("Propuls\xC3\xA9 par Vibrance \xE2\x80\x94 moteur vibranceUI de 59xa et de l'\xC3\xA9quipe project-vibrance"),
            11.0f, colours::secondary()).at(UiAlignment::eTopCenter).offset(0.0f, top).layer(2);
        itext(view, std::string("NookUI ") + kAppVersion + "  \xC2\xB7  github.com/project-vibrance", 11.0f, colours::fg(0x66)).at(UiAlignment::eTopCenter).offset(0.0f, top + 14.0f).layer(2);
    }
    page_link(view, 8, "Alertes", tr(s.notifications ? "Notifications activ\xC3\xA9" "es" : "Notifications d\xC3\xA9sactiv\xC3\xA9" "es"), eAlerts);
}

void build_appearance(UiWindowContext& view)
{
    Settings& s = app.settings;
    page_title(view, "Apparence");
    accent_row(view, 1);
    segmented_row(view, 2, "Th\xC3\xA8me", { "Sombre", "Clair" }, s.lightTheme ? 1 : 0, [](int value) {
        app.settings.lightTheme = value == 1;
        save_and_redraw();
        app.rebuildRequested = true;
    });
    const int background = !app.composition ? 0 : (s.liquidGlass ? 2 : (s.glass ? 1 : 0));
#if defined(__linux__)
    const std::vector<std::string> backgrounds { "Solide", "Flou", "Liquid (b\xC3\xAAta)" };
#else
    const std::vector<std::string> backgrounds { "Solide", "Acrylic / Blur", "Liquid (b\xC3\xAAta)" };
#endif
    segmented_row(view, 3, "Fond", backgrounds, background, [](int value) {
        app.settings.glass = value >= 1;
        app.settings.liquidGlass = value == 2;
        island_refresh_style(); // changement immédiat, sans tout redessiner
        settings_save();
        app.rebuildRequested = true; // la ligne d'avertissement apparaît ou disparaît
    }, app.composition);
    int row = 4;
    if (background == 2) // seulement quand « Liquid (bêta) » est sélectionné
    {
        // Les risques, en bref, en petit et en rouge.
        separator(view, row);
        const float top = row_top(row) + 4.0f;
#if defined(__APPLE__)
        itext(view, tr("B\xC3\xAAta : verre liquide natif d'Apple, disponible \xC3\xA0 partir de macOS 26 (Tahoe)."),
            10.5f, colours::red()).at(UiAlignment::eTopLeft).offset(kSideInset, top - 2.0f).layer(2);
        itext(view, tr("Sur les versions plus anciennes, un flou classique est utilis\xC3\xA9 \xC3\xA0 la place."),
            10.5f, colours::red()).at(UiAlignment::eTopLeft).offset(kSideInset, top + 9.5f).layer(2);
        itext(view, tr("Les r\xC3\xA9glages fins du verre sont g\xC3\xA9r\xC3\xA9s par macOS."),
            10.5f, colours::red()).at(UiAlignment::eTopLeft).offset(kSideInset, top + 21.0f).layer(2);
#elif defined(__linux__)
        itext(view, tr("B\xC3\xAAta : verre calcul\xC3\xA9 en direct, il demande plus de travail \xC3\xA0 la carte graphique."),
            10.5f, colours::red()).at(UiAlignment::eTopLeft).offset(kSideInset, top - 2.0f).layer(2);
        itext(view, tr("Sous Wayland, il d\xC3\xA9" "forme le fond d'\xC3\xA9" "cran : les fen\xC3\xAAtres n'y apparaissent pas."),
            10.5f, colours::red()).at(UiAlignment::eTopLeft).offset(kSideInset, top + 9.5f).layer(2);
#else
        itext(view, tr("B\xC3\xAAta : demande les droits administrateur et modifie l'affichage de Windows (DWM)."),
            10.5f, colours::red()).at(UiAlignment::eTopLeft).offset(kSideInset, top - 2.0f).layer(2);
        itext(view, tr("Peut g\xC3\xAAner certains anti-triche de jeux ou cesser apr\xC3\xA8s une mise \xC3\xA0 jour de Windows."),
            10.5f, colours::red()).at(UiAlignment::eTopLeft).offset(kSideInset, top + 9.5f).layer(2);
        itext(view, tr("En cas de probl\xC3\xA8me, repasse simplement sur Acrylic / Blur."),
            10.5f, colours::red()).at(UiAlignment::eTopLeft).offset(kSideInset, top + 21.0f).layer(2);
#endif
        ++row;
    }
    slider_row(view, row, "Transparence", s.glassStrength, 0.0f, 1.0f, [](float value) {
        app.settings.glassStrength = value;
        island_refresh_style(); // aperçu en direct
    }, s.glass && app.composition);
    switch_row(view, row + 1, "Ombre", s.shadow, [](bool value) {
        app.settings.shadow = value;
        island_refresh_style();
        redraw_soon();
    });
#if defined(_WIN32) || defined(__linux__)
    if (background == 2)
#else
    if (false) // macOS : réglages fins gérés par le système
#endif
    {
        default_slider_row(view, row + 2, "R\xC3\xA9" "flexion", s.liquidRefraction, 0.0f, 1.0f, 0.7f, [](float value) {
            app.settings.liquidRefraction = value;
            island_refresh_style();
        }, true);
        default_slider_row(view, row + 3, "Reflets des bords", s.liquidRim, 0.0f, 1.0f, 0.6f, [](float value) {
            app.settings.liquidRim = value;
            island_refresh_style();
        }, true);
        default_slider_row(view, row + 4, "Flou", s.liquidBlur, 0.0f, 1.0f, 0.0f, [](float value) {
            app.settings.liquidBlur = value;
            island_refresh_style();
        }, true);
        default_slider_row(view, row + 5, "", s.liquidDispersion, 0.0f, 1.0f, 0.0f, [](float value) {
            app.settings.liquidDispersion = value;
            island_refresh_style();
        }, true);
        stacked_label(view, row + 5, "Dispersion", "(peut causer un manque de fluidit\xC3\xA9)");
        switch_row(view, row + 6, "", s.liquidRimAnimated, [](bool value) {
            app.settings.liquidRimAnimated = value;
            island_refresh_style();
            redraw_soon();
        });
        stacked_label(view, row + 6, "Reflet anim\xC3\xA9", "(peut causer un manque de fluidit\xC3\xA9)");
        default_slider_row(view, row + 7, "Teinte", s.liquidTint, 0.0f, 0.5f, 0.06f, [](float value) {
            app.settings.liquidTint = value;
            island_refresh_style();
        }, true);
        default_slider_row(view, row + 8, "Saturation", s.liquidSaturation, 0.0f, 2.0f, 1.0f, [](float value) {
            app.settings.liquidSaturation = value;
            island_refresh_style();
        }, true);
    }
}

void build_display(UiWindowContext& view)
{
    Settings& s = app.settings;
    page_title(view, "Affichage");
    segmented_row(view, 1, "Mode", { "Classique", "Compact", "Veille" }, s.displayMode, [](int value) {
        app.settings.displayMode = value;
        save_and_redraw();
        app.rebuildRequested = true;
    });
    switch_row(view, 2, "Coller en haut", s.dock, [](bool value) {
        app.settings.dock = value;
        island_request_reposition();
        redraw_soon();
    });
    if (s.displayMode == 2)
    {
        // Les piles se modifient directement sur les widgets, comme sur iPhone.
        row_label(view, 3, "Widgets", true, "molette ou points pour en changer");
    }
    if (false)
    {
        const std::vector<std::string> widgets { "Horloge", "Lecteur", "Minuteur", "Chrono" };
        segmented_row(view, 3, "Gauche", widgets, s.standbyLeft, [](int value) {
            app.settings.standbyLeft = value;
            save_and_redraw();
            app.rebuildRequested = true;
        });
        segmented_row(view, 4, "Droite", widgets, s.standbyRight, [](int value) {
            app.settings.standbyRight = value;
            save_and_redraw();
            app.rebuildRequested = true;
        });
    }
}

void build_placement(UiWindowContext& view)
{
    Settings& s = app.settings;
    page_title(view, "Position et taille");
    // Tout remettre par défaut.
    text_button(view, "Par d\xC3\xA9" "faut", { 80.0f, 26.0f }, UiAlignment::eTopRight,
        { -kSideInset + 6.0f, row_centre(0) - 13.0f }, []() {
            Settings& t = app.settings;
            t.pillScale = 1.0f;
            t.pillWidth = 1.0f;
            t.pillHeight = 1.0f;
            t.offsetX = 0.0f;
            t.topGap = 15.0f;
            settings_save();
            island_request_reposition();
            app.rebuildRequested = true;
        }, colours::accent(), 13.0f);
    preview_row(view, 1);
    default_slider_row(view, 3, "Taille", s.pillScale, 0.5f, 1.3f, 1.0f, [](float value) {
        app.settings.pillScale = value;
        preview_refresh();
    });
    default_slider_row(view, 4, "Largeur", s.pillWidth, 0.6f, 1.6f, 1.0f, [](float value) {
        app.settings.pillWidth = value;
        preview_refresh();
    });
    default_slider_row(view, 5, "Hauteur", s.pillHeight, 0.6f, 1.6f, 1.0f, [](float value) {
        app.settings.pillHeight = value;
        preview_refresh();
    });
    default_slider_row(view, 6, "Position horizontale", s.offsetX, -400.0f, 400.0f, 0.0f, [](float value) {
        app.settings.offsetX = value;
        island_request_reposition();
        preview_refresh();
    });
    default_slider_row(view, 7, "\xC3\x89" "cart avec le haut", s.topGap, 0.0f, 60.0f, 15.0f, [](float value) {
        app.settings.topGap = value;
        island_request_reposition();
        preview_refresh();
    }, !s.dock);
}

void build_alerts(UiWindowContext& view)
{
    Settings& s = app.settings;
    page_title(view, "Alertes");
    switch_row(view, 1, "Notifications", s.notifications, [](bool v) { app.settings.notifications = v; redraw_soon(); });
    switch_row(view, 2, "Charge et batterie", s.batteryAlerts, [](bool v) { app.settings.batteryAlerts = v; redraw_soon(); });
    switch_row(view, 3, "Volume et luminosit\xC3\xA9", s.levelHud, [](bool v) { app.settings.levelHud = v; redraw_soon(); });
    switch_row(view, 4, "Aper\xC3\xA7u du copier", s.clipboardPreview, [](bool v) { app.settings.clipboardPreview = v; redraw_soon(); });
    // (« Ne pas déranger » retiré)
    switch_row(view, 5, "Effets sonores", s.soundEffects, [](bool v) { app.settings.soundEffects = v; redraw_soon(); });
    switch_row(view, 6, "Veille automatique", s.autoStandby, [](bool v) { app.settings.autoStandby = v; save_and_redraw(); app.rebuildRequested = true; },
        true, "branch\xC3\xA9 et inactif");
    if (s.autoStandby)
    {
        segmented_row(view, 7, "Apr\xC3\xA8s", { "1 min", "5 min", "10 min" }, s.autoStandbyDelay, [](int v) {
            app.settings.autoStandbyDelay = v;
            save_and_redraw();
            app.rebuildRequested = true;
        });
    }
}

void build_behaviour(UiWindowContext& view)
{
    Settings& s = app.settings;
    page_title(view, "Comportement");
    switch_row(view, 1, "Lancer au d\xC3\xA9marrage", s.startWithWindows, [](bool value) {
        if (settings_apply_start_with_windows(value)) app.settings.startWithWindows = value;
    }, true, "avec Windows");
    switch_row(view, 2, "Ouvrir au survol", s.openOnHover, [](bool value) {
        app.settings.openOnHover = value;
        redraw_soon();
    }, true, s.openOnHover ? "" : "sinon au clic");
    segmented_row(view, 3, "D\xC3\xA9lai d'ouverture", { "Rapide", "Normal", "Lent" }, s.openDelay, [](int value) {
        app.settings.openDelay = value;
        save_and_redraw();
        app.rebuildRequested = true;
    }, s.openOnHover);
    segmented_row(view, 4, "Ouvrir sur", { "Dernier", "Lecteur", "Minuteur", "Chrono" }, s.defaultTab,
        [](int value) {
            app.settings.defaultTab = value;
            save_and_redraw();
            app.rebuildRequested = true;
        });
    const int monitors = std::max(island_monitor_count(), 1);
    std::vector<std::string> screens;
    screens.push_back("Principal");
    for (int i = 1; i <= monitors && monitors > 1; ++i) screens.push_back(std::to_string(i));
    segmented_row(view, 5, "\xC3\x89" "cran", screens, std::min(s.screen, static_cast<int>(screens.size()) - 1),
        [](int value) {
            app.settings.screen = value;
            settings_save();
            island_reposition();
            app.rebuildRequested = true;
        }, monitors > 1);
    switch_row(view, 6, "Cacher en plein \xC3\xA9" "cran", s.hideInFullscreen, [](bool value) {
        app.settings.hideInFullscreen = value;
    }, true, "films, jeux");
    row_label(view, 7, "Raccourci sur le bureau", true, desktop_shortcut_exists() ? "pr\xC3\xA9sent" : "");
    text_button(view, desktop_shortcut_exists() ? "Recr\xC3\xA9" "er" : "Cr\xC3\xA9" "er", { 86.0f, 28.0f },
        UiAlignment::eTopRight, { -kSideInset, row_centre(7) - 14.0f }, []() {
            create_desktop_shortcut();
            app.rebuildRequested = true;
        }, colours::accent(), 14.0f, colours::accent_soft());
}

void build_timer_settings(UiWindowContext& view)
{
    Settings& s = app.settings;
    page_title(view, "Minuteur");
    sound_row(view, 1);
    switch_row(view, 2, "Ouvrir l'\xC3\xAEle \xC3\xA0 la fin", s.openOnTimerEnd, [](bool value) {
        app.settings.openOnTimerEnd = value;
    });
    favourites_row(view, 3);
}

void build_player_settings(UiWindowContext& view)
{
    Settings& s = app.settings;
    page_title(view, "Lecteur");
    switch_row(view, 1, "Visualiseur", s.visualiser, [](bool value) {
        app.settings.visualiser = value;
        redraw_soon();
    });
    segmented_row(view, 2, "Couleur du visualiseur", { "Pochette", app.settings.lightTheme ? "Noir" : "Blanc", "Accent" }, s.visualiserColour,
        [](int value) {
            app.settings.visualiserColour = value;
            save_and_redraw();
            app.rebuildRequested = true;
        }, s.visualiser);
    switch_row(view, 3, "Pochette dans la pilule", s.artInPill, [](bool value) {
        app.settings.artInPill = value;
    });
    switch_row(view, 4, "Barre de volume", s.volumeBar, [](bool value) {
        app.settings.volumeBar = value;
    });
}
} // namespace

float settings_page_height()
{
    return kFirstRow + kRowHeight * static_cast<float>(std::min(page_rows(app.settingsPage), kVisibleRows)) + kBottomPad;
}

void build_settings(UiWindowContext& view)
{
    app.previewPill = entt::null;
    openPreviewIsland = entt::null;
    scrollRow = std::clamp(scrollRow, 0, max_scroll());
    // Zone de défilement (molette) sous les lignes, + petite barre à droite.
    {
        const float areaH = kRowHeight * static_cast<float>(std::min(page_rows(app.settingsPage), kVisibleRows));
        const entt::entity area = iblock(view, "#00000000", 0.0f).at(UiAlignment::eTopLeft)
            .offset(0.0f, kFirstRow).size(width(), areaH).layer(1).entity();
        ScrollInputComponent scroll {};
        scroll.minOffset = -1.0e6f;
        scroll.maxOffset = 1.0e6f;
        scroll.onScroll = [](const ScrollInputEvent& event) {
            if (std::abs(event.offsetY) < 0.01) return;
            const int next = std::clamp(scrollRow + (event.offsetY < 0.0 ? 1 : -1), 0, max_scroll());
            if (next == scrollRow) return;
            scrollRow = next;
            app.rebuildRequested = true;
        };
        view.ui.registry().emplace_or_replace<ScrollInputComponent>(area, scroll);
        // Les boutons et curseurs captent la molette : on leur donne à tous le
        // même défilement, après la construction de la page (voir plus bas).
        pendingScroll = std::move(scroll.onScroll);
        if (max_scroll() > 0)
        {
            const float total = static_cast<float>(page_rows(app.settingsPage));
            const float thumbH = areaH * static_cast<float>(kVisibleRows) / total;
            const float thumbY = kFirstRow + areaH * static_cast<float>(scrollRow) / total;
            iblock(view, colours::fg(0x14), 2.0f).at(UiAlignment::eTopRight).offset(-8.0f, kFirstRow + 4.0f)
                .size(4.0f, areaH - 8.0f).layer(2);
            iblock(view, colours::fg(0x59), 2.0f).at(UiAlignment::eTopRight).offset(-8.0f, thumbY + 4.0f)
                .size(4.0f, thumbH - 8.0f).layer(3);
        }
    }
    switch (app.settingsPage)
    {
    case eAppearance: build_appearance(view); break;
    case eBehaviour: build_behaviour(view); break;
    case eTimerPage: build_timer_settings(view); break;
    case ePlayer: build_player_settings(view); break;
    case eDisplay: build_display(view); break;
    case ePlacement: build_placement(view); break;
    case eAlerts: build_alerts(view); break;
    case eOpenSize: build_open_size(view); break;
    default: build_home(view); break;
    }
    // Molette partout sur la page, même au-dessus d'un bouton ou d'un curseur.
    if (pendingScroll && max_scroll() > 0)
    {
        entt::registry& registry = view.ui.registry();
        std::vector<entt::entity> targets;
        for (const entt::entity e : registry.view<Layout2DComponent>())
            if (!registry.all_of<ScrollInputComponent>(e)) targets.push_back(e);
        for (const entt::entity e : targets)
        {
            ScrollInputComponent scroll {};
            scroll.minOffset = -1.0e6f;
            scroll.maxOffset = 1.0e6f;
            scroll.onScroll = pendingScroll;
            registry.emplace<ScrollInputComponent>(e, std::move(scroll));
        }
    }
}

// Glisser la petite barre de défilement à la souris.
void settings_scroll_update()
{
#if defined(_WIN32) || defined(__linux__)
    static bool wasDown = false;
    static bool dragging = false;
    const bool down = (GetAsyncKeyState(VK_LBUTTON) & 0x8000) != 0;
    if (app.tab != Tab::eSettings || !island_content_ready() || max_scroll() <= 0)
    {
        dragging = false;
        wasDown = down;
        return;
    }
    POINT cursor {};
    GetCursorPos(&cursor);
    const glm::vec2 origin = island_screen_origin();
    const float factor = std::max(app.settings.openScale * screen_factor(), 0.1f);
    const glm::vec2 local {
        (static_cast<float>(cursor.x) - origin.x) / app.scale / factor,
        (static_cast<float>(cursor.y) - origin.y) / app.scale / factor };
    const float areaH = kRowHeight * static_cast<float>(kVisibleRows);
    const bool overBar = local.x >= width() - 22.0f && local.x <= width() && local.y >= kFirstRow && local.y <= kFirstRow + areaH;
    if (down && !wasDown && overBar) dragging = true;
    if (!down) dragging = false;
    if (dragging)
    {
        const float total = static_cast<float>(page_rows(app.settingsPage));
        const float thumbRows = static_cast<float>(kVisibleRows);
        const float fraction = std::clamp((local.y - kFirstRow) / areaH, 0.0f, 1.0f);
        const int target = std::clamp(static_cast<int>(std::lround(fraction * total - thumbRows * 0.5f)), 0, max_scroll());
        if (target != scrollRow)
        {
            scrollRow = target;
            app.rebuildRequested = true;
        }
    }
    wasDown = down;
#endif
}
