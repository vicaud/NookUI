// Tout ce qui est dessiné : la pilule, les onglets et chaque page.
#include "app.h"

#include <filesystem>
#include <fstream>
#include "widgets.h"

#include <vibranceUI/ui/glass.h>
#include <vibranceUI/ui/liquid_controls.h>

#include <cstdio>
#include <functional>
#include <utility>

#if defined(_WIN32)
#include <windows.h>
#endif

App app;

// ----------------------------------------------------------------- outils ---
double now_seconds()
{
    using namespace std::chrono;
    return duration<double>(steady_clock::now().time_since_epoch()).count();
}

std::string format_stopwatch(long long ms)
{
    char buffer[32];
    std::snprintf(buffer, sizeof(buffer), "%02lld:%02lld.%02lld",
        ms / 60000, (ms / 1000) % 60, (ms / 10) % 100);
    return buffer;
}

std::string timer_text()
{
    const CountdownTimerSnapshot snap = app.timer.snapshot(now_seconds());
    // Toujours en minutes, même au-delà d'une heure (ex. 120:00).
    const std::uint32_t total = snap.active() ? snap.remainingSeconds : snap.selectedSeconds;
    char buffer[16];
    std::snprintf(buffer, sizeof(buffer), "%u:%02u", total / 60u, total % 60u);
    return buffer;
}

// Grand affichage du minuteur : deux-points aéré « 15 : 00 », comme Vibrance.
std::string timer_display_text()
{
    std::string text = timer_text();
    if (const std::size_t colon = text.find(':'); colon != std::string::npos) text.replace(colon, 1, " : ");
    return text;
}

bool activity_running()
{
    return stopwatch_active() || app.timer.active();
}

std::string compact_activity_text()
{
    // Le minuteur passe en priorité, comme dans Vibrance.
    if (app.timer.active()) return timer_text();
    if (stopwatch_active())
    {
        const long long ms = app.stopwatch.elapsed_ms();
        char buffer[32];
        std::snprintf(buffer, sizeof(buffer), "%02lld:%02lld", ms / 60000, (ms / 1000) % 60);
        return buffer;
    }
    return {};
}

constexpr std::size_t kMaxVisibleLaps = 3;

// Tout le contenu est placé dans la forme noire de l'îlot.
UiPlacement itext(UiWindowContext& view, std::string value, float size, std::string_view colour)
{
    UiPlacement placement = view.text(std::move(value), size, colour);
    placement.inside(app.island);
    return placement;
}

// Graisse du texte : la police de base est le Segoe UI normal (comme Vibrance),
// le gras est obtenu en épaississant le tracé MSDF.
UiPlacement weight(UiWindowContext& view, UiPlacement placement, float fontWeight)
{
    const entt::entity entity = placement.entity();
    entt::registry& registry = view.ui.registry();
    if (registry.valid(entity))
    {
        TextStyleComponent& style = registry.get_or_emplace<TextStyleComponent>(entity);
        style.set_font_weight(fontWeight);
        view.ui.scene().mark_dirty(entity);
    }
    return placement;
}

// Resserre les espaces d'un texte (le « 15 : 00 » du minuteur, comme Vibrance).
UiPlacement tighten_spaces(UiWindowContext& view, UiPlacement placement, float pixels)
{
    const entt::entity entity = placement.entity();
    entt::registry& registry = view.ui.registry();
    if (registry.valid(entity) && registry.all_of<TextComponent>(entity))
    {
        TextLayout2DComponent& layout = registry.get_or_emplace<TextLayout2DComponent>(entity);
        layout.options.wordSpacing = -scaled_scalar(pixels, view.ui.scale());
        apply_font_layout(view.fontAtlas, registry, entity);
        view.ui.scene().mark_dirty(entity);
    }
    return placement;
}

UiPlacement iblock(UiWindowContext& view, std::string_view colour, float radius)
{
    UiPlacement placement = view.block(colour, radius);
    placement.inside(app.island);
    return placement;
}

UiButtonOptions pill_button(std::string_view fill, std::string_view hover, std::string_view text)
{
    UiButtonOptions options {};
    // Le nouveau moteur dessine les boutons en « squircle » par défaut, ce qui
    // les rend presque carrés : on revient à de vrais arrondis.
    options.primitive = Renderer2DPrimitive::eRoundedRectangle;
    options.squircleAmount = 0.0f;
    options.squirclePower = 2.0f;
    options.cornerRadius = 19.0f;
    options.fontSize = 15.0f;
    options.textColor = std::string(text);
    options.backgroundColor = std::string(fill);
    options.hoveredBackgroundColor = std::string(hover);
    options.pressedBackgroundColor = std::string(hover);
    options.outlineColor = "#00000000";
    options.hoveredOutlineColor = "#00000000";
    options.pressedOutlineColor = "#00000000";
    options.outlineWidth = 0.0f;
    options.hoveredOutlineWidth = 0.0f;
    options.pressedOutlineWidth = 0.0f;
    return options;
}

UiButtonOptions disabled_look(UiButtonOptions options, bool enabled)
{
    options.enabled = enabled;
    options.disabledBackgroundColor = colours::fg(0x0D);
    options.disabledOutlineColor = "#00000000";
    options.disabledOutlineWidth = 0.0f;
    if (!enabled) options.textColor = colours::fg(0x4D);
    return options;
}

void add_button(UiWindowContext& view, const char* label, glm::vec2 size,
    UiAlignment alignment, glm::vec2 offset, UiButtonOptions options)
{
    // Jamais de « … » : le bouton s'élargit si son texte (traduit) est plus long.
    if (label && *label)
    {
        size.x = std::max(size.x, std::ceil(ui_text_width(view.fontAtlas, label, options.fontSize)) + 28.0f);
    }
    const UiControlHandle button = ui_create_text_button(
        view.ui, view.fontAtlas, label, size, 2, 0, std::move(options));
    view.ui.place(button.root).inside(app.island)
        .at(alignment).offset(offset).size(size).layer(2);
    if (button.label != entt::null) weight(view, view.ui.place(button.label), 600.0f);
}

entt::entity big_time(UiWindowContext& view, std::string text, std::string_view colour)
{
    app.shownLiveText = std::move(text);
    return itext(view, app.shownLiveText, 46.0f, colour)
        .at(UiAlignment::eMiddleLeft).offset(22.0f, -4.0f).layer(2).entity();
}

// ------------------------------------------------------------- la pilule ---
void build_compact(UiWindowContext& view)
{
    load_icons(view);
    if (banner_active())
    {
        build_banner(view);
        return;
    }
    // Ne pas déranger : petite lune à gauche.
    if (app.doNotDisturb)
    {
        // À côté de la pochette, ou après la pastille du minuteur.
        const float x = media_active() ? (app.settings.artInPill ? 45.0f : 14.0f) : (compact_activity_text().empty() ? 14.0f : 34.0f);
        draw_moon(view, x, static_cast<float>(sizes::kCompactHeight) * 0.5f, 11.0f);
    }
    const std::string text = compact_activity_text();
    if (text.empty() || media_active())
    {
        // Pas de minuteur ni de chrono : la musique en cours, sinon pilule vide.
        // (Minuteur + musique : la musique ici, le minuteur dans sa bulle.)
        if (media_active()) build_media_compact(view);
        return;
    }
    // Pastille orange à gauche, temps à droite.
    iblock(view, colours::accent(), 6.0f)
        .at(UiAlignment::eMiddleLeft).offset(16.0f, 0.0f).size(12.0f, 12.0f).layer(2);
    app.shownLiveText = text;
    app.liveText = weight(view, itext(view, app.shownLiveText, 17.0f, colours::accent())
        .at(UiAlignment::eMiddleRight).offset(-18.0f, 0.0f).layer(2), 600.0f).entity();
}

// ------------------------------------------------------- forme de l'îlot ---
// La forme noire : coins « squircle » mesurés sur Vibrance, qui deviennent
// des demi-cercles parfaits quand l'îlot se replie en pilule.
namespace
{
bool glass_settled()
{
    // Le vrai verre flouté (fourni par Windows) n'est posé qu'une fois l'îlot
    // arrivé : pendant le mouvement, il serait décalé d'une image ou deux.
    // Acrylique : le flou en direct de Windows (module de composition), posé
    // en permanence sous la forme, pendant l'animation comme à l'arrêt : il
    // ne change donc jamais d'aspect.
    return app.composition && app.settings.glass;
}

// Opacité du fond de l'îlot tout en bas, selon le curseur « intensité du
// verre » (réglage par défaut : 17 % comme Vibrance).
float glass_bottom_alpha_impl()
{
    return 0.6f * (1.0f - std::clamp(app.settings.glassStrength, 0.0f, 1.0f));
}

float smooth(float edge0, float edge1, float x)
{
    const float t = std::clamp((x - edge0) / (edge1 - edge0), 0.0f, 1.0f);
    return t * t * (3.0f - 2.0f * t);
}

// À quel point l'îlot est « ouvert » (0 pilule, 1 ouvert), d'après sa seule
// hauteur : changer d'onglet (donc de taille) ne change pas son apparence.
float island_openness()
{
    const float compact = compact_height();
    return smooth(compact, std::max(110.0f, compact + 40.0f), app.shapeHeight);
}
} // namespace

float glass_bottom_alpha()
{
    return glass_bottom_alpha_impl();
}

float island_fill_alpha(float y)
{
    // Opacité du noir de l'îlot à la hauteur y (pour fondre des éléments
    // noirs, comme les bords des titres qui défilent, dans le verre).
    if (!glass_settled()) return 1.0f;
    const float f = std::clamp((y / std::max(app.shapeHeight, 1.0f) - sizes::kGlassStart) /
        (1.0f - sizes::kGlassStart), 0.0f, 1.0f);
    const float open = island_openness();
    return 1.0f + (glass_bottom_alpha() - 1.0f) * f * open;
}

// Hauteur dont la forme dépasse au-dessus de l'écran en mode dock.
float dock_overflow()
{
    return dock_active() ? island_corner(false).radius + 6.0f : 0.0f;
}

// Raccords incurvés de l'encoche, de chaque côté du bord du haut : un quart
// d'anneau dont le bord intérieur forme la courbe creuse ; le reste de
// l'anneau tombe hors de l'écran ou sous la forme.
void dock_ears(UiWindowContext& view)
{
    const float f = dock_flare();
    if (f < 0.5f) return;
    const glm::vec3 base = colours::island_rgb();
    const float outer = f * 1.6f;
    const float centreX = app.shapeWidth * 0.5f + f; // depuis le milieu
    for (int side = -1; side <= 1; side += 2)
    {
        const entt::entity ear = view.block("#00000000", 0.0f).at(UiAlignment::eTopCenter)
            .offset(static_cast<float>(side) * centreX, island_top() + f - outer)
            .size(outer * 2.0f, outer * 2.0f).layer(0).entity();
        entt::registry& registry = view.ui.registry();
        if (ShapeComponent* shape = registry.try_get<ShapeComponent>(ear))
        {
            shape->primitive = Renderer2DPrimitive::eCircularProgress;
            shape->arcProgress = 0.25f;
            shape->arcThickness = scaled_scalar(outer - f, view.ui.scale());
            shape->arcStartAngleRadians = -1.57079632679f; // vers le haut
            shape->arcClockwise = side < 0;                // vers la forme
        }
        if (ShapeStyleComponent* style = registry.try_get<ShapeStyleComponent>(ear))
        {
#if defined(ISLAND_DEBUG_SHAPE)
            style->set_color(glm::vec4(0.0f, 1.0f, 0.0f, 1.0f));
#else
            style->set_color(glm::vec4(base, 1.0f));
#endif
        }
        registry.emplace_or_replace<InputTransparent2DComponent>(ear);
    }
}

// Liquid glass : un petit journal (%APPDATA%\\NookUI\\liquid.log) pour
// savoir pourquoi il ne s'active pas (version de Windows, fichiers absents...).
void liquid_glass_diagnostic()
{
#if defined(_WIN32)
    static int writes = 0;
    if (writes >= 2) return; // au démarrage, puis à la première demande de liquid glass
    ++writes;
    // Même dossier que les réglages (reglages.ini).
    const std::filesystem::path log = settings_path().parent_path() / L"liquid.log";
    std::error_code error;
    std::filesystem::create_directories(log.parent_path(), error);
    std::ofstream out(log.wstring().c_str(), std::ios::trunc);
    if (!out) return;
    using RtlGetVersionFn = LONG(WINAPI*)(OSVERSIONINFOW*);
    OSVERSIONINFOW version { sizeof(version) };
    if (auto fn = reinterpret_cast<RtlGetVersionFn>(GetProcAddress(GetModuleHandleW(L"ntdll.dll"), "RtlGetVersion"))) fn(&version);
    const auto folder = current_executable_path().parent_path();
    out << "NookUI " << kAppVersion << "\n";
    out << "Fond choisi : " << (app.settings.liquidGlass ? "Liquid (beta)" : (app.settings.glass ? "Acrylic / Blur" : "Solide")) << "\n";
    out << "Windows " << version.dwMajorVersion << "." << version.dwMinorVersion << " build " << version.dwBuildNumber << "\n";
    out << "Composition (verre) active : " << (app.composition ? "oui" : "non") << "\n";
    for (const char* file : { "liquid_glass_dwm_broker.exe", "liquid_glass_dwm_observer.exe", "vibrance_liquid_dwm_extension.dll",
             "dbghelp.dll", "symsrv.dll", "liquid_glass_win32.cso", "vibrance_win32_composition.dll" })
    {
        out << file << " : " << (std::filesystem::exists(folder / file) ? "present" : "ABSENT") << "\n";
    }
    out << "Dossier de l'app : " << folder.string() << "\n";
    out << "Moteur pret : " << (liquid_glass_backend_supported(LiquidGlassBackend::eWindowsCompositionShader) ? "oui" : "pas encore") << "\n";
#endif
}

// Forme du moteur : arrondi circulaire (pilule, animation, dock) ou squircle
// (îlot ouvert).
void apply_island_primitive(ShapeComponent& shape)
{
    const IslandCorner bottom = island_corner(false);
    if (dock_active())
    {
        shape.primitive = Renderer2DPrimitive::eRoundedRectangle;
        return;
    }
    shape.primitive = bottom.squircle > 0.5f ?
        Renderer2DPrimitive::eSquircle : Renderer2DPrimitive::eRoundedRectangle;
    shape.squircleAmount = 1.0f;
    shape.squirclePower = 4.0f;
}

// La forme de l'îlot, son verre, son liseré et son ombre : tout est dessiné
// dans la même image, donc tout bouge exactement ensemble.
void build_island_shape(UiWindowContext& view)
{
    const IslandCorner corner = island_corner(true);
#if defined(ISLAND_DEBUG_SHAPE)
    const std::string fill = "#FF0000FF";
#else
    const std::string fill = colours::island();
#endif
    const IslandCorner bottomCorner = island_corner(false);
    // En dock, la forme dépasse au-dessus de l'écran : son bord du haut est
    // coupé net par le bord de l'écran (pas de ligne claire, pas de coins).
    const float ext = dock_overflow();
    const entt::entity body = view.block(fill, dock_active() ? bottomCorner.radius : corner.radius)
        .at(UiAlignment::eTopCenter).offset(0.0f, island_top() - ext)
        .size(app.shapeWidth, app.shapeHeight + ext).layer(0).entity();
    entt::registry& registry = view.ui.registry();
    if (ShapeComponent* shape = registry.try_get<ShapeComponent>(body))
    {
        apply_island_primitive(*shape);
    }
    app.islandBody = body;
    shelf_attach_drop(registry, body); // Linux : dépôt de fichiers
    if (dock_active()) dock_ears(view);
    island_refresh_style();
}

// Couleurs, verre, liseré et ombre de la forme : appelé à chaque dessin, et
// directement quand on bouge un curseur des réglages (aperçu immédiat).
void island_refresh_style()
{
    if (!app.scene) return;
    entt::registry& registry = app.scene->registry();
    const entt::entity body = app.islandBody;
    if (body == entt::null || !registry.valid(body)) return;
    // Ouverture de 0 (pilule) à 1 (îlot ouvert), adoucie.
    const float open = island_openness();
    const bool glass = glass_settled();
#if defined(ISLAND_DEBUG_SHAPE)
    if (ShapeStyleComponent* style = registry.try_get<ShapeStyleComponent>(body)) style->set_color(glm::vec4(1, 0, 0, 1));
    app.scene->mark_dirty(body);
    return;
#endif
    if (ShapeStyleComponent* style = registry.try_get<ShapeStyleComponent>(body))
    {
        const glm::vec3 base = colours::island_rgb();
        if (glass)
        {
            // Comme Vibrance (mesuré sur ses captures) : fond opaque sur le
            // premier quart, puis de plus en plus transparent vers le bas, où
            // l'on voit le fond flouté. La pilule reste opaque.
            const float bottomAlpha = 1.0f + (glass_bottom_alpha() - 1.0f) * open;
            // Liquid : pilule et mouvements en noir (masque les à-coups du
            // verre) ; une fois arrêtée, le même fondu noir que l'Acrylic.
            // Liquid : intérieur presque noir comme Vibrance, le verre se voit
            // surtout sur les bords (réfraction).
            const float fillBottom = bottomAlpha;
            style->set_gradient(glm::vec4(base, 1.0f), glm::vec4(base, fillBottom),
                { 0.5f, sizes::kGlassStart }, { 0.5f, 1.0f });
            style->backdropBlurRadius = 0.0f;
        }
        else
        {
            style->set_color(glm::vec4(base, 1.0f));
            style->backdropBlurRadius = 0.0f;
        }
        // Liseré sur le bord de l'îlot ouvert (pas sur la pilule), comme
        // Vibrance : blanc à 20 % en sombre, noir à 8 % en clair.
        if (dock_active())
        {
            // Encoche : pas de liseré (il soulignerait le bord de l'écran).
            style->outlineColor = glm::vec4(0.0f);
            style->outlineWidth = 0.0f;
        }
        else
        {
        style->outlineColor = app.settings.lightTheme ?
            glm::vec4(0.0f, 0.0f, 0.0f, 0.08f * open) : glm::vec4(1.0f, 1.0f, 1.0f, 0.20f * open);
        style->outlineWidth = open > 0.01f ? scaled_scalar(1.5f, app.layoutScale) : 0.0f;
        }
    }
    if (app.composition && app.settings.shadow)
    {
        // Ombre portée dessinée avec l'îlot (mesurée sur Vibrance, renforcée ;
        // plus légère avec le thème clair).
        ShadowComponent shadow {};
        // En dock, comme l'encoche du Mac : aucune ombre fermée, une ombre
        // légère qui apparaît à l'ouverture.
        const float dockFactor = dock_active() ? 0.7f * open : 1.0f;
        shadow.color = glm::vec4(0.0f, 0.0f, 0.0f,
            (app.settings.lightTheme ? sizes::kShadowOpacity * 0.6f : sizes::kShadowOpacity) * dockFactor);
        shadow.offset = glm::vec2(0.0f);
        shadow.blurRadius = scaled_scalar(sizes::kShadowBlur, app.layoutScale);
        shadow.outsideOnly = true;
        registry.emplace_or_replace<ShadowComponent>(body, shadow);
    }
    else
    {
        registry.remove<ShadowComponent>(body);
    }
    if (glass && open > 0.02f)
    {
        // Le flou de Windows derrière l'îlot, qui suit exactement sa forme ;
        // ou le vrai liquid glass du moteur (bêta) quand il est disponible.
        SystemBackdropRegion region {};
        region.material = GlassMaterial::eSystemGlass;
        // Toujours demander le liquid glass quand il est choisi : c'est cette
        // demande qui lance l'assistant du moteur (autorisation administrateur) ;
        // en attendant qu'il soit prêt, le moteur garde lui-même un rendu de secours.
        // Liquid seulement une fois l'île arrêtée et ouverte : pendant les
        // animations (ouverture, changement d'onglet), l'Acrylic évite les
        // clignotements de la zone de verre redéfinie à chaque image.
        if (app.settings.liquidGlass)
        {
            // Même demande que ui_apply_glass_material() du moteur (matériau
            // « liquid » + composant LiquidGlass sur la forme).
            region.material = GlassMaterial::eLiquid;
            region.clipRawBackdropToShape = true;
            region.liquidTint = SystemBackdropColor { 213.0f / 255.0f, 231.0f / 255.0f, 1.0f, 0.0f };
#if defined(_WIN32)
            constexpr LiquidGlassBackend kLiquidBackend = LiquidGlassBackend::eWindowsCompositionShader;
#else
            // macOS : verre liquide natif d'Apple (NSGlassEffectView, macOS 26+).
            const LiquidGlassBackend kLiquidBackend = LiquidGlassBackend::eMacOSNative;
#endif
            region.liquidBackend = kLiquidBackend;
            LiquidGlassComponent liquid { GlassMaterial::eLiquid, kLiquidBackend };
            // Mêmes valeurs que ui_liquid_glass_options() de Vibrance aux réglages
            // par défaut (réfraction 0,70, flou 0,15, reflets 0,60, dispersion 0,35).
            const float refraction = std::clamp(app.settings.liquidRefraction, 0.0f, 1.0f); // linéaire sur toute la course
            const float rim = std::clamp(app.settings.liquidRim, 0.0f, 1.0f);
#if defined(_WIN32)
            // Indique au shader la teinte de la surface (noire) : c'est ce qui
            // donne les reflets de bord propres à Vibrance.
            ui_set_liquid_stroke_surface(*app.scene, body, glm::vec4(0.0f, 0.0f, 0.0f, 1.0f), glm::vec4(0.0f, 0.0f, 0.0f, 1.0f));
#endif
            liquid.refraction = refraction;
            liquid.blur = std::clamp(app.settings.liquidBlur, 0.0f, 1.0f); // défaut 0 : verre net comme Vibrance
            liquid.rim = rim;
            liquid.rimAnimated = app.settings.liquidRimAnimated; // défaut coupé (scintillement)
            liquid.dispersion = std::clamp(app.settings.liquidDispersion, 0.0f, 1.0f); // défaut 0 : sans dispersion chromatique : passe la plus coûteuse, animations plus fluides
            // Ne remplacer le composant que si un réglage change : le recréer à
            // chaque image provoquait de petits clignotements.
            const LiquidGlassComponent* current = registry.try_get<LiquidGlassComponent>(body);
            if (!current || current->refraction != liquid.refraction || current->rim != liquid.rim ||
                current->blur != liquid.blur || current->dispersion != liquid.dispersion || current->rimAnimated != liquid.rimAnimated)
                registry.emplace_or_replace<LiquidGlassComponent>(body, liquid);
            static bool requested = false;
            if (!requested) { requested = true; liquid_glass_diagnostic(); }
            region.liquidRefraction = refraction;
            region.liquidBlur = liquid.blur;
            region.liquidRim = rim;
            region.liquidRimAnimated = liquid.rimAnimated;
            region.liquidDispersion = liquid.dispersion;
        }
#if defined(__APPLE__)
        // macOS : flou du système (NSVisualEffectView) ou verre liquide natif.
        region.provider = SystemBackdropProvider::eDesktopCompositor;
#else
        region.provider = SystemBackdropProvider::eEngine;
#endif
        region.deriveShapeFromEntity = true;
        region.blurRadius = sizes::kGlassBlur;
        region.saturation = 1.0f;
        region.tint = SystemBackdropColor { 1.0f, 1.0f, 1.0f, 0.0f };
        if (region.material == GlassMaterial::eLiquid)
        {
            region.blurRadius = sizes::kGlassBlur * std::clamp(app.settings.liquidBlur, 0.0f, 1.0f); // défaut 0 : net comme Vibrance
            region.tint = SystemBackdropColor { 1.0f, 1.0f, 1.0f, std::clamp(app.settings.liquidTint, 0.0f, 0.5f) };
            region.saturation = std::clamp(app.settings.liquidSaturation, 0.0f, 2.0f);
        }
        // Même principe : la forme suit l'entité toute seule, inutile de
        // redéclarer la zone de verre à chaque image d'animation.
        static SystemBackdropRegion lastRegion {};
        static bool haveLast = false;
        const bool same = haveLast && registry.all_of<SystemBackdropComponent>(body) &&
            lastRegion.material == region.material && lastRegion.liquidRefraction == region.liquidRefraction &&
            lastRegion.liquidRim == region.liquidRim && lastRegion.blurRadius == region.blurRadius &&
            lastRegion.liquidBlur == region.liquidBlur && lastRegion.liquidDispersion == region.liquidDispersion &&
            lastRegion.liquidRimAnimated == region.liquidRimAnimated && lastRegion.tint.alpha == region.tint.alpha &&
            lastRegion.saturation == region.saturation;
        if (!same)
        {
            registry.emplace_or_replace<SystemBackdropComponent>(body, SystemBackdropComponent { region });
            lastRegion = region;
            haveLast = true;
        }
    }
    else
    {
        registry.remove<SystemBackdropComponent>(body);
    }
    if (!(glass && open > 0.02f && app.settings.liquidGlass)) { registry.remove<LiquidGlassComponent>(body); registry.remove<LiquidGlassStrokeSurfaceComponent>(body); }
    app.scene->mark_dirty(body);
}

namespace
{
// Cadre du contenu : il est mis en page à la taille finale (layout), puis
// réduit/agrandi, estompé et flouté avec la forme pendant l'animation, et
// découpé par elle. Ainsi tout arrive en même temps que l'îlot.
entt::entity content_frame(UiWindowContext& view, entt::entity clip, glm::vec2 layout,
    float scale, float opacity)
{
    const entt::entity frame = view.block("#00000000", 0.0f)
        .inside(clip).at(UiAlignment::eTopCenter).offset(0.0f, app.clipOverflow)
        .size(layout.x, layout.y).layer(1).entity();
    InteractiveVisual2DComponent visual {};
    visual.affectSelf = true;
    visual.inheritToChildren = true;
    visual.scale = glm::vec2(scale);
    visual.scaleOrigin = scaled_offset(static_cast<float>(sizes::kWindowWidth) * 0.5f,
        island_top(), view.ui.scale());
    visual.opacity = opacity;
    visual.blurRadius = scaled_scalar((1.0f - opacity) * 6.0f, view.ui.scale());
    view.ui.registry().emplace_or_replace<InteractiveVisual2DComponent>(frame, visual);
    return frame;
}
} // namespace

// -------------------------------------------------------------- en-tête ---
void load_icons(UiWindowContext& view)
{
    if (app.iconsLoaded) return;
    app.iconsLoaded = true;
    const auto folder = current_executable_path().parent_path() / "assets" / "icons";
    Media2DLoadOptions options {};
    options.rasterWidth = 96;
    options.rasterHeight = 96;
    app.iconMusic = view.engine.load_media_2d(folder / "music.png", options);
    app.iconTimer = view.engine.load_media_2d(folder / "timer.png", options);
    app.iconStopwatch = view.engine.load_media_2d(folder / "stopwatch.png", options);
    app.iconSettings = view.engine.load_media_2d(folder / "settings.png", options);
    app.iconPlay = view.engine.load_media_2d(folder / "play.png", options);
    app.iconPause = view.engine.load_media_2d(folder / "pause.png", options);
    app.iconClose = view.engine.load_media_2d(folder / "close.png", options);
    app.iconPointer = view.engine.load_media_2d(folder / "pointer.png", options);
    app.iconPrevious = view.engine.load_media_2d(folder / "previous.png", options);
    app.iconNext = view.engine.load_media_2d(folder / "next.png", options);
    Media2DLoadOptions exact {};
    app.iconPlayBig = view.engine.load_media_2d(folder / "play_big.png", exact);
    app.iconPauseBig = view.engine.load_media_2d(folder / "pause_big.png", exact);
    app.iconPreviousBig = view.engine.load_media_2d(folder / "previous_big.png", exact);
    app.iconNextBig = view.engine.load_media_2d(folder / "next_big.png", exact);
    app.iconVolume = view.engine.load_media_2d(folder / "volume.png", options);
    app.iconVolumeLow = view.engine.load_media_2d(folder / "volume_low.png", options);
    app.iconShelf = view.engine.load_media_2d(folder / "shelf.png", options);
    app.iconChevronLeft = view.engine.load_media_2d(folder / "chevron_left.png", options);
    app.iconChevronRight = view.engine.load_media_2d(folder / "chevron_right.png", options);
}

// Un bouton rond avec une petite icône, comme les onglets de Vibrance.
void icon_button(UiWindowContext& view, Media2DHandle icon, bool selected, bool enabled,
    UiAlignment alignment, glm::vec2 offset, std::function<void(const PointerInputEvent&)> onClick,
    float size, float iconSize, std::string_view fill, std::string_view hover, std::string_view tint)
{
    UiButtonOptions options = pill_button(
        !fill.empty() ? std::string(fill) : (selected ? colours::fg(0x2E) : std::string("#00000000")),
        !hover.empty() ? std::string(hover) : (selected ? colours::fg(0x3D) : colours::fg(0x1A)),
        colours::text());
    options.cornerRadius = size * 0.5f;
    options.onClick = std::move(onClick);
    options.enabled = enabled;
    options.disabledBackgroundColor = "#00000000";
    options.disabledOutlineColor = "#00000000";
    options.disabledOutlineWidth = 0.0f;
    const UiControlHandle button = ui_create_text_button(
        view.ui, view.fontAtlas, "", { size, size }, 2, 0, std::move(options));
    view.ui.place(button.root).inside(app.island)
        .at(alignment).offset(offset).size(size, size).layer(2);

    if (!icon.valid()) return;
    const entt::entity image = view.ui.media(icon, { iconSize, iconSize });
    view.ui.place(image).inside(button.root)
        .at(UiAlignment::eCenter).size(iconSize, iconSize).layer(3);
    ui_tint_icon_media(view.ui.scene(), image,
        !tint.empty() ? std::string(tint) : (selected ? colours::fg(0xFF) : (enabled ? colours::fg(0xB3) : colours::fg(0x59))));
}

void build_header(UiWindowContext& view)
{
    load_icons(view);
    const auto select = [](Tab target) {
        return [target](const PointerInputEvent&) {
            if (app.tab != target)
            {
                if (target == Tab::eSettings && app.tab != Tab::eSettings)
                {
                    app.lastTab = app.tab;
                    app.settingsPage = 0;
                }
                app.tab = target;
                app.rebuildRequested = true;
            }
        };
    };
    // Onglets dans une capsule sombre, comme Vibrance.
    // Onglets collés dans une capsule ; l'onglet actif est un rond blanc,
    // icône noire (comme Vibrance).
    // Mesuré au pixel sur Vibrance : capsule de 31 de haut, ronds de 24
    // espacés de 28,5, centrés à 27,5 du haut ; l'actif en gris clair, icônes blanches.
    {
        const entt::entity capsule = iblock(view, colours::fg(0x1F), 15.5f).at(UiAlignment::eTopLeft)
            .offset(19.0f, 12.0f).size(110.0f, 31.0f).layer(1).entity();
        if (ShapeStyleComponent* st = view.ui.registry().try_get<ShapeStyleComponent>(capsule))
        {
            st->outlineColor = glm::vec4(1.0f, 1.0f, 1.0f, 0.10f);
            st->outlineWidth = 1.0f;
        }
    }
    const Tab tabs[] = { Tab::eMedia, Tab::eTimer, Tab::eStopwatch, Tab::eShelf };
    const Media2DHandle icons[] = { app.iconMusic, app.iconTimer, app.iconStopwatch, app.iconShelf };
    for (int i = 0; i < 4; ++i)
    {
        const bool on = app.tab == tabs[i];
        icon_button(view, icons[i], on, true, UiAlignment::eTopLeft, { 19.0f + 28.5f * static_cast<float>(i), 15.5f },
            select(tabs[i]), 24.0f, 14.0f, on ? colours::fg(0x33) : "#00000000", on ? colours::fg(0x40) : colours::fg(0x1A), "#FFFFFFFF");
    }
    if (!app.shelf.empty())
    {
        iblock(view, colours::accent(), 6.0f).at(UiAlignment::eTopLeft).offset(120.0f, 10.0f).size(12.0f, 12.0f).layer(4);
        weight(view, itext(view, std::to_string(std::min<std::size_t>(app.shelf.size(), 9)), 9.0f, "#000000FF")
            .at(UiAlignment::eTopLeft).offset(123.5f, 10.5f).layer(5), 700.0f);
    }

    // Réglages.
    icon_button(view, app.iconSettings, app.tab == Tab::eSettings, true,
        UiAlignment::eTopRight, { -17.5f, 14.5f }, select(Tab::eSettings), 26.0f, 17.0f);
}

// -------------------------------------------------------------- chrono ---
void build_stopwatch(UiWindowContext& view)
{
    app.liveText = big_time(view, format_stopwatch(app.stopwatch.elapsed_ms()), colours::accent());

    const std::size_t count = app.laps.size();
    const std::size_t first = count > kMaxVisibleLaps ? count - kMaxVisibleLaps : 0;
    float y = 50.0f;
    for (std::size_t i = count; i > first; --i)
    {
        const std::string line = std::string(tr("Tour")) + " " + std::to_string(i) + "   " + format_stopwatch(app.laps[i - 1]);
        itext(view, line, 13.0f, i == count ? colours::fg(0xE6) : colours::muted())
            .at(UiAlignment::eTopRight).offset(-22.0f, y).layer(2);
        y += 20.0f;
    }

    const bool running = app.stopwatch.running();
    const bool hasTime = app.stopwatch.elapsed_ms() > 0;

    UiButtonOptions main = pill_button(colours::accent_soft(), colours::accent_soft_hover(), colours::accent());
    main.onClick = [](const PointerInputEvent&) {
        if (app.stopwatch.running()) app.stopwatch.stop();
        else app.stopwatch.start();
        app.rebuildRequested = true;
    };
    add_button(view, running ? tr("Pause") : (hasTime ? tr("Reprendre") : tr("D\xC3\xA9marrer")),
        { 132.0f, 38.0f }, UiAlignment::eBottomLeft, { 22.0f, -18.0f }, std::move(main));

    UiButtonOptions lap = pill_button(colours::fg(0x1F), colours::fg(0x33), colours::text());
    lap.onClick = [](const PointerInputEvent&) {
        if (!app.stopwatch.running()) return;
        const long long now = app.stopwatch.elapsed_ms();
        app.laps.push_back(now - app.lastLapMark);
        app.lastLapMark = now;
        app.rebuildRequested = true;
    };
    add_button(view, tr("Tour"), { 92.0f, 38.0f }, UiAlignment::eBottomLeft, { 164.0f, -18.0f },
        disabled_look(std::move(lap), running));

    UiButtonOptions reset = pill_button(colours::fg(0x1F), colours::fg(0x33), colours::text());
    reset.onClick = [](const PointerInputEvent&) {
        app.stopwatch.reset();
        app.laps.clear();
        app.lastLapMark = 0;
        app.rebuildRequested = true;
    };
    add_button(view, tr("R\xC3\xA9initialiser"), { 132.0f, 38.0f }, UiAlignment::eBottomRight, { -22.0f, -18.0f },
        disabled_look(std::move(reset), !running && hasTime));
}
// ----------------------------------------------------- point d'entrée ---
// ------------------------------------------------- bulles de la pilule ---
// Quand la pilule montre déjà quelque chose (la musique, ou le minuteur), les
// autres activités en cours (minuteur, chrono) apparaissent dans de petites
// bulles rondes à droite, comme sur iPhone.
bool stopwatch_active()
{
    return app.stopwatch.running() || app.stopwatch.elapsed_ms() > 0;
}

std::vector<Bubble> island_bubbles()
{
    std::vector<Bubble> bubbles;
    const bool timer = app.timer.active();
    const bool stopwatch = stopwatch_active();
    if (media_active())
    {
        if (timer) bubbles.push_back(Bubble::eTimer);
        if (stopwatch) bubbles.push_back(Bubble::eStopwatch);
    }
    else if (timer && stopwatch)
    {
        bubbles.push_back(Bubble::eStopwatch); // la pilule montre le minuteur
    }
    return bubbles;
}

glm::vec4 bubble_rect(int index)
{
    const float diameter = compact_height();
    const float gap = 8.0f * compact_content_scale();
    const float x = static_cast<float>(sizes::kWindowWidth) * 0.5f + app.shapeWidth * 0.5f + gap +
        static_cast<float>(index) * (diameter + gap);
    return { x, island_top(), diameter, diameter };
}

namespace
{
float bubble_progress(Bubble bubble)
{
    if (bubble == Bubble::eTimer)
    {
        return std::clamp(app.timer.snapshot(now_seconds()).remainingFraction, 0.0f, 1.0f);
    }
    // Chrono : l'anneau fait le tour en une minute, comme une trotteuse.
    const long long ms = app.stopwatch.elapsed_ms();
    return static_cast<float>(ms % 60000) / 60000.0f;
}

// Une petite bulle ronde, séparée de la pilule, avec un anneau d'accent.
void build_bubble(UiWindowContext& view, int index, Bubble bubble, float opacity)
{
    const glm::vec4 rect = bubble_rect(index);
    const float d = rect.z;
    const entt::entity frame = view.block("#00000000", d * 0.5f)
        .at(UiAlignment::eTopLeft).offset(rect.x, rect.y).size(d, d).layer(1).entity();
    InteractiveVisual2DComponent visual {};
    visual.scale = glm::vec2(0.6f + 0.4f * opacity);
    visual.scaleOrigin = scaled_offset(rect.x, rect.y + d * 0.5f, view.ui.scale());
    visual.opacity = opacity;
    view.ui.registry().emplace_or_replace<InteractiveVisual2DComponent>(frame, visual);

    const entt::entity body = view.block(colours::island(), d * 0.5f)
        .inside(frame).at(UiAlignment::eTopLeft).offset(0.0f, 0.0f).size(d, d).layer(1).entity();
    if (app.composition && app.settings.shadow)
    {
        ShadowComponent shadow {};
        shadow.color = glm::vec4(0.0f, 0.0f, 0.0f, app.settings.lightTheme ? sizes::kShadowOpacity * 0.6f : sizes::kShadowOpacity);
        shadow.offset = glm::vec2(0.0f);
        shadow.blurRadius = scaled_scalar(sizes::kShadowBlur * 0.7f, view.ui.scale());
        shadow.outsideOnly = true;
        view.ui.registry().emplace_or_replace<ShadowComponent>(body, shadow);
    }

    const float ring = d - 10.0f * compact_content_scale();
    const float thickness = 3.0f * compact_content_scale();
    const auto arc = [&](const std::string& colour, float progress) {
        const entt::entity e = view.block(colour, 0.0f)
            .inside(frame).at(UiAlignment::eCenter).offset(0.0f, 0.0f).size(ring, ring).layer(2).entity();
        if (ShapeComponent* shape = view.ui.registry().try_get<ShapeComponent>(e))
        {
            shape->primitive = Renderer2DPrimitive::eCircularProgress;
            shape->arcProgress = progress;
            shape->arcThickness = scaled_scalar(thickness, view.ui.scale());
            shape->arcStartAngleRadians = -1.57079632679f;
            shape->arcClockwise = true;
        }
        return e;
    };
    arc(colours::accent(0.25f), 1.0f);
    app.bubbleRings.push_back({ arc(colours::accent(), bubble_progress(bubble)), bubble });

    const Media2DHandle icon = bubble == Bubble::eTimer ? app.iconTimer : app.iconStopwatch;
    if (icon.valid())
    {
        const float size = 13.0f * compact_content_scale();
        const entt::entity image = view.ui.media(icon, { size, size });
        view.ui.place(image).inside(frame).at(UiAlignment::eCenter).size(size, size).layer(3);
        // En pause, l'icône est atténuée.
        const bool paused = bubble == Bubble::eTimer ?
            app.timer.status() == CountdownTimerStatus::ePaused : !app.stopwatch.running();
        ui_tint_icon_media(view.ui.scene(), image, colours::accent(paused ? 0.5f : 1.0f));
    }
}
} // namespace

void timer_bubble_update()
{
    if (!app.scene) return;
    entt::registry& registry = app.scene->registry();
    for (const App::BubbleRing& ring : app.bubbleRings)
    {
        if (ring.entity == entt::null || !registry.valid(ring.entity)) continue;
        if (ShapeComponent* shape = registry.try_get<ShapeComponent>(ring.entity))
        {
            const float progress = bubble_progress(ring.kind);
            if (std::abs(shape->arcProgress - progress) > 0.001f)
            {
                shape->arcProgress = progress;
                app.scene->mark_dirty(ring.entity);
            }
        }
    }
}

void build_scene(UiWindowContext& view)
{
    app.scene = &view.ui.scene();
    app.font = &view.fontAtlas;
    app.liveText = entt::null;
    app.shownLiveText.clear();
    app.progressFill = entt::null;
    app.progressCap = entt::null;
    app.elapsedText = entt::null;
    app.remainingText = entt::null;
    app.visualiserBars.clear();
    app.marquees.clear();
    app.bubbleRings.clear();
    app.layoutScale = view.ui.scale();
    if (intro_active())
    {
        intro_build(view);
        return;
    }

#if defined(ISLAND_DEBUG_BG)
    view.block("#4A6FA5FF", 0.0f).fill().layer(0);
#endif
#if !defined(_WIN32)
    // Linux : fond flouté = photo floutée de l'écran, découpée à la forme de
    // l'îlot et dessinée sous lui (le fondu noir de l'îlot passe par-dessus).
    if (app.settings.glass && !app.settings.liquidGlass && app.linuxBackdrop.valid() && island_progress() > 0.01f)
    {
        const IslandCorner c = island_corner(true);
        const float e = dock_overflow();
        const entt::entity backClip = view.block("#00000000", c.radius)
            .at(UiAlignment::eTopCenter).offset(0.0f, island_top() - e)
            .size(app.shapeWidth, app.shapeHeight + e).layer(-2).entity();
        if (ShapeComponent* shape = view.ui.registry().try_get<ShapeComponent>(backClip)) apply_island_primitive(*shape);
        view.ui.scene().enable_mask(backClip, false);
        const entt::entity image = view.ui.media(app.linuxBackdrop,
            { static_cast<float>(sizes::kWindowWidth), static_cast<float>(sizes::kWindowHeight) });
        view.ui.place(image).inside(backClip).at(UiAlignment::eTopCenter).offset(0.0f, -(island_top() - e))
            .size(static_cast<float>(sizes::kWindowWidth), static_cast<float>(sizes::kWindowHeight)).layer(-1);
    }
#endif
    build_island_shape(view);

    // Zone de découpe du contenu : exactement la forme de l'îlot.
    const IslandCorner corner = island_corner(dock_active() ? false : true);
    const float ext = dock_overflow();
    const entt::entity clip = view.block("#00000000", corner.radius)
        .at(UiAlignment::eTopCenter).offset(0.0f, island_top() - ext)
        .size(app.shapeWidth, app.shapeHeight + ext).layer(1).entity();
    app.clipOverflow = ext;
    if (ShapeComponent* shape = view.ui.registry().try_get<ShapeComponent>(clip))
    {
        apply_island_primitive(*shape);
    }
    view.ui.scene().enable_mask(clip, false);

    // Les réglages ne se rouvrent pas d'eux-mêmes : une fois l'îlot replié,
    // on revient au dernier onglet utilisé.
    if (app.mode == IslandMode::eCompact && app.tab == Tab::eSettings && island_progress() < 0.12f)
    {
        app.tab = app.lastTab;
        app.settingsPage = 0;
    }

    // Le contenu de la pilule s'efface en grandissant, celui de l'îlot ouvert
    // apparaît en grandissant avec la forme (fondu + léger flou), en même temps.
    const float progress = island_progress();
    const float compactOpacity = 1.0f - smooth(0.0f, 0.22f, progress);
    const float expandedOpacity = smooth(0.12f, 0.7f, progress);

    const auto build_compact_content = [&]() {
        if (compactOpacity <= 0.01f) return;
        // Contenu de la pilule à l'échelle de sa hauteur ; sa largeur suit la
        // largeur choisie dans les réglages.
        const float pill = compact_content_scale();
        const glm::vec2 layout { island_target_size().x / pill, island_target_size().y / pill };
        const float scale = app.mode == IslandMode::eCompact ? pill :
            std::clamp(app.shapeWidth / layout.x, pill, pill * 1.5f);
        app.island = content_frame(view, clip, layout, scale, compactOpacity);
        app.layoutWidth = layout.x;
        app.layoutHeight = layout.y;
        build_compact(view);
    };
    const auto build_expanded_content = [&]() {
        if (expandedOpacity <= 0.01f) return;
        const glm::vec2 layout = expanded_size();
        const float scale = std::clamp(app.shapeWidth / layout.x, 0.4f, app.settings.openScale * screen_factor());
        app.island = content_frame(view, clip, layout, scale, expandedOpacity);
        app.layoutWidth = layout.x;
        app.layoutHeight = layout.y;
        if (app.tab == Tab::eShelf)
        {
            build_header(view);
            build_shelf(view);
            return;
        }
        if (app.tab != Tab::eSettings && app.settings.displayMode == 1 && !app.autoStandby)
        {
            build_compact_mode(view);
            return;
        }
        if (app.tab != Tab::eSettings && standby_view())
        {
            build_standby(view);
            return;
        }
        build_header(view);
        switch (app.tab)
        {
        case Tab::eMedia: build_media(view); break;
        case Tab::eTimer: build_timer(view); break;
        case Tab::eStopwatch: build_stopwatch(view); break;
        case Tab::eSettings: build_settings(view); break;
        }
    };
    // Bulle du minuteur (pilule seulement).
    if (compactOpacity > 0.01f)
    {
        const std::vector<Bubble> bubbles = island_bubbles();
        for (std::size_t i = 0; i < bubbles.size(); ++i)
        {
            build_bubble(view, static_cast<int>(i), bubbles[i], compactOpacity);
        }
    }

    // Le contenu qui correspond à l'état visé est construit en dernier (c'est
    // lui que l'horloge met à jour).
    if (app.mode == IslandMode::eExpanded)
    {
        build_compact_content();
        build_expanded_content();
    }
    else
    {
        build_expanded_content();
        build_compact_content();
    }

    // Liquid : les boutons à fond deviennent eux aussi du liquid glass.
    if (app.settings.liquidGlass && app.composition && app.mode == IslandMode::eExpanded)
    {
        entt::registry& registry = view.ui.registry();
        std::vector<entt::entity> buttons;
        for (const entt::entity e : registry.view<ButtonInputComponent, ShapeComponent>())
        {
            const ShapeStyleComponent* style = registry.try_get<ShapeStyleComponent>(e);
            if (e != app.islandBody && style && style->color0.a > 0.05f) buttons.push_back(e);
        }
        // Verre simulé : léger liseré clair (le contrôle liquide natif efface le texte).
        for (const entt::entity e : buttons)
        {
            ShapeStyleComponent& style = registry.get<ShapeStyleComponent>(e);
            style.outlineColor = glm::vec4(1.0f, 1.0f, 1.0f, 0.22f);
            style.outlineWidth = 1.0f;
        }
    }
}
