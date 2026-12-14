// Onglet Musique : pochette, titre, artiste, progression et commandes,
// à partir de la musique en cours dans Windows.
#include "app.h"
#include "widgets.h"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <filesystem>
#include <functional>
#include <memory>

#if defined(_WIN32)
#include <windows.h>
#endif

namespace
{
constexpr double kRefreshInterval = 0.25; // lecture de l'état de Windows
constexpr double kProgressInterval = 0.5; // rafraîchissement de la barre
// Position de la barre de lecture dans l'îlot (unités logiques).
// Mesures relevées au pixel près sur une capture plein écran de Vibrance
// (îlot ouvert de 498 x 258, écran à 100 %).
constexpr float kBarLeft = 71.0f;
constexpr float kBarCentreY = 152.5f;
constexpr float kBarY = kBarCentreY - 5.0f; // haut de la barre
constexpr float kSideInset = 24.0f;
constexpr float kTimeInset = 28.5f;

double lastRefresh = -1.0;
double lastProgressRebuild = 0.0;

bool media_tab_visible()
{
    return app.mode == IslandMode::eExpanded && app.tab == Tab::eMedia;
}
} // namespace

std::int64_t current_position_ms()
{
    if (app.seekDragging) return app.seekPreviewMs;
    const MediaSessionSnapshot& snap = app.mediaSnapshot;
    std::int64_t position = snap.positionMilliseconds;
    if (snap.playbackStatus == MediaSessionPlaybackStatus::ePlaying)
    {
        position += static_cast<std::int64_t>((now_seconds() - app.mediaSnapshotTime) * 1000.0);
    }
    if (snap.durationMilliseconds > 0)
    {
        position = std::min(position, snap.durationMilliseconds);
    }
    return std::max<std::int64_t>(position, 0);
}

std::string format_ms(std::int64_t ms, bool negative)
{
    const std::int64_t seconds = ms / 1000;
    char buffer[24];
    std::snprintf(buffer, sizeof(buffer), "%s%lld:%02lld", negative ? "-" : "",
        static_cast<long long>(seconds / 60), static_cast<long long>(seconds % 60));
    return buffer;
}

namespace
{
} // namespace

// Recharge la pochette quand elle change. Windows écrit chaque pochette dans
// son propre fichier : on le charge directement, et on réessaie si le
// chargement échoue (fichier pas encore prêt).
void update_artwork(UiWindowContext& view)
{
    const MediaSessionSnapshot& snap = app.mediaSnapshot;
    if (snap.thumbnailPath.empty())
    {
        app.artwork = {};
        app.artworkSource.clear();
        return;
    }
    const bool same = app.artworkSource == snap.thumbnailPath &&
        app.artworkRevision == snap.thumbnailRevision;
    if (same && (app.artwork.valid() || now_seconds() < app.artworkRetryAt))
    {
        return;
    }
    app.artworkRevision = snap.thumbnailRevision;
    app.artworkSource = snap.thumbnailPath;

    Media2DLoadOptions options {};
    const std::filesystem::path path(reinterpret_cast<const char8_t*>(snap.thumbnailPath.c_str()));
    app.artwork = view.engine.load_media_2d(path, options);
    if (!app.artwork.valid())
    {
        app.artworkRetryAt = now_seconds() + 0.5;
        app.rebuildRequested = true;
    }
}

namespace
{
// Barres du visualiseur, alignées à droite et centrées sur centreY. Avec une
// pochette, chaque barre montre une tranche de la pochette floutée : les barres
// prennent ainsi les couleurs de la musique, comme dans Vibrance.
constexpr int kVisualiserBars = 6;

void add_visualiser(UiWindowContext& view, float right, float centreY, float maxHeight,
    float kBarWidth, float kBarGap)
{
    if (!app.settings.visualiser) return; // masqué dans les réglages
    const float kBarMinHeight = kBarWidth; // au repos : de petits points ronds
    // Couleur des barres : pochette floutée, blanc (noir en thème clair) ou accent.
    const bool useArtwork = app.artwork.valid() && app.settings.visualiserColour == 0;
    const std::string barColour = app.settings.visualiserColour == 2 ? colours::accent() : colours::text();
    for (int i = 0; i < kVisualiserBars; ++i)
    {
        App::VisualiserBar bar {};
        bar.right = right + static_cast<float>(kVisualiserBars - 1 - i) * (kBarWidth + kBarGap);
        bar.centreY = centreY;
        bar.maxHeight = maxHeight;
        bar.artwork = useArtwork;
        bar.width = kBarWidth;
        bar.minHeight = kBarMinHeight;
        if (useArtwork)
        {
            bar.entity = view.ui.media(app.artwork, { kBarWidth, kBarMinHeight }, Media2DFit::eStretch);
            view.ui.place(bar.entity).inside(app.island)
                .at(UiAlignment::eTopRight).offset(-bar.right, centreY - kBarMinHeight * 0.5f)
                .size(kBarWidth, kBarMinHeight).layer(3);
            if (Media2DComponent* media = view.ui.registry().try_get<Media2DComponent>(bar.entity))
            {
                // Tranche verticale de la pochette, de gauche à droite.
                const float u0 = (static_cast<float>(i) + 0.15f) / static_cast<float>(kVisualiserBars);
                const float u1 = (static_cast<float>(i) + 0.85f) / static_cast<float>(kVisualiserBars);
                media->uvRect = { u0, 0.15f, u1, 0.85f };
                media->blurRadius = scaled_scalar(10.0f, view.ui.scale());
                media->sampleBlurOncePerPixel = true;
                media->cornerRadius = scaled_scalar(kBarWidth * 0.5f, view.ui.scale());
                media->brightness = 0.12f; // un peu plus lumineux, pour rester lisible sur le noir
                media->contrast = 1.15f;
            }
        }
        else
        {
            bar.entity = iblock(view, barColour, kBarWidth * 0.5f)
                .at(UiAlignment::eTopRight).offset(-bar.right, centreY - kBarMinHeight * 0.5f)
                .size(kBarWidth, kBarMinHeight).layer(3).entity();
        }
        app.visualiserBars.push_back(bar);
    }
}

// Bouton du lecteur : zone cliquable arrondie, icône aux dimensions exactes.
} // namespace

void glyph_button(UiWindowContext& view, Media2DHandle icon, glm::vec2 iconSize, glm::vec2 buttonSize,
    glm::vec2 centre, bool enabled, std::function<void(const PointerInputEvent&)> onClick,
    UiAlignment alignment)
{
    UiButtonOptions options = pill_button("#00000000", colours::fg(0x1F), colours::text());
    options.cornerRadius = buttonSize.y * 0.5f;
    options.enabled = enabled;
    options.disabledBackgroundColor = "#00000000";
    options.disabledOutlineColor = "#00000000";
    options.disabledOutlineWidth = 0.0f;
    options.onClick = std::move(onClick);
    const UiControlHandle button = ui_create_text_button(
        view.ui, view.fontAtlas, "", buttonSize, 2, 0, std::move(options));
    view.ui.place(button.root).inside(app.island)
        .at(alignment).offset(alignment == UiAlignment::eTopLeft ? centre.x - buttonSize.x * 0.5f : centre.x,
            centre.y - buttonSize.y * 0.5f)
        .size(buttonSize).layer(2);
    if (!icon.valid()) return;
    const entt::entity image = view.ui.media(icon, iconSize);
    view.ui.place(image).inside(button.root).at(UiAlignment::eCenter).size(iconSize).layer(3);
    ui_tint_icon_media(view.ui.scene(), image, enabled ? colours::fg(0xFF) : colours::fg(0x59));
}

namespace
{
// Texte qui défile en boucle quand il est plus large que la place disponible.
// Le texte est répété après un espace et glisse vers la gauche dans une zone
// masquée ; des dégradés noirs adoucissent les bords, comme sur Vibrance.
constexpr float kMarqueeSpeed = 30.0f;   // pixels par seconde
constexpr float kMarqueeGap = 48.0f;     // espace entre deux répétitions
constexpr float kMarqueeFade = 14.0f;    // largeur des fondus aux bords
constexpr double kMarqueePause = 1.5;    // pause avant le premier défilement

float marquee_offset(const App::Marquee& marquee)
{
    const double elapsed = std::max(0.0, now_seconds() - app.marqueeStart - kMarqueePause);
    return -static_cast<float>(std::fmod(elapsed * kMarqueeSpeed, static_cast<double>(marquee.period)));
}

void marquee_place(const App::Marquee& marquee)
{
    if (!app.scene) return;
    entt::registry& registry = app.scene->registry();
    if (marquee.entity == entt::null || !registry.valid(marquee.entity)) return;
    if (Layout2DComponent* layout = registry.try_get<Layout2DComponent>(marquee.entity))
    {
        const glm::vec2 offset = scaled_offset(marquee_offset(marquee), marquee.top, app.layoutScale);
        if (std::abs(layout->offset.x - offset.x) > 0.01f)
        {
            layout->offset = offset;
            app.scene->mark_dirty(marquee.entity);
        }
    }
}

void marquee_text(UiWindowContext& view, const std::string& text, float size, std::string_view colour,
    float fontWeight, float left, float top, float maxWidth, const glm::vec4* fadeColour = nullptr)
{
    const float textWidth = ui_text_width(view.fontAtlas, text, size);
    if (textWidth <= maxWidth)
    {
        weight(view, itext(view, text, size, colour).at(UiAlignment::eTopLeft).offset(left, top).layer(2), fontWeight);
        return;
    }

    // Zone visible : un rectangle qui masque ce qui dépasse.
    const float pad = size * 0.5f; // pour ne pas couper les jambages (g, p, q...)
    const entt::entity clip = iblock(view, "#00000000", 0.0f)
        .at(UiAlignment::eTopLeft).offset(left, top - pad)
        .size(maxWidth, size * 1.5f + pad * 2.0f).layer(2).entity();
    view.ui.scene().enable_mask(clip, false);

    // Le texte et sa répétition, séparés de kMarqueeGap.
    const float spaceWidth = std::max(ui_text_width(view.fontAtlas, " ", size), 1.0f);
    const int spaces = std::max(1, static_cast<int>(std::lround(kMarqueeGap / spaceWidth)));
    const std::string looped = text + std::string(static_cast<std::size_t>(spaces), ' ') + text;
    const float period = ui_text_width(view.fontAtlas, text + std::string(static_cast<std::size_t>(spaces), ' '), size);
    const entt::entity entity = weight(view, view.text(looped, size, colour).inside(clip)
        .at(UiAlignment::eTopLeft).offset(0.0f, pad).layer(2), fontWeight).entity();

    // (Plus de fondus aux bords : peints en couleur pleine, ils faisaient des
    // bandes noires sur le verre translucide de l'île.)
    for (int side = 0; side < 0; ++side)
    {
        const entt::entity fade = iblock(view, colours::island(), 0.0f)
            .at(UiAlignment::eTopLeft)
            .offset(side == 0 ? left - 1.0f : left + maxWidth - kMarqueeFade + 1.0f, top - pad)
            .size(kMarqueeFade, size * 1.5f + pad * 2.0f).layer(3).entity();
        if (ShapeStyleComponent* style = view.ui.registry().try_get<ShapeStyleComponent>(fade))
        {
            const glm::vec4 solid = fadeColour ? *fadeColour :
                glm::vec4(colours::island_rgb(), island_fill_alpha(top + size * 0.5f));
            const glm::vec4 clear { glm::vec3(solid), 0.0f };
            style->set_gradient(side == 0 ? solid : clear, side == 0 ? clear : solid, { 0.0f, 0.5f }, { 1.0f, 0.5f });
            view.ui.scene().mark_dirty(fade);
        }
    }

    App::Marquee marquee;
    marquee.entity = entity;
    marquee.top = pad;
    marquee.period = period;
    marquee.key = text;
    app.marquees.push_back(marquee);
    marquee_place(marquee);
}

} // namespace

// Texte qui défile (widgets) : les fondus prennent la couleur du fond donné.
void media_marquee(UiWindowContext& view, const std::string& text, float size, std::string_view colour,
    float fontWeight, float left, float top, float maxWidth, glm::vec4 fadeColour)
{
    marquee_text(view, text, size, colour, fontWeight, left, top, maxWidth, &fadeColour);
}

// Raccourcit un texte avec « … » pour qu'il tienne dans la largeur donnée.
std::string fit_text(const Renderer2DFontAtlas& font, std::string text, float size, float maxWidth)
{
    if (ui_text_width(font, text, size) <= maxWidth) return text;
    const std::string ellipsis = "\xE2\x80\xA6";
    while (!text.empty())
    {
        // Retire un caractère UTF-8 complet.
        do { text.pop_back(); } while (!text.empty() && (static_cast<unsigned char>(text.back()) & 0xC0) == 0x80);
        if (ui_text_width(font, text + ellipsis, size) <= maxWidth) return text + ellipsis;
    }
    return ellipsis;
}

// Taille de la pochette en gardant ses proportions (les miniatures YouTube
// sont larges), dans la limite maxSize — comme Vibrance.
glm::vec2 artwork_size(glm::vec2 maxSize)
{
    if (!app.artwork.valid() || app.artwork.pixelSize.x == 0u || app.artwork.pixelSize.y == 0u)
    {
        return { maxSize.y, maxSize.y };
    }
    const float aspect = static_cast<float>(app.artwork.pixelSize.x) / static_cast<float>(app.artwork.pixelSize.y);
    glm::vec2 size { maxSize.y * aspect, maxSize.y };
    if (size.x > maxSize.x)
    {
        size = { maxSize.x, maxSize.x / aspect };
    }
    return size;
}

entt::entity artwork_view(UiWindowContext& view, glm::vec2 size, float radius)
{
    if (!app.artwork.valid())
    {
        // Pas de pochette : un carré gris avec une note.
        const entt::entity box = iblock(view, colours::fg(0x1F), radius).size(size.x, size.y).layer(2).entity();
        if (app.iconMusic.valid())
        {
            const float note = std::min(size.x, size.y) * 0.45f;
            const entt::entity icon = view.ui.media(app.iconMusic, { note, note });
            view.ui.place(icon).inside(box).at(UiAlignment::eCenter).size(note, note).layer(3);
            ui_tint_icon_media(view.ui.scene(), icon, colours::muted());
        }
        return box;
    }
    const entt::entity image = view.ui.media(app.artwork, size, Media2DFit::eCover);
    view.ui.place(image).inside(app.island).size(size).layer(2);
    // Coins arrondis portés directement par l'image.
    if (Media2DComponent* component = view.ui.registry().try_get<Media2DComponent>(image))
    {
        component->cornerRadius = scaled_scalar(radius, view.ui.scale());
    }
    return image;
}

bool media_active()
{
    const MediaSessionSnapshot& snap = app.mediaSnapshot;
    return snap.sessionAvailable && !snap.title.empty();
}

bool media_playing()
{
    return media_active() && app.mediaSnapshot.playbackStatus == MediaSessionPlaybackStatus::ePlaying;
}

void media_update(double now)
{
    // Le volume a changé ailleurs (clavier, barre des tâches) : on suit.
    static double lastVolumeCheck = 0.0;
    if (app.settings.volumeBar && media_tab_visible() && now - lastVolumeCheck > 0.8)
    {
        lastVolumeCheck = now;
        const float volume = system_volume();
        if (volume >= 0.0f && app.volumeShown >= 0.0f && std::abs(volume - app.volumeShown) > 0.015f)
        {
            app.volumeShown = volume;
            app.rebuildRequested = true;
        }
    }
    if (!app.media) return;
#if defined(ISLAND_TEST_MEDIA)
    if (app.mediaSnapshot.title.empty())
    {
        MediaSessionSnapshot fake {};
        fake.bridgeLoaded = fake.serviceReady = fake.sessionAvailable = true;
        fake.canTogglePlayPause = fake.canSkipNext = fake.canSkipPrevious = true;
#if defined(ISLAND_TEST_LONG)
        fake.title = "J'AI ESSAY\xC3\x89 D'ENTRER DANS LA ZONE 51 ! (enqu\xC3\xAAte)";
#else
        fake.title = "FOMO";
#endif
        fake.artist = "Ziak";
        fake.durationMilliseconds = 150000;
        fake.positionMilliseconds = 38000;
        fake.playbackStatus = MediaSessionPlaybackStatus::ePlaying;
        fake.thumbnailPath = (current_executable_path().parent_path() / "test_art.png").string();
        fake.thumbnailRevision = 1;
        fake.revision = 1;
        app.mediaSnapshot = fake;
        app.mediaSnapshotTime = now;
        app.rebuildRequested = true;
    }
    return;
#endif
    if (lastRefresh < 0.0 || now - lastRefresh >= kRefreshInterval)
    {
        lastRefresh = now;
        const MediaSessionSnapshot before = app.mediaSnapshot;
        app.media->refresh();
        MediaSessionSnapshot after = app.media->snapshot();
        if (now < app.mediaOptimisticUntil && after.playbackStatus != before.playbackStatus &&
            after.title == before.title)
        {
            // Windows n'a pas encore pris en compte notre clic lecture/pause :
            // on garde l'état affiché pour éviter un aller-retour visible.
            after.playbackStatus = before.playbackStatus;
        }
        if (now < app.seekTargetUntil && after.title == before.title)
        {
            // Après un saut dans la musique, on ignore les anciennes positions
            // que Windows renvoie encore, jusqu'à ce qu'il arrive à la bonne.
            const std::int64_t expected = current_position_ms();
            if (std::llabs(after.positionMilliseconds - expected) > 1500)
            {
                after.positionMilliseconds = before.positionMilliseconds;
            }
            else
            {
                app.seekTargetUntil = 0.0;
            }
        }

        if (after.positionMilliseconds != before.positionMilliseconds ||
            after.playbackStatus != before.playbackStatus)
        {
            app.mediaLastPosition = after.positionMilliseconds;
            app.mediaSnapshotTime = now;
        }
        const bool changed =
            after.thumbnailRevision != before.thumbnailRevision ||
            after.playbackStatus != before.playbackStatus ||
            after.sessionAvailable != before.sessionAvailable ||
            after.title != before.title || after.artist != before.artist ||
            after.thumbnailPath != before.thumbnailPath || after.bridgeLoaded != before.bridgeLoaded;
        app.mediaSnapshot = after;
        if (changed) app.rebuildRequested = true;
    }


    (void)lastProgressRebuild;
}

// Envoie une commande au lecteur (lecture/pause, suivant...), avec réaction
// immédiate de l'icône.
std::function<void(const PointerInputEvent&)> media_command(MediaSessionCommand cmd)
{
    return [cmd](const PointerInputEvent&) {
        if (!app.media) return;
        app.media->send(cmd);
        const double t = now_seconds();
        if (cmd == MediaSessionCommand::eTogglePlayPause)
        {
            MediaSessionSnapshot& snap = app.mediaSnapshot;
            snap.positionMilliseconds = current_position_ms();
            snap.playbackStatus = snap.playbackStatus == MediaSessionPlaybackStatus::ePlaying ?
                MediaSessionPlaybackStatus::ePaused : MediaSessionPlaybackStatus::ePlaying;
            app.mediaSnapshotTime = t;
            app.mediaOptimisticUntil = t + 1.2;
        }
        lastRefresh = t - kRefreshInterval + 0.08;
        app.rebuildRequested = true;
    };
}

void media_visualiser(UiWindowContext& view, float right, float centreY, float maxHeight, float width, float gap)
{
    add_visualiser(view, right, centreY, maxHeight, width, gap);
}

void build_media(UiWindowContext& view)
{
    const MediaSessionSnapshot& snap = app.mediaSnapshot;
    const float width = expanded_size().x;

    if (!snap.bridgeLoaded || !media_active())
    {
        const char* title = snap.bridgeLoaded ? tr("Aucune musique en cours") : tr("Lecteur indisponible");
        const char* hint = snap.bridgeLoaded ?
            tr("Lance une musique (Spotify, YouTube...)") :
            tr("Il manque le fichier vibrance_win32_interop.dll");
        itext(view, title, 16.0f, colours::text())
            .at(UiAlignment::eMiddleLeft).offset(24.0f, -10.0f).layer(2);
        itext(view, hint, 12.0f, colours::muted())
            .at(UiAlignment::eMiddleLeft).offset(24.0f, 14.0f).layer(2);
        return;
    }

    // Pochette + titre + artiste.
    update_artwork(view);
    // Comme le lecteur de Vibrance : pochette carrée de 68, titre gras à côté.
    // Mesures prises au pixel sur la capture de Vibrance (île 468 x 258).
    const glm::vec2 artSize { 66.0f, 66.0f };
    const entt::entity art = artwork_view(view, artSize, 9.0f);
    view.ui.place(art).at(UiAlignment::eTopLeft).offset(kSideInset, 54.0f);
    const float textLeft = 104.0f;

    // Le titre laisse la place au visualiseur, à droite sur la même ligne.
    // Trop long, il défile en continu (comme Vibrance) au lieu d'être coupé.
    const float textWidth = width - textLeft - 76.0f;
    add_visualiser(view, 28.0f, 87.0f, 28.0f, 4.0f, 2.2f);
    const std::string artist = snap.artist.empty() ? snap.sourceApp : snap.artist;
    if (const std::string key = snap.title + "\n" + artist; key != app.marqueeKey)
    {
        // Nouveau morceau : le défilement repart du début.
        app.marqueeKey = key;
        app.marqueeStart = now_seconds();
    }
    marquee_text(view, snap.title, 15.0f, colours::text(), 700.0f, textLeft, 59.0f, textWidth);
    marquee_text(view, artist, 14.5f, colours::secondary(), 400.0f,
        textLeft, 78.0f, textWidth);

    // Volume de Windows, dans la ligne des onglets (entre les onglets et la roue).
    const float volume = app.settings.volumeBar ? system_volume() : -1.0f;
    if (volume >= 0.0f)
    {
        app.volumeShown = volume;
        const float rowCentre = 29.0f;
        const Media2DHandle icon = volume < 0.34f ? app.iconVolumeLow : app.iconVolume;
        if (icon.valid())
        {
            const entt::entity image = view.ui.media(icon, { 15.0f, 15.0f });
            view.ui.place(image).inside(app.island).at(UiAlignment::eTopLeft)
                .offset(150.0f, rowCentre - 7.5f).size(15.0f, 15.0f).layer(3);
            ui_tint_icon_media(view.ui.scene(), image, colours::fg(0x99));
        }
        UiSliderOptions options {};
        options.value = volume;
        options.minValue = 0.0f;
        options.maxValue = 1.0f;
        options.thumbDiameter = 14.0f;
        options.trackColor = colours::fg(0x2E);
        options.fillColor = colours::fg(0xCC);
        options.thumbColor = "#FFFFFFFF";
        options.outlineColor = "#00000000";
        options.thumbOutlineColor = "#00000033";
        options.outlineWidth = 0.0f;
        options.renderThumbShadow = false;
        options.onChanged = [](const SliderInputEvent& event) {
            set_system_volume(event.value);
            app.volumeShown = event.value;
        };
        options.onCommitted = options.onChanged;
        ui_create_slider(view.ui, app.island, UiAlignment::eTopLeft, { 174.0f, rowCentre - 2.0f },
            { 150.0f, 4.0f }, 3, 0, std::move(options));
    }

    // Barre de progression avec temps écoulé et temps restant.
    const std::int64_t duration = snap.durationMilliseconds;
    const std::int64_t position = current_position_ms();
    const float barLeft = kBarLeft;
    const float barWidth = width - barLeft * 2.0f;
    const float fraction = duration > 0 ?
        std::clamp(static_cast<float>(position) / static_cast<float>(duration), 0.0f, 1.0f) : 0.0f;
    // La barre s'épaissit quand on la fait glisser.
    const float thickness = app.seekDragging ? 13.0f : 9.0f;
    const float barY = kBarCentreY - thickness * 0.5f;
    iblock(view, colours::fg(0x2E), thickness * 0.5f)
        .at(UiAlignment::eTopLeft).offset(barLeft, barY).size(barWidth, thickness).layer(2);
    app.progressThickness = thickness;
    app.layoutScale = view.ui.scale();
    app.progressFill = iblock(view, colours::progress(), thickness * 0.5f)
        .at(UiAlignment::eTopLeft).offset(barLeft, barY)
        .size(std::max(barWidth * fraction, thickness), thickness).layer(3).entity();
    // Comme Vibrance : la partie remplie s'arrête net (bout droit) : un
    // petit bloc carré recouvre l'arrondi de droite.
    {
        const float w = std::max(barWidth * fraction, thickness);
        const float cap = w > thickness ? thickness * 0.5f : 0.0f;
        app.progressCap = iblock(view, colours::progress(), 0.0f)
            .at(UiAlignment::eTopLeft).offset(barLeft + w - cap, barY)
            .size(std::max(cap, 0.01f), thickness).layer(3).entity();
    }
    app.shownElapsed = format_ms(position, false);
    app.shownRemaining = format_ms(std::max<std::int64_t>(duration - position, 0), true);
    app.elapsedText = itext(view, app.shownElapsed, 12.5f, colours::secondary())
        .at(UiAlignment::eTopLeft).offset(kTimeInset, kBarCentreY - 5.0f).layer(2).entity();
    app.remainingText = itext(view, app.shownRemaining, 12.5f, colours::secondary())
        .at(UiAlignment::eTopRight).offset(-kTimeInset, kBarCentreY - 5.0f).layer(2).entity();

    // Commandes : précédent, lecture/pause, suivant.
    const bool playing = media_playing();
    const auto command = [](MediaSessionCommand cmd) {
        return [cmd](const PointerInputEvent&) {
            if (!app.media) return;
            app.media->send(cmd);
            const double t = now_seconds();
            if (cmd == MediaSessionCommand::eTogglePlayPause)
            {
                // Réaction immédiate : on inverse l'icône sans attendre Windows.
                MediaSessionSnapshot& snap = app.mediaSnapshot;
                snap.positionMilliseconds = current_position_ms();
                snap.playbackStatus = snap.playbackStatus == MediaSessionPlaybackStatus::ePlaying ?
                    MediaSessionPlaybackStatus::ePaused : MediaSessionPlaybackStatus::ePlaying;
                app.mediaSnapshotTime = t;
                app.mediaOptimisticUntil = t + 1.2;
            }
            lastRefresh = t - kRefreshInterval + 0.08; // relire Windows très vite
            app.rebuildRequested = true;
        };
    };
    // Commandes aux dimensions de Vibrance : lecture/pause 30 x 36,
    // précédent/suivant 44 x 24, espacées de 82, centrées à 212 du haut.
    constexpr float controlsY = 210.5f;
    glyph_button(view, app.iconPreviousBig, { 43.0f, 24.0f }, { 64.0f, 48.0f },
        { -78.0f, controlsY }, snap.canSkipPrevious, command(MediaSessionCommand::eSkipPrevious));
    glyph_button(view, playing ? app.iconPauseBig : app.iconPlayBig, { 28.0f, 33.6f }, { 56.0f, 56.0f },
        { 0.0f, controlsY }, snap.canTogglePlayPause, command(MediaSessionCommand::eTogglePlayPause));
    glyph_button(view, app.iconNextBig, { 43.0f, 24.0f }, { 64.0f, 48.0f },
        { 78.0f, controlsY }, snap.canSkipNext, command(MediaSessionCommand::eSkipNext));
}

void build_media_compact(UiWindowContext& view)
{
    // Pochette à gauche, visualiseur à droite.
    // Mesures relevées sur une capture plein écran de Vibrance (pilule 220 x 37).
    update_artwork(view);
    if (app.settings.artInPill)
    {
        const glm::vec2 artSize = artwork_size({ 24.0f, 24.0f });
        const entt::entity art = artwork_view(view, artSize, 4.0f);
        view.ui.place(art).at(UiAlignment::eMiddleLeft).offset(13.0f, 0.0f);
    }
    add_visualiser(view, 12.0f, static_cast<float>(sizes::kCompactHeight) * 0.5f, 22.0f, 2.8f, 2.2f);
    // Survol du visualiseur : il s'assombrit sous le bouton lecture/pause blanc
    // de la vue classique (un clic met en pause / relance).
    if (app.onVisualiser && app.settings.visualiser)
    {
        const float h = static_cast<float>(sizes::kCompactHeight);
        const float barsWidth = static_cast<float>(kVisualiserBars) * (2.8f + 2.2f);
        const glm::vec3 rgb = colours::island_rgb();
        char veil[16];
        std::snprintf(veil, sizeof(veil), "#%02X%02X%02XA6", static_cast<int>(rgb.r * 255.0f), static_cast<int>(rgb.g * 255.0f),
            static_cast<int>(rgb.b * 255.0f));
        iblock(view, veil, 4.0f).at(UiAlignment::eTopRight).offset(-8.0f, h * 0.5f - 13.0f)
            .size(barsWidth + 8.0f, 26.0f).layer(4);
        const Media2DHandle icon = media_playing() ? app.iconPauseBig : app.iconPlayBig;
        if (icon.valid())
        {
            const glm::vec2 size { 11.0f, 13.0f };
            const entt::entity image = view.ui.media(icon, size);
            view.ui.place(image).inside(app.island).at(UiAlignment::eTopRight)
                .offset(-(12.0f + barsWidth * 0.5f - size.x * 0.5f), h * 0.5f - size.y * 0.5f).size(size).layer(5);
            ui_tint_icon_media(view.ui.scene(), image, "#FFFFFFFF");
        }
    }
}

void media_seek_update()
{
#if defined(_WIN32)
    static bool wasDown = false;
    const bool down = (GetAsyncKeyState(VK_LBUTTON) & 0x8000) != 0;
    const MediaSessionSnapshot& snap = app.mediaSnapshot;
    const bool usable = media_tab_visible() && island_content_ready() && media_active() &&
        snap.durationMilliseconds > 0;
    if (!usable)
    {
        app.seekDragging = false;
        wasDown = down;
        return;
    }

    POINT cursor {};
    GetCursorPos(&cursor);
    const glm::vec2 origin = island_screen_origin();
    const float factor = std::max(app.settings.openScale * screen_factor(), 0.1f); // île ouverte mise à l'échelle
    const glm::vec2 local {
        (static_cast<float>(cursor.x) - origin.x) / app.scale / factor,
        (static_cast<float>(cursor.y) - origin.y) / app.scale / factor };
    const float barWidth = expanded_size().x - kBarLeft * 2.0f;
    const auto position_at = [&]() {
        const float fraction = std::clamp((local.x - kBarLeft) / barWidth, 0.0f, 1.0f);
        return static_cast<std::int64_t>(fraction * static_cast<float>(snap.durationMilliseconds));
    };
    // Zone de clic plus haute que la barre, pour qu'elle soit facile à attraper.
    const bool overBar = local.x >= kBarLeft - 6.0f && local.x <= kBarLeft + barWidth + 6.0f &&
        local.y >= kBarY - 10.0f && local.y <= kBarY + 16.0f;

    if (down && !wasDown && overBar)
    {
        app.seekDragging = true;
        app.seekPreviewMs = position_at();
        app.rebuildRequested = true;
    }
    else if (down && app.seekDragging)
    {
        app.seekPreviewMs = position_at();
    }
    else if (!down && app.seekDragging)
    {
        app.seekDragging = false;
        const std::int64_t target = app.seekPreviewMs;
        if (app.media) app.media->seek(target);
        // On affiche tout de suite la nouvelle position.
        const double t = now_seconds();
        app.mediaSnapshot.positionMilliseconds = target;
        app.mediaSnapshotTime = t;
        app.seekTargetUntil = t + 2.0;
        lastRefresh = t - kRefreshInterval + 0.15;
        app.rebuildRequested = true;
    }
    wasDown = down;
#endif
}

void media_refresh_progress()
{
    if (!media_tab_visible() || !island_content_ready() || !media_active() || !app.scene || !app.font)
    {
        return;
    }
    entt::registry& registry = app.scene->registry();
    if (app.progressFill == entt::null || !registry.valid(app.progressFill))
    {
        return;
    }
    const MediaSessionSnapshot& snap = app.mediaSnapshot;
    const std::int64_t duration = snap.durationMilliseconds;
    const std::int64_t position = current_position_ms();
    const float barWidth = expanded_size().x - kBarLeft * 2.0f;
    const float fraction = duration > 0 ?
        std::clamp(static_cast<float>(position) / static_cast<float>(duration), 0.0f, 1.0f) : 0.0f;

    if (Layout2DComponent* layout = registry.try_get<Layout2DComponent>(app.progressFill))
    {
        const glm::vec2 size = scaled_size(
            std::max(barWidth * fraction, app.progressThickness), app.progressThickness, app.layoutScale);
        if (std::abs(layout->size.x - size.x) > 0.25f)
        {
            layout->size = size;
            app.scene->mark_dirty(app.progressFill);
            if (app.progressCap != entt::null && registry.valid(app.progressCap))
                if (Layout2DComponent* capLayout = registry.try_get<Layout2DComponent>(app.progressCap))
                {
                    const float t = app.progressThickness;
                    const float w = std::max(barWidth * fraction, t);
                    const float cap = w > t ? t * 0.5f : 0.0f;
                    capLayout->offset = scaled_offset(kBarLeft + w - cap, kBarCentreY - t * 0.5f, app.layoutScale);
                    capLayout->size = scaled_size(std::max(cap, 0.01f), t, app.layoutScale);
                    app.scene->mark_dirty(app.progressCap);
                }
        }
    }
    const std::string elapsed = format_ms(position, false);
    if (elapsed != app.shownElapsed && app.elapsedText != entt::null && registry.valid(app.elapsedText))
    {
        set_text_entity(*app.scene, *app.font, app.elapsedText, elapsed);
        app.shownElapsed = elapsed;
    }
    const std::string remaining = format_ms(std::max<std::int64_t>(duration - position, 0), true);
    if (remaining != app.shownRemaining && app.remainingText != entt::null && registry.valid(app.remainingText))
    {
        set_text_entity(*app.scene, *app.font, app.remainingText, remaining);
        app.shownRemaining = remaining;
    }
}

// ---------------------------------------------------- visualiseur audio ---
namespace
{
std::unique_ptr<AudioSpectrumProcessor> spectrum;
std::unique_ptr<AudioLoopbackCapture> capture;
}

void audio_visualiser_start()
{
    AudioSpectrumOptions options {};
    options.normalisationPeakTarget = 0.6f; // compense aussi le volume du lecteur
    spectrum = std::make_unique<AudioSpectrumProcessor>(options);
    spectrum->set_normalisation_enabled(true);
    if (AudioLoopbackCapture::platform_supported())
    {
        // Le son de tout l'ordinateur, comme Vibrance par défaut.
        capture = std::make_unique<AudioLoopbackCapture>(*spectrum);
        capture->start();
    }
}

void audio_visualiser_stop()
{
    if (capture) capture->stop();
    capture.reset();
    spectrum.reset();
}

void audio_visualiser_update(double dt)
{
    if (!spectrum || !app.scene) return;
    spectrum->update(dt);
    app.audioLevels = spectrum->levels();
#if defined(ISLAND_TEST_MEDIA)
    {
        const double t = now_seconds();
        for (std::size_t i = 0; i < app.audioLevels.size(); ++i)
        {
            app.audioLevels[i] = 0.08f * (0.5f + 0.5f * static_cast<float>(std::sin(t * (3.0 + static_cast<double>(i)) + static_cast<double>(i))));
        }
    }
#endif
    // Normalisation : on suit le niveau le plus fort de ces dernières secondes
    // (montée rapide, descente lente) et on s'en sert comme référence. Fort ou
    // faible, le son remplit toujours bien les barres.
    float loudest = 0.0f;
    for (float level : app.audioLevels) loudest = std::max(loudest, level);
    if (loudest > app.audioPeak) app.audioPeak = loudest;
    else app.audioPeak = std::max(0.02f, app.audioPeak * std::exp(-static_cast<float>(dt) * 0.35f));
    const bool silent = loudest < 0.004f;

    entt::registry& registry = app.scene->registry();
    const bool playing = media_playing();
    for (std::size_t i = 0; i < app.visualiserBars.size(); ++i)
    {
        const App::VisualiserBar& bar = app.visualiserBars[i];
        if (bar.entity == entt::null || !registry.valid(bar.entity)) continue;
        Layout2DComponent* layout = registry.try_get<Layout2DComponent>(bar.entity);
        if (!layout) continue;
        const std::size_t band = app.audioLevels.empty() ? 0 : (i % app.audioLevels.size());
        float level = 0.0f;
        if (playing && !silent && !app.audioLevels.empty())
        {
            level = std::clamp(app.audioLevels[band] / (app.audioPeak * 0.9f), 0.0f, 1.0f);
            level = std::pow(level, 0.8f); // un peu plus d'amplitude sur les sons faibles
        }
        const float height = bar.minHeight + (bar.maxHeight - bar.minHeight) * level;
        const glm::vec2 size = scaled_size(bar.width, height, app.layoutScale);
        if (std::abs(layout->size.y - size.y) > 0.25f)
        {
            layout->size = size;
            layout->offset = scaled_offset(-bar.right, bar.centreY - height * 0.5f, app.layoutScale);
            if (Media2DComponent* media = registry.try_get<Media2DComponent>(bar.entity))
            {
                media->size = size;
            }
            app.scene->mark_dirty(bar.entity);
        }
    }
}

void media_marquee_update()
{
    for (const App::Marquee& marquee : app.marquees) marquee_place(marquee);
}
