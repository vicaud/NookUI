// Animation d'accueil : un carré noir apparaît au centre de l'écran, devient
// une île géante (logo, nom, version, choix du fond), puis fonce vers sa place
// en haut de l'écran et s'y fige ; une onde part de l'impact sur tout l'écran.
// Jouée au premier lancement et après chaque mise à jour.
#include "app.h"
#include "widgets.h"
#include "settings.h"
#include "i18n.h"

#include <algorithm>
#include <cmath>
#include <cstdlib>
#include <string>
#include <cstdio>

#if defined(_WIN32)
#include <windows.h>
#endif

void intro_sound(const char* name); // banners.cpp

namespace
{
enum class Phase { eOff, eAppear, eWaiting, eFly, eImpact, eRipple };

Phase phase = Phase::eOff;
double phaseStart = 0.0;
double introStart = 0.0;
IntroFrame frame;
int choice = -1;           // 0 : avec Liquid glass, 1 : sans
double choiceTime = -1.0;
Media2DHandle logo {};
glm::vec4 rowRects[2] {};
glm::vec2 bodyOrigin { 0.0f }; // zones des deux choix (points logiques, depuis le coin de l'écran)

constexpr double kAppear = 0.95;  // carré → île géante
constexpr double kFly = 0.40;     // plongeon vers le haut
constexpr double kImpact = 0.18;  // écrasement à l'arrivée
constexpr double kRipple = 0.95;  // onde

int version_number(const char* tag)
{
    while (*tag && (*tag < '0' || *tag > '9')) ++tag;
    return std::atoi(tag);
}

float clamp01(float v) { return std::clamp(v, 0.0f, 1.0f); }
float ease_out(float t) { return 1.0f - std::pow(1.0f - t, 3.0f); }
float ease_in(float t) { return t * t * t; }
// Ressort avec léger dépassement.
float ease_back(float t)
{
    const float c = 1.70158f;
    const float u = t - 1.0f;
    return 1.0f + (c + 1.0f) * u * u * u + c * u * u;
}
float mixf(float a, float b, float t) { return a + (b - a) * t; }

void set_phase(Phase p)
{
    phase = p;
    phaseStart = now_seconds();
    app.rebuildRequested = true;
}

glm::vec2 giant_size()
{
    const float w = std::min(frame.monitor.x * 0.42f, 700.0f);
    return { w, 230.0f };
}

// Choix du fond : une case ronde cochable + libellé.
void choose(int index)
{
    if (choice >= 0) return;
    choice = index;
    choiceTime = now_seconds();
    app.settings.liquidGlass = index == 0 && app.composition;
    app.settings.glass = app.composition;
    settings_save();
    island_refresh_style();
    app.rebuildRequested = true;
}

void choice_row(UiWindowContext& view, entt::entity body, int index, const char* label, glm::vec2 at, float alpha)
{
    const bool on = choice == index;
    UiButtonOptions options = pill_button(colours::fg(on ? 0x24 : 0x14), colours::fg(0x2E), colours::text());
    options.cornerRadius = 18.0f;
    options.onClick = [index](const PointerInputEvent&) { choose(index); };
    const glm::vec2 size { 300.0f, 36.0f };
    rowRects[index] = { bodyOrigin.x + at.x, bodyOrigin.y + at.y, size.x, size.y };
    const UiControlHandle button = ui_create_text_button(view.ui, view.fontAtlas, "", size, 2, 0, std::move(options));
    view.ui.place(button.root).inside(body).at(UiAlignment::eTopLeft).offset(at).size(size).layer(12);
    const std::string ring = on ? colours::accent() : std::string("#FFFFFF00");
    const entt::entity circle = view.block(ring, 9.0f).inside(button.root).at(UiAlignment::eMiddleLeft)
        .offset(12.0f, 0.0f).size(18.0f, 18.0f).layer(13).entity();
    if (ShapeStyleComponent* st = view.ui.registry().try_get<ShapeStyleComponent>(circle))
    {
        st->outlineColor = on ? glm::vec4(0.0f) : glm::vec4(1.0f, 1.0f, 1.0f, 0.55f * alpha);
        st->outlineWidth = on ? 0.0f : 1.5f;
    }
    entt::registry& registry = view.ui.registry();
    registry.emplace_or_replace<InputTransparent2DComponent>(circle);
    if (on)
    {
        const entt::entity dot = view.block("#000000FF", 3.5f).inside(circle).at(UiAlignment::eCenter).size(7.0f, 7.0f).layer(14).entity();
        registry.emplace_or_replace<InputTransparent2DComponent>(dot);
    }
    const entt::entity text = weight(view, view.text(tr(label), 14.0f, colours::fg(static_cast<unsigned>(0xEB * alpha)))
        .inside(button.root).at(UiAlignment::eMiddleLeft).offset(40.0f, 0.0f).layer(13), 500.0f).entity();
    registry.emplace_or_replace<InputTransparent2DComponent>(text);
}
} // namespace

bool intro_needed()
{
    return app.settings.introVersion < version_number(kAppVersion);
}

bool intro_active()
{
    return phase != Phase::eOff;
}

void intro_start(const IntroFrame& f)
{
    frame = f;
    choice = -1;
    choiceTime = -1.0;
    introStart = now_seconds();
    set_phase(Phase::eAppear);
}

void intro_update()
{
    if (phase == Phase::eOff) return;
    const double t = now_seconds() - phaseStart;
    switch (phase)
    {
    case Phase::eAppear:
        if (t >= kAppear) set_phase(Phase::eWaiting);
        break;
    case Phase::eWaiting:
#if defined(_WIN32)
    {
        // Clic lu directement (au relâchement), en plus du bouton lui-même.
        static bool wasDown = false;
        const bool down = (GetAsyncKeyState(VK_LBUTTON) & 0x8000) != 0;
        if (wasDown && !down && choice < 0)
        {
            POINT cursor {};
            GetCursorPos(&cursor);
            const float x = (static_cast<float>(cursor.x) - frame.origin.x) / app.scale;
            const float y = (static_cast<float>(cursor.y) - frame.origin.y) / app.scale;
            for (int i = 0; i < 2; ++i)
            {
                const glm::vec4 r = rowRects[i];
                if (x >= r.x && x <= r.x + r.z && y >= r.y && y <= r.y + r.w) choose(i);
            }
        }
        wasDown = down;
    }
#endif
        if (choice >= 0 && now_seconds() - choiceTime > 0.35) set_phase(Phase::eFly);
        break;
    case Phase::eFly:
        if (t >= kFly) { set_phase(Phase::eImpact); intro_sound("connexion"); }
        break;
    case Phase::eImpact:
        if (t >= kImpact) set_phase(Phase::eRipple);
        break;
    case Phase::eRipple:
        if (t >= kRipple)
        {
            phase = Phase::eOff;
            app.settings.introVersion = version_number(kAppVersion);
            settings_save();
            island_intro_leave();
            app.rebuildRequested = true;
            return;
        }
        break;
    default: break;
    }
    // Une image par frame pendant l'animation ; pas pendant l'attente du choix
    // (sinon les boutons seraient recréés entre l'appui et le relâchement).
    if (phase != Phase::eWaiting) app.rebuildRequested = true;
}

void intro_build(UiWindowContext& view)
{
    app.layoutScale = view.ui.scale();
    if (!logo.valid())
        logo = view.engine.load_media_2d(current_executable_path().parent_path() / "assets" / "app.png", Media2DLoadOptions {});
    const float t = static_cast<float>(now_seconds() - phaseStart);
    const glm::vec2 centre = frame.monitor * 0.5f;
    const glm::vec2 giant = giant_size();
    const glm::vec2 pillCentre { frame.pill.x + frame.pill.z * 0.5f, frame.pill.y + frame.pill.w * 0.5f };

    // Voile sombre derrière l'île tant qu'elle n'est pas arrivée.
    float veil = 0.0f;
    glm::vec2 size { 0.0f };
    glm::vec2 pos = centre;
    float radius = 0.0f;
    float content = 0.0f; // opacité du contenu (logo, textes, choix)
    switch (phase)
    {
    case Phase::eAppear:
    {
        const float a = clamp01(t / 0.45f);
        const float b = clamp01((t - 0.40f) / 0.55f);
        const float square = 140.0f * ease_back(a);
        veil = 0.30f * ease_out(clamp01(t / 0.4f));
        size = { mixf(square, giant.x, ease_out(b)), mixf(square, giant.y, ease_out(b)) };
        radius = mixf(34.0f, 56.0f, ease_out(b));
        content = clamp01((t - 0.75f) / 0.2f);
        break;
    }
    case Phase::eWaiting:
    {
        veil = 0.30f;
        size = giant;
        radius = 56.0f;
        content = 1.0f;
        break;
    }
    case Phase::eFly:
    {
        const float k = ease_in(clamp01(t / static_cast<float>(kFly)));
        veil = 0.30f * (1.0f - k);
        pos = { mixf(centre.x, pillCentre.x, k), mixf(centre.y, pillCentre.y, k) };
        size = { mixf(giant.x, frame.pill.z, k), mixf(giant.y, frame.pill.w, k) };
        // Étiré dans le sens de la course (vers le haut) au milieu du trajet.
        const float stretch = std::sin(k * 3.14159f) * 0.18f;
        size.y *= 1.0f + stretch;
        size.x *= 1.0f - stretch * 0.4f;
        radius = std::min(size.y * 0.5f, mixf(56.0f, frame.pill.w * 0.5f, k));
        content = clamp01(1.0f - t / 0.1f);
        break;
    }
    case Phase::eImpact:
    case Phase::eRipple:
    {
        // Écrasement à l'impact puis retour à la forme exacte de la pilule.
        float squash = 0.0f;
        if (phase == Phase::eImpact)
        {
            const float u = clamp01(t / static_cast<float>(kImpact));
            squash = std::sin(u * 3.14159f) * (1.0f - u) * 0.9f;
        }
        pos = pillCentre;
        size = { frame.pill.z * (1.0f + squash * 0.22f), frame.pill.w * (1.0f - squash * 0.25f) };
        radius = size.y * 0.5f;
        break;
    }
    default: break;
    }

    if (veil > 0.002f)
    {
        char colour[16];
        std::snprintf(colour, sizeof(colour), "#000000%02X", static_cast<int>(veil * 255.0f));
        view.block(colour, 0.0f).fill().layer(1);
    }

    // L'onde : un anneau qui s'élargit depuis le point d'impact. Avec le Liquid
    // glass, le verre déforme réellement ce qu'il y a derrière.
    if (phase == Phase::eRipple)
    {
        const float u = clamp01(t / static_cast<float>(kRipple));
        const float maxR = std::hypot(std::max(pillCentre.x, frame.monitor.x - pillCentre.x), frame.monitor.y);
        const float r = 20.0f + ease_out(u) * maxR;
        const float fade = 1.0f - u;
        const entt::entity ring = view.block("#00000000", r).at(UiAlignment::eTopLeft)
            .offset(pillCentre.x - r, pillCentre.y - r).size(r * 2.0f, r * 2.0f).layer(2).entity();
        entt::registry& registry = view.ui.registry();
        if (ShapeStyleComponent* st = registry.try_get<ShapeStyleComponent>(ring))
        {
            st->outlineColor = glm::vec4(1.0f, 1.0f, 1.0f, 0.35f * fade);
            st->outlineWidth = 3.0f + 10.0f * fade;
        }
        if (app.settings.liquidGlass && app.composition)
        {
            SystemBackdropRegion region {};
            region.material = GlassMaterial::eLiquid;
            region.provider = SystemBackdropProvider::eEngine;
            region.deriveShapeFromEntity = true;
            region.clipRawBackdropToShape = true;
            region.liquidBackend = LiquidGlassBackend::eWindowsCompositionShader;
            region.blurRadius = 0.0f;
            region.liquidRefraction = 1.0f * fade;
            region.liquidRim = 0.8f * fade;
            region.tint = SystemBackdropColor { 1.0f, 1.0f, 1.0f, 0.0f };
            registry.emplace_or_replace<SystemBackdropComponent>(ring, SystemBackdropComponent { region });
            LiquidGlassComponent liquid { GlassMaterial::eLiquid, LiquidGlassBackend::eWindowsCompositionShader };
            liquid.refraction = region.liquidRefraction;
            liquid.rim = region.liquidRim;
            liquid.blur = 0.0f;
            registry.emplace_or_replace<LiquidGlassComponent>(ring, liquid);
        }
    }

    // L'île.
    bodyOrigin = { pos.x - size.x * 0.5f, pos.y - size.y * 0.5f };
    const entt::entity body = view.block("#000000FF", radius).at(UiAlignment::eTopLeft)
        .offset(pos.x - size.x * 0.5f, pos.y - size.y * 0.5f).size(size.x, size.y).layer(10).entity();
    if (ShapeComponent* shape = view.ui.registry().try_get<ShapeComponent>(body))
        shape->primitive = Renderer2DPrimitive::eRoundedRectangle;
    {
        ShadowComponent shadow {};
        shadow.color = glm::vec4(0.0f, 0.0f, 0.0f, phase == Phase::eRipple ? 0.0f : 0.45f);
        shadow.offset = { 0.0f, 10.0f };
        shadow.blurRadius = 40.0f;
        view.ui.registry().emplace_or_replace<ShadowComponent>(body, shadow);
    }

    if (content > 0.01f && (phase == Phase::eAppear || phase == Phase::eWaiting || phase == Phase::eFly))
    {
        const float pad = 34.0f;
        const float logoSize = size.y - pad * 2.0f;
        if (logo.valid())
        {
            const entt::entity image = view.ui.media(logo, { logoSize, logoSize });
            view.ui.place(image).inside(body).at(UiAlignment::eTopLeft).offset(pad, pad).size(logoSize, logoSize).layer(11);
            if (Media2DComponent* media = view.ui.registry().try_get<Media2DComponent>(image)) media->tint.a = content;
        }
        const float textLeft = pad + logoSize + 26.0f;
        const auto alpha_hex = [&](int base) { return colours::fg(static_cast<unsigned>(static_cast<float>(base) * content)); };
        weight(view, view.text("NookUI", 34.0f, alpha_hex(0xFF)).inside(body).at(UiAlignment::eTopLeft)
            .offset(textLeft, pad - 4.0f).layer(11), 700.0f);
        view.text(std::string(kAppVersion) + "  \xC2\xB7  " + tr("propuls\xC3\xA9 par Vibrance"), 14.0f, alpha_hex(0x8C))
            .inside(body).at(UiAlignment::eTopLeft).offset(textLeft, pad + 40.0f).layer(11);
        if (phase != Phase::eFly)
        {
            choice_row(view, body, 0, "Avec Liquid glass (b\xC3\xAAta)", { textLeft, pad + 76.0f }, content);
            choice_row(view, body, 1, "Sans Liquid glass", { textLeft, pad + 118.0f }, content);
        }
    }
}
