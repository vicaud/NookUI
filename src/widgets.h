// Petits éléments d'interface réutilisés par toutes les pages.
#pragma once

#include "app.h"

#include <functional>
#include <string>
#include <string_view>

UiPlacement itext(UiWindowContext& view, std::string value, float size, std::string_view colour);
UiPlacement weight(UiWindowContext& view, UiPlacement placement, float fontWeight);
UiPlacement tighten_spaces(UiWindowContext& view, UiPlacement placement, float pixels);
UiPlacement iblock(UiWindowContext& view, std::string_view colour, float radius);
UiButtonOptions pill_button(std::string_view fill, std::string_view hover, std::string_view text);
UiButtonOptions disabled_look(UiButtonOptions options, bool enabled);
void add_button(UiWindowContext& view, const char* label, glm::vec2 size,
    UiAlignment alignment, glm::vec2 offset, UiButtonOptions options);
entt::entity big_time(UiWindowContext& view, std::string text, std::string_view colour);
void load_icons(UiWindowContext& view);
// Bouton rond avec une icône (onglets, lecture, pause...).
void icon_button(UiWindowContext& view, Media2DHandle icon, bool selected, bool enabled,
    UiAlignment alignment, glm::vec2 offset, std::function<void(const PointerInputEvent&)> onClick,
    float size = 28.0f, float iconSize = 16.0f,
    std::string_view fill = {}, std::string_view hover = {}, std::string_view tint = {});

// Pages
void build_timer(UiWindowContext& view);
void build_media(UiWindowContext& view);
void build_media_compact(UiWindowContext& view);
void build_settings(UiWindowContext& view);
void build_compact_mode(UiWindowContext& view); // affichage « compact » (modes.cpp)
void build_standby(UiWindowContext& view);      // affichage « veille » (modes.cpp)
void modes_update();                            // horloge et temps des modes, sur place
void open_settings();
void devices_update();       // connexion d'appareils audio (bluetooth.cpp)
// Annonces dans la pilule (banners.cpp)
void banner_show(const App::Banner& banner);
bool banner_active();
glm::vec2 banner_size();
void banner_hold();
void banner_click();
void build_banner(UiWindowContext& view);
void banners_update();
void banners_shutdown();
void draw_moon(UiWindowContext& view, float x, float centreY, float d);
// Étagère (shelf.cpp)
void shelf_initialise();
void shelf_update();
void build_shelf(UiWindowContext& view);
void shelf_shutdown();
void devices_shutdown();
void build_device_banner(UiWindowContext& view);                           // ouvre la page de réglages

// Lecteur : éléments réutilisés par les autres modes d'affichage (media_page.cpp)
void update_artwork(UiWindowContext& view);
std::string fit_text(const Renderer2DFontAtlas& font, std::string text, float size, float maxWidth);
glm::vec2 artwork_size(glm::vec2 maxSize);
entt::entity artwork_view(UiWindowContext& view, glm::vec2 size, float radius);
void glyph_button(UiWindowContext& view, Media2DHandle icon, glm::vec2 iconSize, glm::vec2 buttonSize,
    glm::vec2 centre, bool enabled, std::function<void(const PointerInputEvent&)> onClick,
    UiAlignment alignment = UiAlignment::eTopCenter);
std::function<void(const PointerInputEvent&)> media_command(MediaSessionCommand cmd);
void media_visualiser(UiWindowContext& view, float right, float centreY, float maxHeight, float width, float gap);
void media_marquee(UiWindowContext& view, const std::string& text, float size, std::string_view colour,
    float fontWeight, float left, float top, float maxWidth, glm::vec4 fadeColour);
std::int64_t current_position_ms();
std::string format_ms(std::int64_t ms, bool remaining);
