// État partagé de l'application : un seul endroit pour toutes les données.
#pragma once

#include <vibranceUI/engine.h>

#include "settings.h"
#include "i18n.h"

#include <chrono>
#include <cstdint>
#include <string>
#include <vector>

// ----------------------------------------------------------------- chrono ---
class Stopwatch
{
public:
    using Clock = std::chrono::steady_clock;
    void start() { if (!running_) { startTime_ = Clock::now(); running_ = true; } }
    void stop() { if (running_) { accumulated_ += Clock::now() - startTime_; running_ = false; } }
    void reset() { accumulated_ = Clock::duration::zero(); running_ = false; }
    bool running() const { return running_; }
    long long elapsed_ms() const
    {
        Clock::duration total = accumulated_;
        if (running_) total += Clock::now() - startTime_;
        return std::chrono::duration_cast<std::chrono::milliseconds>(total).count();
    }
private:
    Clock::time_point startTime_ {};
    Clock::duration accumulated_ = Clock::duration::zero();
    bool running_ = false;
};

// ------------------------------------------------------------------ types ---
enum class Tab { eMedia, eTimer, eStopwatch, eSettings, eShelf };

// Bulles à côté de la pilule.
enum class Bubble { eTimer, eStopwatch };

// L'îlot a deux formes : la pilule (réduite) et le panneau (agrandi).
enum class IslandMode { eCompact, eExpanded };

// Couleurs : thème sombre (Vibrance) ou clair, et couleur d'accent choisie
// dans les réglages. Toutes au format « #RRGGBBAA ».
namespace colours
{
std::string island();            // fond de l'îlot
std::string text();              // texte principal
std::string fg(unsigned alpha);  // texte/traits en transparence (blanc ou noir)
std::string muted();             // texte atténué
std::string secondary();         // gris des sous-titres et des temps
std::string progress();          // remplissage de la barre de lecture
std::string accent(float alpha = 1.0f);
std::string accent_soft();       // fond léger d'un bouton d'accent
std::string accent_soft_hover();
std::string accent_dark();       // fond plein d'un bouton d'accent (« Démarrer »)
std::string accent_dark_hover();
std::string red();
glm::vec3 island_rgb();
glm::vec3 accent_rgb();
int accent_count();
}

// Tailles logiques (avant mise à l'échelle de l'écran).
namespace sizes
{
// Chaque onglet a sa propre taille, comme dans Vibrance.
inline constexpr glm::vec2 kMediaSize { 468.0f, 258.0f };
inline constexpr glm::vec2 kTimerSize { 600.0f, 206.0f };       // réglage
inline constexpr glm::vec2 kTimerActiveSize { 600.0f, 118.0f }; // en cours
inline constexpr glm::vec2 kStopwatchSize { 600.0f, 206.0f };
inline constexpr glm::vec2 kSettingsSize { 498.0f, 258.0f };
inline constexpr glm::vec2 kShelfSize { 498.0f, 196.0f };
inline constexpr int kCompactWidth = 160;
inline constexpr int kCompactActiveWidth = 220;
inline constexpr int kCompactHeight = 37;
inline constexpr int kTopMargin = 15;
inline constexpr float kExpandedRadius = 46.0f;
// Coins « squircle » (courbe continue façon iPhone) mesurés au pixel près sur
// les captures de Vibrance, en haut comme en bas.
inline constexpr float kCornerRadius = 88.0f;
// Verre façon Vibrance : noir opaque jusqu'à 23 % de la hauteur, puis fondu
// jusqu'à 17 % de noir en bas, sur le fond flouté.
inline constexpr float kGlassStart = 0.23f;
inline constexpr float kGlassBottomAlpha = 0.17f;
inline constexpr float kGlassBlur = 30.0f;
// Ombre portée, d'après Vibrance (un peu renforcée) : noire, sans décalage.
inline constexpr float kShadowOpacity = 0.62f;
inline constexpr float kShadowBlur = 22.0f;
// La fenêtre garde toujours cette taille ; seule la forme noire s'anime dedans.
inline constexpr int kWindowWidth = 780; // de quoi loger l'île ouverte à 125 %
inline constexpr int kWindowHeight = 620;
inline constexpr glm::vec2 kCompactModeSize { 560.0f, 116.0f }; // affichage « compact »
inline constexpr glm::vec2 kStandbySize { 480.0f, 236.0f };     // affichage « veille » // l'îlot commence à kTopMargin : place pour l'ombre au-dessus
}

struct App
{
    // Données
    IslandMode mode = IslandMode::eCompact;
    Tab tab = Tab::eTimer;
    CountdownTimer timer { 5u * 60u };
    CountdownTimerStatus lastTimerStatus = CountdownTimerStatus::eIdle;
    Stopwatch stopwatch;
    std::vector<long long> laps;
    long long lastLapMark = 0;

    // Fenêtre
    UiWindow* window = nullptr;
    float scale = 1.0f; // pixels par unité logique
    bool composition = false; // module d'affichage de Vibrance présent ?

    // Animation de la forme (en unités logiques), avec un petit rebond.
    float shapeWidth = static_cast<float>(sizes::kCompactWidth);
    float shapeHeight = static_cast<float>(sizes::kCompactHeight);
    float velocityWidth = 0.0f;
    float velocityHeight = 0.0f;
    bool animating = false;
    Settings settings;
    int settingsPage = 0;            // 0 accueil, 1 apparence, 2 comportement, 3 minuteur, 4 lecteur
    entt::entity islandBody = entt::null; // la forme (pour changer son verre sans tout redessiner)
    Tab lastTab = Tab::eMedia;       // onglet à rouvrir après les réglages
    double rebuildAt = -1.0;
    float appliedTop = 15.0f;        // écart avec le haut actuellement appliqué
    bool appliedDock = false;
    bool placementDirty = false;
    bool pillHovered = false;
    std::string deviceName;          // appareil audio qui vient de se connecter
    int deviceBattery = -1;
    double deviceUntil = -1.0;       // fin de l'annonce dans la pilule
    bool onVisualiser = false;       // souris sur le visualiseur de la pilule
    // Annonce temporaire dans la pilule (notification, volume, batterie...).
    struct Banner
    {
        enum Kind { eNone, eVolume, eBrightness, eClipboard, eBattery, eCharging, eDevice, eNotification, eFocus } kind = eNone;
        double until = -1.0;
        std::string title, text, iconPath;
        int value = -1;
        std::uint32_t id = 0;
        std::string activationTarget, activationArguments;
        int activationKind = 0;
    } banner;
    // Étagère : fichiers ou textes déposés sur l'île, à reprendre plus tard.
    struct ShelfItem { bool text = false; std::string path; std::string name; };
    std::vector<ShelfItem> shelf;
    std::string notificationMessage; // message de la notification affichée
    bool shelfDragOver = false;
    bool autoStandby = false;        // veille automatique (branché + inactif)
    glm::vec2 monitorSize { 1920.0f, 1080.0f }; // écran de l'île, en pixels logiques
    float screenFactor = 1.0f;       // réduction automatique selon l'écran (1 sur un écran de 1440 px de haut)
    void* quitEvent = nullptr;       // signalé quand une nouvelle version démarre
    bool doNotDisturb = false;       // plein écran : pas d'ouverture au survol ni d'annonces
    float clipOverflow = 0.0f;       // dépassement de la découpe au-dessus de l'écran (dock)        // souris sur la pilule (elle grossit un peu)     // réglages de placement à appliquer au prochain repli
    int wheelSteps = 0;              // crans de molette reçus (mode veille)
    entt::entity previewPill = entt::null; // aperçu dans les réglages de placement
    entt::entity standbyTimerText = entt::null;
    entt::entity standbyStopwatchText = entt::null;
    entt::entity standbyClockText = entt::null;
    std::string standbyShown[3];         // redessin différé (laisse finir l'animation d'un interrupteur)
    double glassSince = -1.0; // (inutilisé) ancien fondu du verre
    glm::vec3 backdropColour { 0.35f, 0.35f, 0.38f };
    bool backdropReady = false; // photo du fond envoyée au moteur (acrylique) // teinte moyenne du fond sous l'îlot
    float layoutWidth = 0.0f;  // taille de mise en page du contenu (taille finale)
    float layoutHeight = 0.0f;
    entt::entity island = entt::null; // la forme noire, parent de tout le contenu

    // Icônes (chargées une seule fois)
    bool iconsLoaded = false;
    Media2DHandle iconMusic {};
    Media2DHandle iconTimer {};
    Media2DHandle iconStopwatch {};
    Media2DHandle iconSettings {};
    Media2DHandle iconPlay {};
    Media2DHandle iconPause {};
    Media2DHandle iconClose {};
    Media2DHandle iconPointer {};
    Media2DHandle iconPrevious {};
    Media2DHandle iconNext {};
    Media2DHandle iconPlayBig {};
    Media2DHandle iconPauseBig {};
    Media2DHandle iconPreviousBig {};
    Media2DHandle iconNextBig {};
    Media2DHandle iconVolume {};
    Media2DHandle iconVolumeLow {};
    Media2DHandle iconShelf {};
    Media2DHandle iconChevronLeft {};
    Media2DHandle iconChevronRight {};
    struct BubbleRing
    {
        entt::entity entity = entt::null;
        Bubble kind = Bubble::eTimer;
    };
    std::vector<BubbleRing> bubbleRings; // anneaux des bulles de la pilule
    float volumeShown = -1.0f; // volume affiché par le curseur du lecteur

    // Lecteur de musique (données lues depuis Windows)
    GlobalMediaSession* media = nullptr;
    MediaSessionSnapshot mediaSnapshot {};
    double mediaSnapshotTime = 0.0; // moment où la position a été lue
    std::int64_t mediaLastPosition = -1;
    Media2DHandle artwork {};
    std::uint64_t artworkRevision = 0;
    std::string artworkSource;
    double artworkRetryAt = 0.0;
    double seekTargetUntil = 0.0;       // après un saut, on garde la position visée
    std::int64_t seekTargetMs = -1;
    // Éléments de la barre de lecture, mis à jour sur place (sans tout redessiner)
    entt::entity progressFill = entt::null;
    entt::entity progressCap = entt::null;
    Media2DHandle linuxBackdrop {}; // Linux : photo floutée de l'écran sous l'îlot // bout droit de la partie remplie
    entt::entity elapsedText = entt::null;
    entt::entity remainingText = entt::null;
    float progressThickness = 6.0f;
    LayoutScale layoutScale {};
    std::string shownElapsed;
    std::string shownRemaining;

    // Visualiseur audio : barres qui suivent le son, redimensionnées sur place
    struct VisualiserBar
    {
        entt::entity entity = entt::null;
        float right = 0.0f;   // distance au bord droit de l'îlot
        float centreY = 0.0f; // centre vertical
        float maxHeight = 0.0f;
        bool artwork = false; // barre « peinte » avec la pochette floutée
        float width = 3.0f;
        float minHeight = 3.0f;
    };
    std::vector<VisualiserBar> visualiserBars;

    // Textes trop longs qui défilent en continu (titre, artiste), comme Vibrance
    struct Marquee
    {
        entt::entity entity = entt::null;
        float left = 0.0f;   // position de départ dans la zone visible
        float top = 0.0f;
        float period = 0.0f; // largeur du texte + espace avant sa répétition
        std::string key;     // texte d'origine : le défilement continue après un redessin
    };
    std::vector<Marquee> marquees;
    std::string marqueeKey;
    double marqueeStart = 0.0;
    std::vector<float> audioLevels;
    float audioPeak = 0.2f; // niveau de référence pour la normalisation
    double mediaOptimisticUntil = 0.0; // on garde notre état le temps que Windows suive
    bool seekDragging = false;          // glissement sur la barre de lecture
    std::int64_t seekPreviewMs = 0;

    // Règle graduée du minuteur (en minutes, valeur décimale pendant le geste)
    float dialValue = 5.0f;
    float dialTarget = 5.0f;
    bool dialDragging = false;
    bool dialSnapping = false;

    // Scène actuelle (renouvelée à chaque reconstruction)
    Renderer2DScene* scene = nullptr;
    const Renderer2DFontAtlas* font = nullptr;
    entt::entity liveText = entt::null; // texte du temps mis à jour à chaque image
    std::string shownLiveText;

    // Demandes traitées dans la boucle principale (jamais pendant un clic)
    bool rebuildRequested = false;
    bool quitRequested = false;
    bool expandRequested = false;
};

extern App app;

// ---------------------------------------------------------------- outils ---
double now_seconds();
std::string format_stopwatch(long long ms);
std::string timer_text();
std::string timer_display_text();
bool activity_running(); // un minuteur ou un chrono en cours ?
std::string compact_activity_text();

// Construction de l'interface (pages.cpp)
void build_scene(UiWindowContext& view);

// Gestion de l'îlot : forme, position, survol (island.cpp)
void island_initialise();
void island_update(double dt); // survol + animation, appelée à chaque image
glm::vec2 island_target_size();
glm::vec2 expanded_size(); // taille de l'îlot ouvert pour l'onglet courant
float island_progress(); // 0 = pilule, 1 = îlot ouvert
bool island_content_ready(); // la forme est-elle arrivée à sa taille finale ?
glm::vec2 island_screen_origin(); // coin haut-gauche de la forme, en pixels écran

// Lecteur de musique (media_page.cpp)
void media_update(double now);
void media_seek_update(); // clic / glissement sur la barre de lecture
void settings_scroll_update();
// Mise à jour depuis GitHub (update.cpp).
inline constexpr int kUpdateActivation = 9001; // activationKind de l'annonce de mise à jour
void update_start();
// Animation d'accueil (premier lancement et après chaque mise à jour).
struct IntroFrame { glm::vec2 monitor { 0.0f }; glm::vec4 pill { 0.0f }; glm::vec2 origin { 0.0f }; }; // en points logiques
IntroFrame island_intro_enter();
void island_intro_leave();
void shelf_attach_drop(entt::registry& registry, entt::entity body);
bool intro_needed();
void intro_build(UiWindowContext& view); // appelée par build_scene pendant l'animation
bool intro_active();
void intro_start(const IntroFrame& frame);
void intro_update(); // fin de l'animation → false
void update_poll();
bool update_activate(); // glisser la barre de défilement des réglages
void media_marquee_update(); // fait défiler les textes trop longs
void media_refresh_progress(); // fait avancer la barre sans tout redessiner
void audio_visualiser_start();
void audio_visualiser_stop();
void audio_visualiser_update(double dt); // fait bouger les barres au rythme du son
bool media_active(); // une musique est-elle chargée ?
bool media_playing();

// Règle graduée du minuteur : glisser pour choisir la durée (timer_page.cpp)
void timer_dial_update(double dt);
struct IslandCorner
{
    float radius = 0.0f;
    float squircle = 0.0f; // 0 = arrondi circulaire (pilule), 1 = squircle
};
IslandCorner island_corner(bool top);
float island_corner_radius();
void build_island_shape(UiWindowContext& view);
float island_fill_alpha(float y);
float glass_bottom_alpha(); // opacité du fond de l'îlot tout en bas (verre)
void island_refresh_style(); // réapplique couleurs/verre de la forme sur place
float settings_page_height(); // hauteur de l'îlot sur la page de réglages en cours
int island_monitor_count();
void island_capture_backdrop(); // photo du fond pour l'acrylique
bool desktop_shortcut_exists();
bool create_desktop_shortcut();
// Bulle du minuteur à côté de la pilule (quand un média joue en même temps).
std::vector<Bubble> island_bubbles(); // bulles à droite de la pilule (minuteur, chrono)
glm::vec4 bubble_rect(int index);     // x, y, largeur, hauteur dans la fenêtre (unités logiques)
bool stopwatch_active();              // chrono lancé ou en pause avec un temps
void timer_bubble_update();           // fait avancer les anneaux sans tout redessiner
float system_volume();          // volume de Windows (0..1, -1 si indisponible)
void set_system_volume(float level);
void island_reposition();
float island_top();          // écart entre le haut de la fenêtre et l'îlot (0 en mode dock)
float compact_height();      // hauteur de la pilule
bool fullscreen_app_active();
bool standby_view();
void liquid_glass_diagnostic();
inline constexpr const char* kAppVersion = "v73";         // affichage veille (réglage ou veille automatique)
float compact_width();
float screen_factor();       // réduction selon l'écran (si « Adapter à l'écran »)       // largeur de la pilule (selon son contenu)
glm::vec2 classic_size();    // taille de l'îlot ouvert en affichage classique
float compact_content_scale(); // échelle du contenu de la pilule
float dock_flare();          // taille des raccords courbes du mode dock (0 sinon)
bool dock_active();
void island_request_reposition(); // appliquer les réglages de placement dès que l'îlot est replié // replace l'îlot (changement d'écran) // opacité du noir de l'îlot à cette hauteur
