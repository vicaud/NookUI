// Réglages de l'îlot : chargés au démarrage, enregistrés à chaque changement
// dans %APPDATA%\NookUI\reglages.ini.
#pragma once

#include <array>

struct Settings
{
    int language = -1;           // -1 : pas encore choisie (langue de Windows)

    // Apparence
    int accent = 0;              // index dans la palette d'accents
    bool glass = true;           // effet verre flouté (module de composition)
    bool liquidGlass = false;
    int introVersion = 0;          // dernière version dont l'animation d'accueil a été jouée
    float liquidRefraction = 0.7f; // Liquid : réflexion / déformation (0–1)
    float liquidBlur = 0.0f;        // Liquid : flou du fond (0–1)
    float liquidDispersion = 0.0f;  // Liquid : bords irisés (0–1)
    bool liquidRimAnimated = false; // Liquid : reflet animé
    float liquidTint = 0.06f;       // Liquid : teinte blanche (0–0,5)
    float liquidSaturation = 1.0f;  // Liquid : saturation (0–2)
    float liquidRim = 0.6f;        // Liquid : reflets sur les bords (0–1)    // vrai liquid glass du moteur (bêta, extension DWM, droits admin)
    float glassStrength = 0.72f; // 0 = presque noir en bas, 1 = très transparent
    float pillScale = 1.0f;      // taille de la pilule (0.5 .. 1.3)
    bool fitScreen = true;       // réduire l'île sur les petits écrans (réglages de base : écran de 1440 px de haut)
    float openScale = 1.0f;      // taille de l'île ouverte (0.75 .. 1.25)
    float pillWidth = 1.0f;      // largeur de la pilule, en plus de la taille (0.6 .. 1.6)
    float pillHeight = 1.0f;     // hauteur de la pilule, en plus de la taille (0.6 .. 1.6)
    float offsetX = 0.0f;        // décalage horizontal de l'îlot (pixels, -400 .. 400)
    float topGap = 15.0f;        // écart avec le haut de l'écran (0 .. 60)
    int displayMode = 0;         // 0 classique, 1 compact, 2 veille
    bool dock = false;           // collé au bord haut de l'écran (encoche)
    int standbyLeft = 0;         // veille : widget affiché à gauche
    int standbyRight = 0;        // veille : widget affiché à droite
    int stackLeft = 123;         // veille : pile de gauche (un chiffre par widget : 1 horloge, 2 date, 3 météo...)
    int stackRight = 456;        // veille : pile de droite (4 lecteur, 5 minuteur, 6 chrono)
    bool lightTheme = false;     // îlot clair
    bool shadow = true;          // ombre portée

    // Comportement
    bool startWithWindows = false;
    bool openOnHover = true;     // sinon au clic
    int openDelay = 1;           // 0 rapide, 1 normal, 2 lent
    int defaultTab = 0;          // 0 dernier utilisé, 1 lecteur, 2 minuteur, 3 chrono
    int screen = 0;              // 0 = écran principal, sinon numéro d'écran
    bool hideInFullscreen = true;

    // Minuteur
    int timerSound = 1;          // 0 aucun, sinon index dans la liste des sons
    bool openOnTimerEnd = true;
    std::array<int, 3> favourites { 5, 15, 25 }; // durées favorites (minutes)

    // Lecteur
    bool visualiser = true;
    int visualiserColour = 0;    // 0 pochette, 1 blanc, 2 accent
    bool artInPill = true;
    bool volumeBar = true;       // curseur de volume dans le lecteur
    bool notifications = true;   // notifications Windows dans la pilule
    bool batteryAlerts = true;   // charge et batterie faible
    bool levelHud = true;        // volume et luminosité dans la pilule
    bool clipboardPreview = true;// aperçu de ce qui est copié
    bool doNotDisturb = true;    // plein écran : pas d'ouverture au survol ni d'annonces
    bool soundEffects = true;    // petits sons (connexion, notification, charge...)
    bool autoStandby = false;    // veille automatique quand le PC est branché et inactif
    int autoStandbyDelay = 1;    // 0 : 1 min, 1 : 5 min, 2 : 10 min

    // Divers
    bool shortcutOffered = false; // raccourci du bureau déjà créé une fois
};

#include <filesystem>
std::filesystem::path settings_path(); // %APPDATA%\\VibranceIsland\\reglages.ini
void settings_load();
void settings_save();
// Inscrit (ou retire) l'application du lancement automatique de Windows.
bool settings_apply_start_with_windows(bool enabled);

// Sons de fin de minuteur (index 0 = aucun).
int timer_sound_count();
const char* timer_sound_name(int index);
void timer_sound_play(int index);
