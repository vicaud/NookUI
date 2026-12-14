// Autres affichages de l'îlot ouvert, au choix dans les réglages :
//  - « Compact » : tout sur une ligne, comme une encoche de MacBook —
//    raccourcis à gauche, musique au milieu, minuteur ou chrono à droite ;
//  - « Veille » : comme l'iPhone en charge posé sur le côté (StandBy) — deux
//    piles de widgets côte à côte (horloge, date, météo, lecteur, minuteur,
//    chrono). Molette ou points pour changer de page ; clic droit ou appui
//    long pour modifier la pile, comme sur iPhone.
#include "app.h"
#include "weather.h"
#include "widgets.h"
#include "glass_digits.h"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <ctime>
#include <string>
#include <vector>

namespace
{
enum Widget { eClock = 0, eDate, eWeather, eMedia, eTimerW, eStopwatchW, eWidgetCount };

int compactWidget = 0;    // compact : 0 minuteur, 1 chrono

// Couleurs « Apple » des boutons ronds.
const char* kGreenText = "#30D158FF";
const char* kGreenFill = "#30D15833";
const char* kRedText = "#FF453AFF";
const char* kRedFill = "#FF453A33";
const char* kOrangeText = "#FF9F0AFF";
const char* kOrangeFill = "#FF9F0A33";

int& stack_page(int side) { return side == 0 ? app.settings.standbyLeft : app.settings.standbyRight; }

// ------------------------------------------------------------ dates ---
std::tm local_now()
{
    const std::time_t t = std::time(nullptr);
    std::tm local {};
#if defined(_WIN32)
    localtime_s(&local, &t);
#else
    localtime_r(&t, &local);
#endif
    return local;
}

std::string clock_text()
{
    const std::tm local = local_now();
    char buffer[16];
    std::snprintf(buffer, sizeof(buffer), "%02d:%02d", local.tm_hour, local.tm_min);
    return buffer;
}

int lang() { return std::clamp(app.settings.language, 0, 5); }

const char* day_name(int wday)
{
    static const char* days[6][7] = {
        { "dimanche", "lundi", "mardi", "mercredi", "jeudi", "vendredi", "samedi" },
        { "Sunday", "Monday", "Tuesday", "Wednesday", "Thursday", "Friday", "Saturday" },
        { "domingo", "lunes", "martes", "mi\xC3\xA9rcoles", "jueves", "viernes", "s\xC3\xA1" "bado" },
        { "Sonntag", "Montag", "Dienstag", "Mittwoch", "Donnerstag", "Freitag", "Samstag" },
        { "domenica", "luned\xC3\xAC", "marted\xC3\xAC", "mercoled\xC3\xAC", "gioved\xC3\xAC", "venerd\xC3\xAC", "sabato" },
        { "\xD8\xA7\xD9\x84\xD8\xA3\xD8\xAD\xD8\xAF", "\xD8\xA7\xD9\x84\xD8\xA5\xD8\xAB\xD9\x86\xD9\x8A\xD9\x86",
          "\xD8\xA7\xD9\x84\xD8\xAB\xD9\x84\xD8\xA7\xD8\xAB\xD8\xA7\xD8\xA1", "\xD8\xA7\xD9\x84\xD8\xA3\xD8\xB1\xD8\xA8\xD8\xB9\xD8\xA7\xD8\xA1",
          "\xD8\xA7\xD9\x84\xD8\xAE\xD9\x85\xD9\x8A\xD8\xB3", "\xD8\xA7\xD9\x84\xD8\xAC\xD9\x85\xD8\xB9\xD8\xA9",
          "\xD8\xA7\xD9\x84\xD8\xB3\xD8\xA8\xD8\xAA" } };
    return days[lang()][std::clamp(wday, 0, 6)];
}

const char* month_name(int month)
{
    static const char* months[6][12] = {
        { "janvier", "f\xC3\xA9vrier", "mars", "avril", "mai", "juin", "juillet", "ao\xC3\xBBt", "septembre", "octobre", "novembre", "d\xC3\xA9" "cembre" },
        { "January", "February", "March", "April", "May", "June", "July", "August", "September", "October", "November", "December" },
        { "enero", "febrero", "marzo", "abril", "mayo", "junio", "julio", "agosto", "septiembre", "octubre", "noviembre", "diciembre" },
        { "Januar", "Februar", "M\xC3\xA4rz", "April", "Mai", "Juni", "Juli", "August", "September", "Oktober", "November", "Dezember" },
        { "gennaio", "febbraio", "marzo", "aprile", "maggio", "giugno", "luglio", "agosto", "settembre", "ottobre", "novembre", "dicembre" },
        { "\xD9\x8A\xD9\x86\xD8\xA7\xD9\x8A\xD8\xB1", "\xD9\x81\xD8\xA8\xD8\xB1\xD8\xA7\xD9\x8A\xD8\xB1", "\xD9\x85\xD8\xA7\xD8\xB1\xD8\xB3",
          "\xD8\xA3\xD8\xA8\xD8\xB1\xD9\x8A\xD9\x84", "\xD9\x85\xD8\xA7\xD9\x8A\xD9\x88", "\xD9\x8A\xD9\x88\xD9\x86\xD9\x8A\xD9\x88",
          "\xD9\x8A\xD9\x88\xD9\x84\xD9\x8A\xD9\x88", "\xD8\xA3\xD8\xBA\xD8\xB3\xD8\xB7\xD8\xB3", "\xD8\xB3\xD8\xA8\xD8\xAA\xD9\x85\xD8\xA8\xD8\xB1",
          "\xD8\xA3\xD9\x83\xD8\xAA\xD9\x88\xD8\xA8\xD8\xB1", "\xD9\x86\xD9\x88\xD9\x81\xD9\x85\xD8\xA8\xD8\xB1", "\xD8\xAF\xD9\x8A\xD8\xB3\xD9\x85\xD8\xA8\xD8\xB1" } };
    return months[lang()][std::clamp(month, 0, 11)];
}

// Majuscules pour les lettres latines (y compris é, è, ì...).
std::string upper(std::string text)
{
    for (std::size_t i = 0; i < text.size(); ++i)
    {
        const unsigned char c = static_cast<unsigned char>(text[i]);
        if (c >= 'a' && c <= 'z') text[i] = static_cast<char>(c - 32);
        else if (c == 0xC3 && i + 1 < text.size())
        {
            const unsigned char n = static_cast<unsigned char>(text[i + 1]);
            if (n >= 0xA0 && n <= 0xBE && n != 0xB7) text[i + 1] = static_cast<char>(n - 0x20);
            ++i;
        }
    }
    return text;
}

// « samedi 13 décembre » (ordre selon la langue).
std::string date_line()
{
    const std::tm local = local_now();
    const std::string day = day_name(local.tm_wday);
    const std::string month = month_name(local.tm_mon);
    const std::string number = std::to_string(local.tm_mday);
    switch (lang())
    {
    case 1: return day + ", " + month + " " + number;
    case 3: return day + ", " + number + ". " + month;
    default: return day + " " + number + " " + month;
    }
}

// ------------------------------------------------------------ temps ---
std::string stopwatch_text()
{
    const long long ms = app.stopwatch.elapsed_ms();
    char buffer[32];
    if (ms >= 3600000) std::snprintf(buffer, sizeof(buffer), "%lld:%02lld:%02lld", ms / 3600000, (ms / 60000) % 60, (ms / 1000) % 60);
    else std::snprintf(buffer, sizeof(buffer), "%02lld:%02lld,%02lld", ms / 60000, (ms / 1000) % 60, (ms / 10) % 100);
    return buffer;
}

float timer_fraction()
{
    if (!app.timer.active()) return 1.0f;
    return std::clamp(app.timer.snapshot(now_seconds()).remainingFraction, 0.0f, 1.0f);
}

bool timer_paused() { return app.timer.status() == CountdownTimerStatus::ePaused; }

void timer_toggle()
{
    if (app.timer.active()) app.timer.toggle_pause(now_seconds());
    else app.timer.start(now_seconds());
    app.rebuildRequested = true;
}

void timer_cancel()
{
    app.timer.cancel();
    app.rebuildRequested = true;
}

// Minuteur à l'arrêt : passe à la durée favorite suivante.
void timer_next_favourite()
{
    const int current = static_cast<int>(app.timer.selected_seconds() / 60u);
    int next = app.settings.favourites[0];
    for (std::size_t i = 0; i < 3; ++i)
    {
        if (app.settings.favourites[i] == current)
        {
            next = app.settings.favourites[(i + 1) % 3];
            break;
        }
    }
    app.timer.select_minutes(static_cast<std::uint32_t>(next));
    app.dialTarget = static_cast<float>(next);
    app.rebuildRequested = true;
}

void stopwatch_toggle()
{
    if (app.stopwatch.running()) app.stopwatch.stop();
    else app.stopwatch.start();
    app.rebuildRequested = true;
}

void stopwatch_lap_or_reset()
{
    if (app.stopwatch.running())
    {
        const long long now = app.stopwatch.elapsed_ms();
        app.laps.push_back(now - app.lastLapMark);
        app.lastLapMark = now;
    }
    else
    {
        app.stopwatch.reset();
        app.laps.clear();
        app.lastLapMark = 0;
    }
    app.rebuildRequested = true;
}

// ------------------------------------------------------------ éléments ---
UiPlacement text_in(UiWindowContext& view, entt::entity parent, const std::string& text, float size,
    std::string_view colour, UiAlignment alignment, glm::vec2 offset, float fontWeight = 400.0f)
{
    UiPlacement placement = view.text(text, size, colour);
    placement.inside(parent).at(alignment).offset(offset).layer(4);
    weight(view, placement, fontWeight);
    view.ui.registry().emplace_or_replace<InputTransparent2DComponent>(placement.entity());
    return placement;
}

entt::entity block_in(UiWindowContext& view, entt::entity parent, std::string_view colour, float radius,
    UiAlignment alignment, glm::vec2 offset, glm::vec2 size, int layer = 3)
{
    const entt::entity e = view.block(colour, radius).inside(parent).at(alignment).offset(offset).size(size).layer(layer).entity();
    view.ui.registry().emplace_or_replace<InputTransparent2DComponent>(e);
    return e;
}

// Anneau de progression (piste atténuée + arc mis à jour sur place).
void ring(UiWindowContext& view, entt::entity parent, glm::vec2 centre, float diameter, float thickness,
    float progress, Bubble kind, const std::string& colour)
{
    const auto arc = [&](const std::string& c, float value) {
        const entt::entity e = block_in(view, parent, c, 0.0f, UiAlignment::eTopLeft,
            { centre.x - diameter * 0.5f, centre.y - diameter * 0.5f }, { diameter, diameter });
        if (ShapeComponent* shape = view.ui.registry().try_get<ShapeComponent>(e))
        {
            shape->primitive = Renderer2DPrimitive::eCircularProgress;
            shape->arcProgress = value;
            shape->arcThickness = scaled_scalar(thickness, view.ui.scale());
            shape->arcStartAngleRadians = -1.57079632679f;
            shape->arcClockwise = true;
        }
        return e;
    };
    arc(colours::fg(0x1F), 1.0f);
    app.bubbleRings.push_back({ arc(colour, progress), kind });
}

// Bouton rond façon app Horloge de l'iPhone (texte dans un disque teinté).
void round_button(UiWindowContext& view, entt::entity parent, const char* frenchLabel, float diameter,
    glm::vec2 centre, std::string_view fill, std::string_view textColour, bool enabled, std::function<void()> onClick,
    float fontSize = 12.5f)
{
    UiButtonOptions options = pill_button(fill, fill, textColour);
    options.cornerRadius = diameter * 0.5f;
    options.fontSize = fontSize;
    options.padding = { 2.0f, 2.0f, 2.0f, 2.0f };
    options.truncateLabel = false;
    options.onClick = [onClick = std::move(onClick)](const PointerInputEvent&) { if (onClick) onClick(); };
    options = disabled_look(std::move(options), enabled);
    const std::string label = tr(frenchLabel);
    const UiControlHandle button = ui_create_text_button(view.ui, view.fontAtlas, label.c_str(), { diameter, diameter }, 4, 0,
        std::move(options));
    view.ui.place(button.root).inside(parent).at(UiAlignment::eTopLeft)
        .offset(centre.x - diameter * 0.5f, centre.y - diameter * 0.5f).size(diameter, diameter).layer(4);
    if (button.label != entt::null) weight(view, view.ui.place(button.label), 560.0f);
}

// Bouton icône placé dans un cadre quelconque.
void frame_icon(UiWindowContext& view, entt::entity parent, Media2DHandle icon, glm::vec2 centre, float size,
    float iconSize, bool enabled, std::function<void()> onClick, std::string_view fill = "#00000000",
    std::string_view tint = {})
{
    const bool clear = fill == "#00000000";
    UiButtonOptions options = pill_button(fill, clear ? colours::fg(0x1F) : std::string(fill), colours::text());
    options.cornerRadius = size * 0.5f;
    options.enabled = enabled;
    options.disabledBackgroundColor = std::string(fill);
    options.disabledOutlineColor = "#00000000";
    options.disabledOutlineWidth = 0.0f;
    options.onClick = [onClick = std::move(onClick)](const PointerInputEvent&) { if (onClick) onClick(); };
    const UiControlHandle button = ui_create_text_button(view.ui, view.fontAtlas, "", { size, size }, 4, 0, std::move(options));
    view.ui.place(button.root).inside(parent).at(UiAlignment::eTopLeft)
        .offset(centre.x - size * 0.5f, centre.y - size * 0.5f).size(size, size).layer(4);
    if (!icon.valid()) return;
    const entt::entity image = view.ui.media(icon, { iconSize, iconSize });
    view.ui.place(image).inside(button.root).at(UiAlignment::eCenter).size(iconSize, iconSize).layer(5);
    ui_tint_icon_media(view.ui.scene(), image, !tint.empty() ? std::string(tint) :
        (enabled ? colours::fg(0xFF) : colours::fg(0x59)));
}

std::function<void()> command(MediaSessionCommand cmd)
{
    auto action = media_command(cmd);
    return [action]() { action(PointerInputEvent {}); };
}

// Pochette, titre, artiste et commandes. Horizontal (compact) ou vertical (widget).
void media_block(UiWindowContext& view, entt::entity parent, glm::vec4 r, bool vertical)
{
    update_artwork(view);
    const MediaSessionSnapshot& snap = app.mediaSnapshot;
    const bool active = media_active();
    const float art = vertical ? 74.0f : std::min(r.w, 64.0f);
    const glm::vec2 artSize = active ? artwork_size({ art * 1.4f, art }) : glm::vec2(art);
    const entt::entity cover = artwork_view(view, artSize, vertical ? 14.0f : 12.0f);
    view.ui.place(cover).inside(parent).at(UiAlignment::eTopLeft).offset(r.x, r.y + (vertical ? 0.0f : (r.w - artSize.y) * 0.5f)).layer(4);

    const float textLeft = vertical ? r.x : r.x + artSize.x + 14.0f;
    const float textTop = vertical ? r.y + art + 12.0f : r.y + 8.0f;
    const float textWidth = r.z - (textLeft - r.x);
    const std::string title = active ? snap.title : std::string(tr("Aucune musique en cours"));
    const std::string artist = active ? snap.artist : std::string();
    text_in(view, parent, fit_text(view.fontAtlas, title, 15.0f, textWidth), 15.0f, colours::text(),
        UiAlignment::eTopLeft, { textLeft, textTop }, 600.0f);
    if (!artist.empty())
    {
        text_in(view, parent, fit_text(view.fontAtlas, artist, 13.5f, textWidth), 13.5f, colours::secondary(),
            UiAlignment::eTopLeft, { textLeft, textTop + 20.0f });
    }
    if (!active) return;
    const bool playing = media_playing();
    if (vertical)
    {
        // Commandes à droite de la pochette, comme le widget Musique.
        const float cy = r.y + art * 0.5f;
        const float cx = r.x + r.z - 58.0f;
        frame_icon(view, parent, app.iconPrevious, { cx - 40.0f, cy }, 34.0f, 15.0f, snap.canSkipPrevious,
            command(MediaSessionCommand::eSkipPrevious));
        frame_icon(view, parent, playing ? app.iconPause : app.iconPlay, { cx, cy }, 40.0f, 20.0f,
            snap.canTogglePlayPause, command(MediaSessionCommand::eTogglePlayPause), colours::fg(0x1F));
        frame_icon(view, parent, app.iconNext, { cx + 40.0f, cy }, 34.0f, 15.0f, snap.canSkipNext,
            command(MediaSessionCommand::eSkipNext));
        return;
    }
    const float cy = r.y + r.w - 14.0f;
    const float cx = textLeft + 46.0f;
    frame_icon(view, parent, app.iconPrevious, { cx - 40.0f, cy }, 32.0f, 15.0f, snap.canSkipPrevious,
        command(MediaSessionCommand::eSkipPrevious));
    frame_icon(view, parent, playing ? app.iconPause : app.iconPlay, { cx, cy }, 36.0f, 18.0f, snap.canTogglePlayPause,
        command(MediaSessionCommand::eTogglePlayPause));
    frame_icon(view, parent, app.iconNext, { cx + 40.0f, cy }, 32.0f, 15.0f, snap.canSkipNext,
        command(MediaSessionCommand::eSkipNext));
}

// ---------------------------------------------------------- météo ---
const char* weather_text(int code)
{
    if (code == 0) return "Ensoleill\xC3\xA9";
    if (code <= 2) return "Peu nuageux";
    if (code == 3) return "Nuageux";
    if (code == 45 || code == 48) return "Brouillard";
    if (code >= 51 && code <= 57) return "Bruine";
    if ((code >= 61 && code <= 67) || (code >= 80 && code <= 82)) return "Pluie";
    if ((code >= 71 && code <= 77) || code == 85 || code == 86) return "Neige";
    if (code >= 95) return "Orage";
    return "Nuageux";
}

// Petite icône météo dessinée avec des formes (soleil, lune, nuage, pluie...).
void weather_icon(UiWindowContext& view, entt::entity parent, glm::vec2 at, int code, bool day, float s)
{
    const auto disc = [&](std::string_view colour, float x, float y, float d) {
        block_in(view, parent, colour, d * 0.5f * s, UiAlignment::eTopLeft, { at.x + x * s, at.y + y * s }, { d * s, d * s }, 4);
    };
    const auto bar = [&](std::string_view colour, float x, float y, float w, float h) {
        block_in(view, parent, colour, std::min(w, h) * 0.5f * s, UiAlignment::eTopLeft, { at.x + x * s, at.y + y * s }, { w * s, h * s }, 4);
    };
    const bool clear = code == 0;
    const bool partly = code == 1 || code == 2;
    const bool fog = code == 45 || code == 48;
    const bool rain = (code >= 51 && code <= 67) || (code >= 80 && code <= 82);
    const bool snow = (code >= 71 && code <= 77) || code == 85 || code == 86;
    const bool storm = code >= 95;
    const char* sun = "#FFD60AFF";
    const char* cloud = "#F2F2F7FF";
    if (fog)
    {
        bar("#C7C7CCFF", 2.0f, 8.0f, 30.0f, 4.0f);
        bar("#C7C7CCFF", 6.0f, 15.0f, 26.0f, 4.0f);
        bar("#C7C7CCFF", 2.0f, 22.0f, 30.0f, 4.0f);
        return;
    }
    if (clear || partly)
    {
        if (day) disc(sun, partly ? 14.0f : 4.0f, partly ? 0.0f : 3.0f, partly ? 18.0f : 26.0f);
        else
        {
            disc("#E5E5EAFF", partly ? 14.0f : 4.0f, partly ? 0.0f : 3.0f, partly ? 18.0f : 26.0f);
            disc("#1C1C1EFF", partly ? 20.0f : 12.0f, partly ? -3.0f : -2.0f, partly ? 16.0f : 22.0f); // croissant
        }
        if (clear) return;
    }
    // Nuage : deux bulles et une base arrondie.
    disc(cloud, 3.0f, 9.0f, 14.0f);
    disc(cloud, 10.0f, 3.0f, 19.0f);
    bar(cloud, 1.0f, 13.0f, 32.0f, 11.0f);
    if (rain)
    {
        bar("#64D2FFFF", 8.0f, 27.0f, 3.0f, 7.0f);
        bar("#64D2FFFF", 16.0f, 27.0f, 3.0f, 7.0f);
        bar("#64D2FFFF", 24.0f, 27.0f, 3.0f, 7.0f);
    }
    if (snow)
    {
        disc("#FFFFFFFF", 7.0f, 28.0f, 4.5f);
        disc("#FFFFFFFF", 15.0f, 30.0f, 4.5f);
        disc("#FFFFFFFF", 23.0f, 28.0f, 4.5f);
    }
    if (storm) bar(sun, 15.0f, 25.0f, 4.0f, 11.0f);
}

std::string degrees(float value)
{
    return std::to_string(static_cast<int>(std::lround(value))) + "\xC2\xB0";
}

// ------------------------------------------------------- widgets ---
// Éléments mis à jour sur place (sans tout redessiner).
std::vector<entt::entity> clockTexts;          // heures affichées en texte (météo)
int clockMinuteShown = -1;                     // horloge en images : redessinée à chaque minute
struct Dial { std::vector<std::vector<entt::entity>> ticks; int lit = -1; bool timer = true; };
std::vector<Dial> dials;                       // cadrans à graduations (minuteur, chrono)
entt::entity mediaFill = entt::null;           // barre de progression du widget Lecteur
float mediaBarWidth = 0.0f;
entt::entity mediaElapsed = entt::null;
entt::entity mediaRemaining = entt::null;
std::string mediaShownElapsed, mediaShownRemaining;
glm::vec2 cardOrigin { 0.0f };                 // coin de la carte en cours, dans l'îlot
// Animation de défilement : le nouveau widget glisse dans la carte.
constexpr double kSlideTime = 0.34;
double slideStart[2] = { -1.0, -1.0 };
int slideDir[2] = { 1, 1 };
entt::entity slideBox[2] = { entt::null, entt::null };
float slideHeight[2] = { 0.0f, 0.0f };

void change_page(int side, int page, int direction)
{
    stack_page(side) = page;
    slideStart[side] = now_seconds();
    slideDir[side] = direction;
    settings_save();
    app.rebuildRequested = true;
}

float slide_offset(int side)
{
    if (slideStart[side] < 0.0) return 0.0f;
    const float t = std::clamp(static_cast<float>((now_seconds() - slideStart[side]) / kSlideTime), 0.0f, 1.0f);
    const float eased = 1.0f - (1.0f - t) * (1.0f - t) * (1.0f - t);
    return static_cast<float>(slideDir[side]) * slideHeight[side] * 0.55f * (1.0f - eased);
}

const char* kTickOn = "#FF9F0AFF";
const char* kTickOff = "#3A3A3CFF";

glm::vec4 rgba(const char* hex) { return renderer2d_parse_hex_color(hex).value_or(glm::vec4(1.0f)); }

void card_gradient(entt::registry& registry, entt::entity card, glm::vec4 top, glm::vec4 bottom)
{
    if (ShapeStyleComponent* style = registry.try_get<ShapeStyleComponent>(card))
        style->set_gradient(top, bottom, { 0.5f, 0.0f }, { 0.5f, 1.0f });
}

// Police « façon Apple » (Inter, Barlow Condensed) : glyphes rangés dans la
// zone privée d'Unicode d'une police de secours (assets/fonts), un bloc de
// 256 caractères par style. sf() convertit un texte vers ce style.
enum Face { eMedium = 0xE000, eSemibold = 0xE100, eLight = 0xE200, eCondensed = 0xE300, eBold = 0xE400 };

std::string sf(const std::string& text, Face face)
{
    std::string out;
    for (std::size_t i = 0; i < text.size();)
    {
        unsigned char c = static_cast<unsigned char>(text[i]);
        uint32_t cp = c;
        int len = 1;
        if (c >= 0xF0) { cp = c & 0x07; len = 4; }
        else if (c >= 0xE0) { cp = c & 0x0F; len = 3; }
        else if (c >= 0xC0) { cp = c & 0x1F; len = 2; }
        for (int k = 1; k < len && i + k < text.size(); ++k) cp = (cp << 6) | (static_cast<unsigned char>(text[i + k]) & 0x3F);
        i += static_cast<std::size_t>(len);
        uint32_t slot = 0;
        if (cp >= 0x20 && cp < 0x7F) slot = cp;
        else if (cp >= 0xA0 && cp < 0x100) slot = cp;
        else if (cp == 0x2191) slot = 0x81;
        else if (cp == 0x2193) slot = 0x82;
        else if (cp == 0x2212) slot = 0x83;
        else if (cp == 0x2014) slot = 0x84;
        const uint32_t mapped = slot && cp != 0x20 ? static_cast<uint32_t>(face) + slot : cp;
        if (mapped < 0x80) out += static_cast<char>(mapped);
        else if (mapped < 0x800) { out += static_cast<char>(0xC0 | (mapped >> 6)); out += static_cast<char>(0x80 | (mapped & 0x3F)); }
        else
        {
            out += static_cast<char>(0xE0 | (mapped >> 12));
            out += static_cast<char>(0x80 | ((mapped >> 6) & 0x3F));
            out += static_cast<char>(0x80 | (mapped & 0x3F));
        }
    }
    return out;
}

// Texte dans la police Apple (poids réel de la police : pas de graisse simulée).
UiPlacement sf_text(UiWindowContext& view, entt::entity parent, const std::string& text, Face face, float size,
    std::string_view colour, UiAlignment alignment, glm::vec2 offset)
{
    return text_in(view, parent, sf(text, face), size, colour, alignment, offset, 400.0f);
}

// Chiffres « liquid glass » : ombre portée douce, reflet clair sur le haut
// des formes, corps translucide.
entt::entity glass_text(UiWindowContext& view, entt::entity parent, const std::string& text, Face face, float size,
    UiAlignment alignment, glm::vec2 offset, std::vector<entt::entity>* copies = nullptr)
{
    const std::string t = sf(text, face);
    const entt::entity shadow = text_in(view, parent, t, size, "#0B2A5A40", alignment, offset + glm::vec2(0.0f, size * 0.03f), 400.0f).entity();
    const entt::entity light = text_in(view, parent, t, size, "#FFFFFFB0", alignment, offset - glm::vec2(0.0f, size * 0.012f), 400.0f).entity();
    const entt::entity body = text_in(view, parent, t, size, "#B9DCFFE6", alignment, offset, 400.0f).entity();
    if (copies) { copies->push_back(shadow); copies->push_back(light); copies->push_back(body); }
    return body;
}

void drop_shadow(entt::registry& registry, entt::entity e, float alpha, float blur, float dy)
{
    ShadowComponent shadow {};
    shadow.color = { 0.0f, 0.0f, 0.0f, alpha };
    shadow.offset = { 0.0f, dy };
    shadow.blurRadius = blur;
    shadow.outsideOnly = true;
    registry.emplace_or_replace<ShadowComponent>(e, shadow);
}

// Bouton rond avec icône, ombre et reflet de verre (StandBy).
void glass_button(UiWindowContext& view, entt::entity parent, Media2DHandle icon, glm::vec2 centre, float d, float iconSize,
    std::string_view fill, std::string_view tint, std::function<void()> onClick)
{
    UiButtonOptions options = pill_button(fill, fill, colours::text());
    options.cornerRadius = d * 0.5f;
    options.onClick = [onClick = std::move(onClick)](const PointerInputEvent&) { if (onClick) onClick(); };
    const UiControlHandle button = ui_create_text_button(view.ui, view.fontAtlas, "", { d, d }, 4, 0, std::move(options));
    view.ui.place(button.root).inside(parent).at(UiAlignment::eTopLeft)
        .offset(centre.x - d * 0.5f, centre.y - d * 0.5f).size(d, d).layer(4);
    drop_shadow(view.ui.registry(), button.root, 0.45f, 10.0f, 3.0f);
    if (ShapeStyleComponent* style = view.ui.registry().try_get<ShapeStyleComponent>(button.root))
    {
        style->outlineColor = { 1.0f, 1.0f, 1.0f, 0.16f }; // liseré de verre
        style->outlineWidth = scaled_scalar(1.0f, view.ui.scale());
    }
    if (!icon.valid()) return;
    const entt::entity image = view.ui.media(icon, { iconSize, iconSize });
    view.ui.place(image).inside(button.root).at(UiAlignment::eCenter).size(iconSize, iconSize).layer(5);
    ui_tint_icon_media(view.ui.scene(), image, std::string(tint));
}

// Chiffres en verre : images haute définition (assets/glass), nettes à
// toutes les tailles, avec reflet et ombre déjà dessinés.
struct GlassSet { std::vector<Media2DHandle> images; const char* chars; const float* advance; float height; float pad; };
GlassSet clockGlass { {}, kClockGlassChars, kClockGlassAdvance, kClockGlassHeight, kClockGlassPad };
GlassSet tempGlass { {}, kTempGlassChars, kTempGlassAdvance, kTempGlassHeight, kTempGlassPad };

void load_glass(UiWindowContext& view)
{
    if (!clockGlass.images.empty()) return;
    const auto folder = current_executable_path().parent_path() / "assets" / "glass";
    Media2DLoadOptions exact {};
    for (const char* c : { "0", "1", "2", "3", "4", "5", "6", "7", "8", "9", "colon" })
        clockGlass.images.push_back(view.engine.load_media_2d(folder / (std::string("clock_") + c + ".png"), exact));
    for (const char* c : { "0", "1", "2", "3", "4", "5", "6", "7", "8", "9", "deg", "minus" })
        tempGlass.images.push_back(view.engine.load_media_2d(folder / (std::string("temp_") + c + ".png"), exact));
}

// Index d'un caractère dans le jeu (° compte pour un caractère).
int glass_index(const GlassSet& set, const std::string& text, std::size_t& i)
{
    if (static_cast<unsigned char>(text[i]) == 0xC2 && i + 1 < text.size() && static_cast<unsigned char>(text[i + 1]) == 0xB0)
    {
        i += 2;
        return 10;
    }
    const char c = text[i++];
    if (c >= '0' && c <= '9') return c - '0';
    if (c == ':') return 10;
    if (c == '-') return set.images.size() > 11 ? 11 : -1;
    return -1;
}

float glass_width(const GlassSet& set, const std::string& text, float height)
{
    const float scale = height / set.height;
    float w = 0.0f;
    for (std::size_t i = 0; i < text.size();)
    {
        const int k = glass_index(set, text, i);
        if (k >= 0) w += set.advance[k] * scale;
    }
    return w;
}

// Écrit un nombre en verre ; x = bord gauche du texte, y = haut des images.
void glass_number(UiWindowContext& view, entt::entity parent, const GlassSet& set, const std::string& text, float height, float x, float y)
{
    const float scale = height / set.height;
    float cursor = x;
    for (std::size_t i = 0; i < text.size();)
    {
        const int k = glass_index(set, text, i);
        if (k < 0 || k >= static_cast<int>(set.images.size()) || !set.images[static_cast<std::size_t>(k)].valid()) continue;
        const Media2DHandle image = set.images[static_cast<std::size_t>(k)];
        const float w = (set.advance[k] + set.pad * 2.0f) * scale;
        const entt::entity e = view.ui.media(image, { w, height }, Media2DFit::eStretch);
        view.ui.place(e).inside(parent).at(UiAlignment::eTopLeft).offset(cursor - set.pad * scale, y).size(w, height).layer(4);
        view.ui.registry().emplace_or_replace<InputTransparent2DComponent>(e);
        cursor += set.advance[k] * scale;
    }
}

// Horloge (écran verrouillé de l'iPhone) : date en haut, heure immense en
// chiffres fins et étroits, en verre bleuté.
void widget_clock(UiWindowContext& view, entt::entity card, glm::vec2 size)
{
    card_gradient(view.ui.registry(), card, rgba("#3A6CA6D9"), rgba("#8EB7DFD9"));
    const std::tm now = local_now();
    char shortDate[64];
    std::snprintf(shortDate, sizeof(shortDate), "%s %d %s", day_name(now.tm_wday), now.tm_mday, month_name(now.tm_mon));
    const std::string time = clock_text();
    load_glass(view);
    // Date + heure forment un bloc centré dans la carte.
    const float dateHeight = 17.0f;
    const float gap = size.y * 0.04f;
    const float digitShare = kClockGlassDigitBottom - kClockGlassDigitTop;
    float height = (size.y * 0.62f) / digitShare;
    const float maxWidth = size.x - 26.0f;
    if (glass_width(clockGlass, time, height) > maxWidth) height *= maxWidth / glass_width(clockGlass, time, height);
    const float digitsHeight = height * digitShare;
    const float blockTop = (size.y - (dateHeight + gap + digitsHeight)) * 0.5f;
    sf_text(view, card, shortDate, eMedium, 14.0f, "#E9F3FFFF", UiAlignment::eTopCenter, { 0.0f, blockTop - 2.0f });
    glass_number(view, card, clockGlass, time, height, (size.x - glass_width(clockGlass, time, height)) * 0.5f,
        blockTop + dateHeight + gap - height * kClockGlassDigitTop);
    clockMinuteShown = local_now().tm_min;
}

// Calendrier (widget Apple) : mois en rouge, initiales, grille ; week-end en
// gris, aujourd'hui dans un disque rouge.
void widget_date(UiWindowContext& view, entt::entity card, glm::vec2 size)
{
    const std::tm now = local_now();
    sf_text(view, card, upper(month_name(now.tm_mon)), eSemibold, 15.0f, "#FF453AFF", UiAlignment::eTopLeft,
        { size.x * 0.085f, size.y * 0.075f });
    static const char* letters[6][7] = {
        { "L", "M", "M", "J", "V", "S", "D" }, { "S", "M", "T", "W", "T", "F", "S" }, { "L", "M", "X", "J", "V", "S", "D" },
        { "M", "D", "M", "D", "F", "S", "S" }, { "L", "M", "M", "G", "V", "S", "D" },
        { "\xD9\x86", "\xD8\xAB", "\xD8\xB1", "\xD8\xAE", "\xD8\xAC", "\xD8\xB3", "\xD8\xAD" } };
    const bool sundayFirst = lang() == 1;
    std::tm first = now;
    first.tm_mday = 1;
    std::mktime(&first);
    const int firstColumn = sundayFirst ? first.tm_wday : (first.tm_wday + 6) % 7;
    static const int lengths[12] = { 31, 28, 31, 30, 31, 30, 31, 31, 30, 31, 30, 31 };
    const int year = now.tm_year + 1900;
    int days = lengths[now.tm_mon];
    if (now.tm_mon == 1 && ((year % 4 == 0 && year % 100 != 0) || year % 400 == 0)) days = 29;
    const int rows = (firstColumn + days + 6) / 7;
    const float colStep = size.x * 0.133f;
    const float firstCol = size.x * 0.1f;
    const float headerY = size.y * 0.205f;
    const float gridTop = size.y * 0.33f;
    const float rowStep = std::min(size.y * 0.125f, (size.y * 0.95f - gridTop) / static_cast<float>(rows));
    const auto weekend = [&](int column) { return sundayFirst ? (column == 0 || column == 6) : column >= 5; };
    for (int c = 0; c < 7; ++c)
    {
        sf_text(view, card, letters[lang()][c], eSemibold, 12.0f, "#8E8E93FF", UiAlignment::eTopCenter,
            { firstCol + colStep * static_cast<float>(c) - size.x * 0.5f, headerY });
    }
    for (int d = 1; d <= days; ++d)
    {
        const int index = firstColumn + d - 1;
        const int c = index % 7;
        const float cx = firstCol + colStep * static_cast<float>(c);
        const float y = gridTop + rowStep * static_cast<float>(index / 7);
        const bool today = d == now.tm_mday;
        if (today)
        {
            const float disc = 23.0f;
            block_in(view, card, "#FF453AFF", disc * 0.5f, UiAlignment::eTopLeft, { cx - disc * 0.5f, y - 3.5f }, { disc, disc });
        }
        sf_text(view, card, std::to_string(d), eSemibold, 14.0f, today ? "#FFFFFFFF" : (weekend(c) ? "#8E8E93FF" : "#FFFFFFFF"),
            UiAlignment::eTopCenter, { cx - size.x * 0.5f, y });
    }
}

// Petites icônes blanches de la ligne du bas du widget Météo.
void mini_icon(UiWindowContext& view, entt::entity card, int kind, glm::vec2 c)
{
    const char* white = "#FFFFFFFF";
    const auto disc = [&](float x, float y, float d) {
        block_in(view, card, white, d * 0.5f, UiAlignment::eTopLeft, { c.x + x - d * 0.5f, c.y + y - d * 0.5f }, { d, d }, 4);
    };
    const auto bar = [&](float x, float y, float w, float h) {
        block_in(view, card, white, h * 0.5f, UiAlignment::eTopLeft, { c.x + x, c.y + y - h * 0.5f }, { w, h }, 4);
    };
    switch (kind)
    {
    case 0: // nuage de pluie
        disc(-5.0f, -2.0f, 9.0f); disc(1.0f, -5.0f, 12.0f); bar(-10.0f, 0.5f, 20.0f, 7.0f);
        block_in(view, card, "#BFE3FFFF", 1.0f, UiAlignment::eTopLeft, { c.x - 6.0f, c.y + 6.0f }, { 2.0f, 5.0f }, 4);
        block_in(view, card, "#BFE3FFFF", 1.0f, UiAlignment::eTopLeft, { c.x - 1.0f, c.y + 6.0f }, { 2.0f, 5.0f }, 4);
        block_in(view, card, "#BFE3FFFF", 1.0f, UiAlignment::eTopLeft, { c.x + 4.0f, c.y + 6.0f }, { 2.0f, 5.0f }, 4);
        break;
    case 1: // vent
        bar(-10.0f, -5.0f, 16.0f, 2.2f); bar(-10.0f, 0.0f, 20.0f, 2.2f); bar(-6.0f, 5.0f, 14.0f, 2.2f);
        break;
    case 2: // humidité : vagues + goutte
        bar(-11.0f, -4.0f, 14.0f, 2.2f); bar(-11.0f, 1.0f, 12.0f, 2.2f); disc(7.0f, 1.0f, 7.0f); disc(7.0f, -2.5f, 3.5f);
        break;
    default: // qualité de l'air : nuage de points
        for (int y = -2; y <= 2; ++y)
            for (int x = -2; x <= 2; ++x)
                if (std::abs(x) + std::abs(y) <= 3) disc(static_cast<float>(x) * 4.0f, static_cast<float>(y) * 4.0f, 1.8f);
        break;
    }
}

// Météo (StandBy d'Apple) : ciel bleu avec soleil, conditions et max/min en
// haut à gauche, heure en haut à droite, température géante en verre,
// quatre indicateurs en bas.
void widget_weather(UiWindowContext& view, entt::entity card, glm::vec2 size)
{
    weather_wanted();
    const WeatherInfo w = weather_info();
    const bool day = w.state != WeatherInfo::State::eReady || w.day;
    entt::registry& registry = view.ui.registry();
    card_gradient(registry, card, rgba(day ? "#1F5EB0E0" : "#0B1A36E0"), rgba(day ? "#6FA8E6E0" : "#2A4877E0"));
    if (day)
    {
        // Soleil voilé et son halo, en haut vers la gauche.
        const glm::vec2 sun { size.x * 0.36f, size.y * 0.03f };
        const entt::entity halo = block_in(view, card, "#FFFFFF00", size.x * 0.34f, UiAlignment::eTopLeft,
            { sun.x - size.x * 0.34f, sun.y - size.x * 0.34f }, { size.x * 0.68f, size.x * 0.68f });
        if (ShapeStyleComponent* style = registry.try_get<ShapeStyleComponent>(halo))
        {
            style->outlineColor = { 1.0f, 0.95f, 0.85f, 0.10f };
            style->outlineWidth = scaled_scalar(6.0f, view.ui.scale());
        }
        const entt::entity glow = block_in(view, card, "#FFFFFFE6", 9.0f, UiAlignment::eTopLeft, { sun.x - 9.0f, sun.y - 9.0f }, { 18.0f, 18.0f });
        ShadowComponent shine {};
        shine.color = { 1.0f, 1.0f, 1.0f, 0.75f };
        shine.offset = { 0.0f, 0.0f };
        shine.blurRadius = 26.0f;
        shine.spread = 6.0f;
        registry.emplace_or_replace<ShadowComponent>(glow, shine);
    }
    app.standbyShown[0] = sf(clock_text(), eBold);
    clockTexts.push_back(sf_text(view, card, clock_text(), eBold, 22.0f, "#FFFFFFFF", UiAlignment::eTopRight,
        { -size.x * 0.085f, size.y * 0.055f }).entity());
    const float left = size.x * 0.11f;
    if (w.state != WeatherInfo::State::eReady)
    {
        sf_text(view, card, tr(w.state == WeatherInfo::State::eLoading ? "Recherche de la m\xC3\xA9t\xC3\xA9o\xE2\x80\xA6" :
            "M\xC3\xA9t\xC3\xA9o indisponible"), eSemibold, 13.0f, "#FFFFFFFF", UiAlignment::eTopLeft, { left, size.y * 0.075f });
        load_glass(view);
        glass_number(view, card, tempGlass, "--\xC2\xB0", size.y * 0.5f, left - 4.0f, size.y * 0.2f);
        return;
    }
    weather_icon(view, card, { left - 2.0f, size.y * 0.07f }, w.code, w.day, 0.42f);
    sf_text(view, card, tr(weather_text(w.code)), eSemibold, 13.0f, "#FFFFFFFF", UiAlignment::eTopLeft, { left + 17.0f, size.y * 0.065f });
    sf_text(view, card, "\xE2\x86\x91" + degrees(w.high) + " \xE2\x86\x93" + degrees(w.low), eSemibold, 13.0f, "#FFFFFFFF",
        UiAlignment::eTopLeft, { left, size.y * 0.15f });
    load_glass(view);
    glass_number(view, card, tempGlass, degrees(w.temperature), size.y * 0.52f, left - 4.0f, size.y * 0.19f);
    std::string rain = "\xE2\x80\x94";
    if (w.rainInDays == 0) rain = tr("Auj.");
    else if (w.rainInDays == 1) rain = tr("Demain");
    else if (w.rainInDays > 1) rain = std::string(tr("Dans")) + " " + std::to_string(w.rainInDays) + " " + tr("j");
    const std::string values[4] = {
        rain,
        w.wind >= 0.0f ? std::to_string(static_cast<int>(std::lround(w.wind))) + " km/h" : std::string("\xE2\x80\x94"),
        w.humidity >= 0 ? std::to_string(w.humidity) + " %" : std::string("\xE2\x80\x94"),
        w.aqi >= 0 ? std::to_string(w.aqi) : std::string("\xE2\x80\x94") };
    const char* labels[4] = { "Pluie", "Vent", "Humidit\xC3\xA9", "IQA" };
    const float centres[4] = { 0.165f, 0.385f, 0.61f, 0.835f };
    for (int i = 0; i < 4; ++i)
    {
        const float cx = size.x * centres[i];
        mini_icon(view, card, i, { cx, size.y * 0.715f });
        sf_text(view, card, values[i], eMedium, 11.5f, "#FFFFFFFF", UiAlignment::eTopCenter, { cx - size.x * 0.5f, size.y * 0.775f });
        sf_text(view, card, tr(labels[i]), eMedium, 11.5f, "#FFFFFFFF", UiAlignment::eTopCenter, { cx - size.x * 0.5f, size.y * 0.855f });
    }
}

// Bouton icône aux proportions libres (icônes « grandes » de la vue classique).
void big_icon(UiWindowContext& view, entt::entity parent, Media2DHandle icon, glm::vec2 centre, glm::vec2 iconSize,
    glm::vec2 hit, bool enabled, std::function<void()> onClick)
{
    UiButtonOptions options = pill_button("#00000000", colours::fg(0x1A), colours::text());
    options.cornerRadius = std::min(hit.x, hit.y) * 0.5f;
    options.enabled = enabled;
    options.disabledBackgroundColor = "#00000000";
    options.disabledOutlineColor = "#00000000";
    options.onClick = [onClick = std::move(onClick)](const PointerInputEvent&) { if (onClick) onClick(); };
    const UiControlHandle button = ui_create_text_button(view.ui, view.fontAtlas, "", hit, 4, 0, std::move(options));
    view.ui.place(button.root).inside(parent).at(UiAlignment::eTopLeft)
        .offset(centre.x - hit.x * 0.5f, centre.y - hit.y * 0.5f).size(hit).layer(4);
    if (!icon.valid()) return;
    const entt::entity image = view.ui.media(icon, iconSize);
    view.ui.place(image).inside(button.root).at(UiAlignment::eCenter).size(iconSize).layer(5);
    ui_tint_icon_media(view.ui.scene(), image, enabled ? colours::fg(0xFF) : colours::fg(0x59));
}

// Lecteur : la vue classique en réduit — pochette, titre et artiste qui
// défilent, visualiseur ; barre de progression avec les temps de part et
// d'autre ; grandes commandes en bas.
void widget_media(UiWindowContext& view, entt::entity card, glm::vec2 size)
{
    update_artwork(view);
    const MediaSessionSnapshot& snap = app.mediaSnapshot;
    const bool active = media_active();
    const float pad = 14.0f;
    const float art = 46.0f;
    const glm::vec2 artSize = active ? artwork_size({ art * 1.5f, art }) : glm::vec2(art);
    const entt::entity cover = artwork_view(view, artSize, 8.0f);
    if (!active)
    {
        view.ui.place(cover).inside(card).at(UiAlignment::eTopCenter).offset(0.0f, size.y * 0.27f).layer(4);
        sf_text(view, card, fit_text(view.fontAtlas, tr("Aucune musique en cours"), 13.0f, size.x - 30.0f), eMedium, 13.0f,
            "#8E8E93FF", UiAlignment::eTopCenter, { 0.0f, size.y * 0.27f + art + 14.0f });
        return;
    }
    view.ui.place(cover).inside(card).at(UiAlignment::eTopLeft).offset(pad, pad + 4.0f).layer(4);
    // Titre et artiste (coordonnées dans l'îlot, où vit le défilement).
    const float textLeft = pad + artSize.x + 10.0f;
    const float textWidth = size.x - textLeft - pad - 26.0f;
    const glm::vec4 noFade { 0.0f }; // carte translucide : coupe nette, sans fondu
    const std::string artist = snap.artist.empty() ? snap.sourceApp : snap.artist;
    if (const std::string key = snap.title + "\n" + artist; key != app.marqueeKey)
    {
        app.marqueeKey = key;
        app.marqueeStart = now_seconds();
    }
    media_marquee(view, snap.title, 14.0f, colours::text(), 600.0f, cardOrigin.x + textLeft, cardOrigin.y + pad + 8.0f, textWidth, noFade);
    media_marquee(view, artist, 12.5f, colours::secondary(), 400.0f, cardOrigin.x + textLeft, cardOrigin.y + pad + 27.0f, textWidth, noFade);
    media_visualiser(view, sizes::kStandbySize.x - (cardOrigin.x + size.x) + pad, cardOrigin.y + pad + 16.0f, 16.0f, 2.2f, 1.8f);

    // Barre plus bas, temps de part et d'autre (comme la vue classique).
    const std::int64_t duration = snap.durationMilliseconds;
    const std::int64_t position = current_position_ms();
    const float fraction = duration > 0 ? std::clamp(static_cast<float>(position) / static_cast<float>(duration), 0.0f, 1.0f) : 0.0f;
    const float barY = size.y * 0.6f;
    const float barLeft = 44.0f;
    mediaBarWidth = size.x - barLeft * 2.0f;
    block_in(view, card, colours::fg(0x2E), 3.5f, UiAlignment::eTopLeft, { barLeft, barY - 3.5f }, { mediaBarWidth, 7.0f });
    mediaFill = block_in(view, card, colours::progress(), 3.5f, UiAlignment::eTopLeft, { barLeft, barY - 3.5f },
        { std::max(mediaBarWidth * fraction, 7.0f), 7.0f }, 4);
    mediaShownElapsed = format_ms(position, false);
    mediaShownRemaining = format_ms(std::max<std::int64_t>(duration - position, 0), true);
    mediaElapsed = text_in(view, card, mediaShownElapsed, 11.0f, colours::secondary(), UiAlignment::eTopLeft, { 9.0f, barY - 8.0f }).entity();
    mediaRemaining = text_in(view, card, mediaShownRemaining, 11.0f, colours::secondary(), UiAlignment::eTopRight, { -9.0f, barY - 8.0f }).entity();

    // Grandes commandes (icônes de la vue classique, réduites).
    const bool playing = media_playing();
    const float cy = size.y * 0.83f;
    const float cx = size.x * 0.5f;
    big_icon(view, card, app.iconPreviousBig, { cx - 56.0f, cy }, { 34.0f, 18.0f }, { 48.0f, 36.0f }, snap.canSkipPrevious,
        command(MediaSessionCommand::eSkipPrevious));
    big_icon(view, card, playing ? app.iconPauseBig : app.iconPlayBig, { cx, cy }, { 23.0f, 27.0f }, { 42.0f, 40.0f },
        snap.canTogglePlayPause, command(MediaSessionCommand::eTogglePlayPause));
    big_icon(view, card, app.iconNextBig, { cx + 56.0f, cy }, { 34.0f, 18.0f }, { 48.0f, 36.0f }, snap.canSkipNext,
        command(MediaSessionCommand::eSkipNext));
}

// Cadran à 60 graduations (chacune faite de petits disques alignés, le
// moteur ne sait pas tourner les formes) ; allumées en orange selon la valeur.
void tick_dial(UiWindowContext& view, entt::entity card, glm::vec2 centre, float radius, int lit, bool timer)
{
    Dial dial;
    dial.timer = timer;
    dial.lit = lit;
    const float length = radius * 0.11f;
    const float dot = std::max(2.4f, radius * 0.03f);
    for (int i = 0; i < 60; ++i)
    {
        const float angle = static_cast<float>(i) * 6.2831853f / 60.0f;
        const glm::vec2 dir { std::sin(angle), -std::cos(angle) };
        std::vector<entt::entity> parts;
        for (int k = 0; k < 5; ++k)
        {
            const float r = radius - dot * 0.5f - static_cast<float>(k) * (length - dot) / 4.0f;
            const glm::vec2 p = centre + dir * r;
            parts.push_back(block_in(view, card, i < lit ? kTickOn : kTickOff, dot * 0.5f, UiAlignment::eTopLeft,
                { p.x - dot * 0.5f, p.y - dot * 0.5f }, { dot, dot }));
        }
        dial.ticks.push_back(std::move(parts));
    }
    dials.push_back(std::move(dial));
}

int timer_lit() { return static_cast<int>(std::ceil(timer_fraction() * 60.0f - 0.001f)); }
int stopwatch_lit() { return static_cast<int>((app.stopwatch.elapsed_ms() / 1000) % 60) + (app.stopwatch.elapsed_ms() > 0 ? 1 : 0); }

// Coins : pastille d'icône en haut à gauche, boutons en bas.
void corner_badge(UiWindowContext& view, entt::entity card, glm::vec2 size, Media2DHandle icon)
{
    const float d = size.x * 0.11f;
    const entt::entity badge = block_in(view, card, "#2C2C2EFF", d * 0.5f, UiAlignment::eTopLeft,
        { size.x * 0.085f - d * 0.5f + d * 0.5f, size.y * 0.075f }, { d, d });
    if (!icon.valid()) return;
    const entt::entity image = view.ui.media(icon, { d * 0.55f, d * 0.55f });
    view.ui.place(image).inside(badge).at(UiAlignment::eCenter).size(d * 0.55f, d * 0.55f).layer(5);
    ui_tint_icon_media(view.ui.scene(), image, kOrangeText);
}

// Minuteur (StandBy d'Apple) : cadran gradué, temps au centre, durée en
// orange dessous ; × gris en bas à gauche, pause orange en bas à droite.
void widget_timer(UiWindowContext& view, entt::entity card, glm::vec2 size)
{
    const glm::vec2 c { size.x * 0.5f, size.y * 0.5f };
    const float radius = size.x * 0.41f;
    const bool active = app.timer.active();
    tick_dial(view, card, c, radius, active ? timer_lit() : 60, true);
    app.standbyShown[1] = sf(timer_text(), eMedium);
    app.standbyTimerText = sf_text(view, card, timer_text(), eMedium, size.x * 0.15f, "#FFFFFFFF", UiAlignment::eTopCenter,
        { 0.0f, c.y - size.x * 0.125f }).entity();
    const int minutes = static_cast<int>(app.timer.selected_seconds() / 60u);
    sf_text(view, card, std::to_string(minutes) + " MIN", eMedium, 11.5f, kOrangeText, UiAlignment::eTopCenter, { 0.0f, c.y + size.x * 0.075f });
    corner_badge(view, card, size, app.iconTimer);
    const float b = size.x * 0.17f;
    const glm::vec2 leftButton { size.x * 0.12f, size.y * 0.86f };
    const glm::vec2 rightButton { size.x * 0.88f, size.y * 0.86f };
    if (active)
    {
        glass_button(view, card, app.iconClose, leftButton, b, b * 0.36f, "#3A3A3CFF", "#E5E5EAFF", timer_cancel);
        glass_button(view, card, timer_paused() ? app.iconPlay : app.iconPause, rightButton, b, b * 0.42f, kOrangeText, "#000000FF", timer_toggle);
    }
    else
    {
        glass_button(view, card, app.iconTimer, leftButton, b, b * 0.42f, "#3A3A3CFF", "#E5E5EAFF", timer_next_favourite);
        glass_button(view, card, app.iconPlay, rightButton, b, b * 0.42f, kOrangeText, "#000000FF", timer_toggle);
    }
}

// Chrono : même cadran (une graduation par seconde), temps au centre.
void widget_stopwatch(UiWindowContext& view, entt::entity card, glm::vec2 size)
{
    const glm::vec2 c { size.x * 0.5f, size.y * 0.5f };
    const float radius = size.x * 0.41f;
    const bool running = app.stopwatch.running();
    const bool hasTime = app.stopwatch.elapsed_ms() > 0;
    tick_dial(view, card, c, radius, stopwatch_lit(), false);
    app.standbyShown[2] = sf(stopwatch_text(), eMedium);
    app.standbyStopwatchText = sf_text(view, card, stopwatch_text(), eMedium, size.x * 0.115f, "#FFFFFFFF", UiAlignment::eTopCenter,
        { 0.0f, c.y - size.x * 0.1f }).entity();
    const std::string label = app.laps.empty() ? upper(tr("Chrono")) : upper(tr("Tour")) + " " + std::to_string(app.laps.size() + 1);
    sf_text(view, card, label, eMedium, 11.5f, kOrangeText, UiAlignment::eTopCenter, { 0.0f, c.y + size.x * 0.07f });
    corner_badge(view, card, size, app.iconStopwatch);
    const float b = size.x * 0.17f;
    const glm::vec2 leftButton { size.x * 0.12f, size.y * 0.86f };
    const glm::vec2 rightButton { size.x * 0.88f, size.y * 0.86f };
    if (running || hasTime)
    {
        // En marche : tour (drapeau) ; à l'arrêt : remise à zéro (×).
        glass_button(view, card, running ? app.iconStopwatch : app.iconClose, leftButton, b, b * 0.4f, "#3A3A3CFF", "#E5E5EAFF",
            stopwatch_lap_or_reset);
    }
    glass_button(view, card, running ? app.iconPause : app.iconPlay, rightButton, b, b * 0.42f, kOrangeText, "#000000FF", stopwatch_toggle);
}

void build_widget(UiWindowContext& view, int id, entt::entity card, glm::vec2 size)
{
    switch (id)
    {
    case eClock: widget_clock(view, card, size); break;
    case eDate: widget_date(view, card, size); break;
    case eWeather: widget_weather(view, card, size); break;
    case eMedia: widget_media(view, card, size); break;
    case eTimerW: widget_timer(view, card, size); break;
    default: widget_stopwatch(view, card, size); break;
    }
}

// Un côté de la veille : tous les widgets, l'un après l'autre (molette ou
// points). Les points sont centrés dans la marge, à l'extérieur de la carte.
void widget_stack(UiWindowContext& view, glm::vec4 r, int side, float margin)
{
    const int count = eWidgetCount;
    int& page = stack_page(side);
    page = std::clamp(page, 0, count - 1);
    const bool black = page == eTimerW || page == eStopwatchW; // minuteur et chrono : fond noir comme StandBy
    // Cartes translucides : le verre de l'îlot passe à travers.
    const std::string fill = black ? std::string("#00000066") : (app.settings.lightTheme ? std::string("#0000000F") : std::string("#FFFFFF14"));
    const entt::entity card = iblock(view, fill, 30.0f)
        .at(UiAlignment::eTopLeft).offset(r.x, r.y).size(r.z, r.w).layer(2).entity();
    ScrollInputComponent scroll {};
    scroll.minOffset = -1.0e6f; // sinon le moteur bloque le défilement à 0
    scroll.maxOffset = 1.0e6f;
    scroll.onScroll = [side, count](const ScrollInputEvent& event) {
        if (std::abs(event.offsetY) < 0.01) return;
        // Pas plus d'un changement à la fois pendant l'animation.
        if (slideStart[side] >= 0.0 && now_seconds() - slideStart[side] < kSlideTime * 0.6) return;
        const bool next = event.offsetY < 0.0;
        change_page(side, (stack_page(side) + (next ? 1 : count - 1)) % count, next ? 1 : -1);
    };
    view.ui.registry().emplace_or_replace<ScrollInputComponent>(card, std::move(scroll));
    // Le contenu vit dans une boîte découpée par la carte, qui glisse.
    view.ui.scene().enable_mask(card, false);
    slideHeight[side] = r.w;
    const entt::entity box = view.block("#00000000", 30.0f).inside(card).at(UiAlignment::eTopLeft)
        .offset(0.0f, slide_offset(side)).size(r.z, r.w).layer(2).entity();
    slideBox[side] = box;
    cardOrigin = { r.x, r.y };
    build_widget(view, page, box, { r.z, r.w });

    // Points : le point actif est allongé ; la colonne entière reste centrée.
    const float dot = 5.0f;
    const float active = 12.0f;
    const float gap = 5.0f;
    const float total = dot * static_cast<float>(count - 1) + active + gap * static_cast<float>(count - 1);
    const float cx = side == 0 ? margin * 0.5f : r.x + r.z + margin * 0.5f;
    float y = r.y + (r.w - total) * 0.5f;
    for (int i = 0; i < count; ++i)
    {
        const bool on = i == page;
        const float h = on ? active : dot;
        UiButtonOptions options = pill_button("#00000000", colours::fg(0x1F), colours::text());
        options.cornerRadius = 6.0f;
        const int value = i;
        options.onClick = [side, value](const PointerInputEvent&) {
            if (value != stack_page(side)) change_page(side, value, value > stack_page(side) ? 1 : -1);
        };
        const glm::vec2 hit { 12.0f, h + gap };
        const UiControlHandle button = ui_create_text_button(view.ui, view.fontAtlas, "", hit, 4, 0, std::move(options));
        view.ui.place(button.root).inside(app.island).at(UiAlignment::eTopLeft)
            .offset(cx - hit.x * 0.5f, y - gap * 0.5f).size(hit).layer(4);
        block_in(view, app.island, on ? colours::fg(0xE6) : colours::fg(0x4D), dot * 0.5f, UiAlignment::eTopLeft,
            { cx - dot * 0.5f, y }, { dot, h }, 5);
        y += h + gap;
    }
}
} // namespace

void open_settings()
{
    app.lastTab = app.tab;
    app.settingsPage = 0;
    app.tab = Tab::eSettings;
    app.rebuildRequested = true;
}

// ------------------------------------------------------------- compact ---
void build_compact_mode(UiWindowContext& view)
{
    load_icons(view);
    app.standbyTimerText = app.standbyStopwatchText = app.standbyClockText = entt::null;
    const glm::vec2 size = sizes::kCompactModeSize;
    // Colonne de gauche : minuteur, chrono, réglages.
    const auto pick = [](int value) {
        return [value](const PointerInputEvent&) { compactWidget = value; app.rebuildRequested = true; };
    };
    icon_button(view, app.iconTimer, compactWidget == 0, true, UiAlignment::eTopLeft, { 14.0f, 12.0f }, pick(0), 28.0f, 16.0f);
    icon_button(view, app.iconStopwatch, compactWidget == 1, true, UiAlignment::eTopLeft, { 14.0f, 44.0f }, pick(1), 28.0f, 16.0f);
    icon_button(view, app.iconSettings, false, true, UiAlignment::eTopLeft, { 14.0f, 76.0f },
        [](const PointerInputEvent&) { open_settings(); }, 28.0f, 16.0f);

    // Milieu : la musique, avec le visualiseur sur la ligne des commandes.
    const float zone = 190.0f; // partie droite (minuteur / chrono)
    const glm::vec4 media { 56.0f, 18.0f, size.x - 56.0f - zone - 14.0f, size.y - 36.0f };
    media_block(view, app.island, media, false);
    if (media_active()) media_visualiser(view, zone + 22.0f, media.y + media.w - 14.0f, 14.0f, 2.6f, 2.2f);

    // Droite, façon Apple : anneau avec lecture/pause au centre, temps en
    // grands chiffres fins à côté, état en dessous ; × pour annuler.
    const entt::entity area = iblock(view, "#00000000", 0.0f).at(UiAlignment::eTopRight)
        .offset(-12.0f, 0.0f).size(zone, size.y).layer(2).entity();
    block_in(view, app.island, colours::fg(0x14), 0.0f, UiAlignment::eTopRight, { -(zone + 10.0f), 24.0f }, { 1.0f, size.y - 48.0f });
    const float d = 54.0f;
    const glm::vec2 centre { 14.0f + d * 0.5f, size.y * 0.5f };
    if (compactWidget == 0)
    {
        const bool active = app.timer.active();
        const bool running = active && !timer_paused();
        ring(view, area, centre, d, 4.5f, timer_fraction(), Bubble::eTimer, kOrangeText);
        frame_icon(view, area, running ? app.iconPause : app.iconPlay, centre, 40.0f, 16.0f, true, timer_toggle,
            "#00000000", kOrangeText);
        app.standbyShown[1] = timer_text();
        app.standbyTimerText = text_in(view, area, app.standbyShown[1], 30.0f, colours::text(), UiAlignment::eTopLeft,
            { d + 26.0f, centre.y - 26.0f }, 300.0f).entity();
        text_in(view, area, tr(active && timer_paused() ? "En pause" : "Minuteur"), 11.5f, colours::secondary(),
            UiAlignment::eTopLeft, { d + 28.0f, centre.y + 12.0f }, 500.0f);
        if (active)
        {
            frame_icon(view, area, app.iconClose, { zone - 14.0f, centre.y + 19.0f }, 22.0f, 9.0f, true, timer_cancel,
                colours::fg(0x1F));
        }
    }
    else
    {
        const bool running = app.stopwatch.running();
        const bool hasTime = app.stopwatch.elapsed_ms() > 0;
        ring(view, area, centre, d, 4.5f, static_cast<float>(app.stopwatch.elapsed_ms() % 60000) / 60000.0f,
            Bubble::eStopwatch, running ? std::string(kGreenText) : colours::fg(0x80));
        frame_icon(view, area, running ? app.iconPause : app.iconPlay, centre, 40.0f, 16.0f, true, stopwatch_toggle,
            "#00000000", running ? std::string(kGreenText) : colours::text());
        app.standbyShown[2] = stopwatch_text();
        app.standbyStopwatchText = text_in(view, area, app.standbyShown[2], 25.0f, colours::text(), UiAlignment::eTopLeft,
            { d + 26.0f, centre.y - 22.0f }, 300.0f).entity();
        text_in(view, area, tr(!running && hasTime ? "En pause" : "Chrono"), 11.5f,
            colours::secondary(), UiAlignment::eTopLeft, { d + 28.0f, centre.y + 12.0f }, 500.0f);
        if (!running && hasTime)
        {
            frame_icon(view, area, app.iconClose, { zone - 14.0f, centre.y + 19.0f }, 22.0f, 9.0f, true,
                stopwatch_lap_or_reset, colours::fg(0x1F));
        }
    }
}

// -------------------------------------------------------------- veille ---
void build_standby(UiWindowContext& view)
{
    load_icons(view);
    app.standbyTimerText = app.standbyStopwatchText = app.standbyClockText = entt::null;
    const glm::vec2 size = sizes::kStandbySize;
    clockTexts.clear();
    dials.clear();
    // La police des widgets se charge au premier affichage : on redessine
    // une fois qu'elle est prête (sinon les tailles mesurées sont fausses).
    if (!view.fontAtlas.covers_text(sf("0123456789:", eCondensed) + sf("0123456789", eLight)))
    {
        app.rebuildAt = now_seconds() + 0.12;
    }
    mediaFill = mediaElapsed = mediaRemaining = entt::null;
    const float pad = 18.0f;
    const float middle = 32.0f; // colonne centrale (réglages, en haut)
    const float w = (size.x - pad * 2.0f - middle) * 0.5f;
    const float h = size.y - pad * 2.0f;
    widget_stack(view, { pad, pad, w, h }, 0, pad);
    widget_stack(view, { pad + w + middle, pad, w, h }, 1, pad);
    icon_button(view, app.iconSettings, false, true, UiAlignment::eTopCenter, { 0.0f, pad },
        [](const PointerInputEvent&) { open_settings(); }, 28.0f, 15.0f);
}

// Horloge, minuteur et chrono avancent sans tout redessiner ; appui long sur
// un widget : modifier la pile ; nouvelle météo : on redessine.
void modes_update()
{
    if (weather_changed() && standby_view() && app.mode == IslandMode::eExpanded) app.rebuildRequested = true;
    if (!app.scene || !app.font || app.mode != IslandMode::eExpanded || app.tab == Tab::eSettings) return;
    entt::registry& registry = app.scene->registry();
    const auto refresh = [&](entt::entity entity, std::string& shown, const std::string& value) {
        if (entity == entt::null || !registry.valid(entity) || value == shown) return;
        set_text_entity(*app.scene, *app.font, entity, value);
        shown = value;
    };
    const std::string time = sf(clock_text(), eBold);
    if (time != app.standbyShown[0])
    {
        for (entt::entity e : clockTexts)
            if (registry.valid(e)) set_text_entity(*app.scene, *app.font, e, time);
        app.standbyShown[0] = time;
    }
    // L'horloge (images) se redessine à chaque nouvelle minute.
    if (standby_view() && clockMinuteShown >= 0 && local_now().tm_min != clockMinuteShown)
    {
        clockMinuteShown = -1;
        app.rebuildRequested = true;
    }
    // Même police qu'à la construction (sinon les chiffres changent de police).
    const bool standby = standby_view();
    refresh(app.standbyTimerText, app.standbyShown[1], standby ? sf(timer_text(), eMedium) : timer_text());
    refresh(app.standbyStopwatchText, app.standbyShown[2], standby ? sf(stopwatch_text(), eMedium) : stopwatch_text());
    // Défilement des widgets.
    for (int side = 0; side < 2; ++side)
    {
        if (slideStart[side] < 0.0 || slideBox[side] == entt::null || !registry.valid(slideBox[side])) continue;
        if (Layout2DComponent* layout = registry.try_get<Layout2DComponent>(slideBox[side]))
        {
            layout->offset = scaled_offset(0.0f, slide_offset(side), app.layoutScale);
            app.scene->mark_dirty(); // la boîte et tout son contenu
        }
        if (now_seconds() - slideStart[side] >= kSlideTime) slideStart[side] = -1.0;
    }
    // Graduations allumées.
    for (Dial& dial : dials)
    {
        const int lit = dial.timer ? (app.timer.active() ? timer_lit() : 60) : stopwatch_lit();
        if (lit == dial.lit) continue;
        for (int i = 0; i < static_cast<int>(dial.ticks.size()); ++i)
        {
            const bool on = i < lit;
            if (on == (i < dial.lit)) continue;
            for (entt::entity part : dial.ticks[static_cast<std::size_t>(i)])
            {
                if (!registry.valid(part)) continue;
                if (ShapeStyleComponent* style = registry.try_get<ShapeStyleComponent>(part))
                {
                    style->set_color(rgba(on ? kTickOn : kTickOff));
                    app.scene->mark_dirty(part);
                }
            }
        }
        dial.lit = lit;
    }
    // Barre de progression du lecteur.
    if (mediaFill != entt::null && registry.valid(mediaFill) && media_active())
    {
        const MediaSessionSnapshot& snap = app.mediaSnapshot;
        const std::int64_t duration = snap.durationMilliseconds;
        const std::int64_t position = current_position_ms();
        const float fraction = duration > 0 ? std::clamp(static_cast<float>(position) / static_cast<float>(duration), 0.0f, 1.0f) : 0.0f;
        if (Layout2DComponent* layout = registry.try_get<Layout2DComponent>(mediaFill))
        {
            const glm::vec2 sz = scaled_size(std::max(mediaBarWidth * fraction, 6.0f), 6.0f, app.layoutScale);
            if (std::abs(layout->size.x - sz.x) > 0.25f) { layout->size = sz; app.scene->mark_dirty(mediaFill); }
        }
        refresh(mediaElapsed, mediaShownElapsed, format_ms(position, false));
        refresh(mediaRemaining, mediaShownRemaining, format_ms(std::max<std::int64_t>(duration - position, 0), true));
    }
}
