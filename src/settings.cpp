#include "settings.h"
#include "app.h"
#include "i18n.h"

#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <string>
#include <vector>
#include <algorithm>

#if defined(__linux__)
#include "linux_desktop.h"
#endif
#if defined(_WIN32)
#include <windows.h>
#include <mmsystem.h>
#endif

std::filesystem::path settings_path()
{
#if defined(_WIN32)
    if (const wchar_t* appData = _wgetenv(L"APPDATA"))
    {
        // NookUI (anciennement VibranceIsland) : on reprend les anciens réglages.
        const std::filesystem::path base(appData);
        const std::filesystem::path file = base / L"NookUI" / L"reglages.ini";
        static bool migrated = false;
        if (!migrated)
        {
            migrated = true;
            std::error_code ec;
            const std::filesystem::path old = base / L"VibranceIsland" / L"reglages.ini";
            if (!std::filesystem::exists(file, ec) && std::filesystem::exists(old, ec))
            {
                std::filesystem::create_directories(file.parent_path(), ec);
                std::filesystem::copy_file(old, file, ec);
            }
        }
        return file;
    }
#else
    // Linux : ~/.config/NookUI/reglages.ini ; macOS : ~/Library/Application Support/NookUI
    std::filesystem::path base;
#if defined(__APPLE__)
    if (const char* home = std::getenv("HOME"); home && *home) base = std::filesystem::path(home) / "Library" / "Application Support";
#else
    if (const char* xdg = std::getenv("XDG_CONFIG_HOME"); xdg && *xdg) base = xdg;
    else if (const char* home = std::getenv("HOME"); home && *home) base = std::filesystem::path(home) / ".config";
#endif
    if (!base.empty())
    {
        std::error_code ec;
        std::filesystem::create_directories(base / "NookUI", ec);
        return base / "NookUI" / "reglages.ini";
    }
#endif
    return current_executable_path().parent_path() / "reglages.ini";
}

namespace
{

#if defined(_WIN32)
constexpr const wchar_t* kRunKey = L"Software\\Microsoft\\Windows\\CurrentVersion\\Run";
constexpr const wchar_t* kRunValue = L"NookUI";
constexpr const wchar_t* kOldRunValue = L"VibranceIsland";

bool start_with_windows_registered()
{
    HKEY key = nullptr;
    if (RegOpenKeyExW(HKEY_CURRENT_USER, kRunKey, 0, KEY_QUERY_VALUE, &key) != ERROR_SUCCESS) return false;
    const bool found = RegQueryValueExW(key, kRunValue, nullptr, nullptr, nullptr, nullptr) == ERROR_SUCCESS;
    RegCloseKey(key);
    return found;
}
#endif
} // namespace

namespace
{
// Une ligne « clé=valeur » par réglage.
struct Field
{
    const char* key;
    enum Kind { eBool, eInt, eFloat } kind;
    void* value;
};

std::vector<Field> fields(Settings& s)
{
    return {
        { "langue", Field::eInt, &s.language },
        { "accent", Field::eInt, &s.accent },
        { "verre", Field::eBool, &s.glass },
        { "liquid_glass", Field::eBool, &s.liquidGlass },
        { "intro_version", Field::eInt, &s.introVersion },
        { "liquid_reflexion", Field::eFloat, &s.liquidRefraction },
        { "liquid_reflets", Field::eFloat, &s.liquidRim },
        { "liquid_flou", Field::eFloat, &s.liquidBlur },
        { "liquid_dispersion", Field::eFloat, &s.liquidDispersion },
        { "liquid_reflet_anime", Field::eBool, &s.liquidRimAnimated },
        { "liquid_teinte", Field::eFloat, &s.liquidTint },
        { "liquid_saturation", Field::eFloat, &s.liquidSaturation },
        { "intensite_verre", Field::eFloat, &s.glassStrength },
        { "taille_pilule", Field::eFloat, &s.pillScale },
        { "theme_clair", Field::eBool, &s.lightTheme },
        { "largeur_pilule", Field::eFloat, &s.pillWidth },
        { "taille_ile_ouverte", Field::eFloat, &s.openScale },
        { "adapter_ecran", Field::eBool, &s.fitScreen },
        { "hauteur_pilule", Field::eFloat, &s.pillHeight },
        { "decalage_x", Field::eFloat, &s.offsetX },
        { "ecart_haut", Field::eFloat, &s.topGap },
        { "affichage", Field::eInt, &s.displayMode },
        { "dock", Field::eBool, &s.dock },
        { "veille_gauche", Field::eInt, &s.standbyLeft },
        { "veille_droite", Field::eInt, &s.standbyRight },
        { "pile_gauche", Field::eInt, &s.stackLeft },
        { "notifications", Field::eBool, &s.notifications },
        { "alertes_batterie", Field::eBool, &s.batteryAlerts },
        { "volume_luminosite", Field::eBool, &s.levelHud },
        { "apercu_copie", Field::eBool, &s.clipboardPreview },
        { "ne_pas_deranger", Field::eBool, &s.doNotDisturb },
        { "veille_auto", Field::eBool, &s.autoStandby },
        { "effets_sonores", Field::eBool, &s.soundEffects },
        { "veille_auto_delai", Field::eInt, &s.autoStandbyDelay },
        { "pile_droite", Field::eInt, &s.stackRight },
        { "ombre", Field::eBool, &s.shadow },
        { "ouvrir_au_survol", Field::eBool, &s.openOnHover },
        { "delai_ouverture", Field::eInt, &s.openDelay },
        { "onglet_defaut", Field::eInt, &s.defaultTab },
        { "ecran", Field::eInt, &s.screen },
        { "cacher_plein_ecran", Field::eBool, &s.hideInFullscreen },
        { "son_minuteur", Field::eInt, &s.timerSound },
        { "ouvrir_fin_minuteur", Field::eBool, &s.openOnTimerEnd },
        { "favori_1", Field::eInt, &s.favourites[0] },
        { "favori_2", Field::eInt, &s.favourites[1] },
        { "favori_3", Field::eInt, &s.favourites[2] },
        { "visualiseur", Field::eBool, &s.visualiser },
        { "couleur_visualiseur", Field::eInt, &s.visualiserColour },
        { "pochette_pilule", Field::eBool, &s.artInPill },
        { "barre_volume", Field::eBool, &s.volumeBar },
        { "raccourci_cree", Field::eBool, &s.shortcutOffered },
    };
}
} // namespace

void settings_load()
{
    Settings& s = app.settings;
    std::ifstream file(settings_path());
    std::string line;
    std::vector<Field> all = fields(s);
    while (std::getline(file, line))
    {
        const std::size_t equal = line.find('=');
        if (equal == std::string::npos) continue;
        const std::string key = line.substr(0, equal);
        const std::string value = line.substr(equal + 1);
        for (Field& field : all)
        {
            if (key != field.key) continue;
            try
            {
                if (field.kind == Field::eBool) *static_cast<bool*>(field.value) = value.rfind("1", 0) == 0;
                else if (field.kind == Field::eInt) *static_cast<int*>(field.value) = std::stoi(value);
                else *static_cast<float*>(field.value) = std::stof(value);
            }
            catch (...) {}
        }
    }
    // Premier lancement : la langue de Windows.
    if (s.language < 0 || s.language >= language_count()) s.language = system_language();
    // Garde-fous si le fichier a été modifié à la main.
    s.accent = std::clamp(s.accent, 0, 5);
    s.glassStrength = std::clamp(s.glassStrength, 0.0f, 1.0f);
    s.liquidRefraction = std::clamp(s.liquidRefraction, 0.0f, 1.0f);
    s.liquidRim = std::clamp(s.liquidRim, 0.0f, 1.0f);
    s.liquidBlur = std::clamp(s.liquidBlur, 0.0f, 1.0f);
    s.liquidDispersion = std::clamp(s.liquidDispersion, 0.0f, 1.0f);
    s.liquidTint = std::clamp(s.liquidTint, 0.0f, 0.5f);
    s.liquidSaturation = std::clamp(s.liquidSaturation, 0.0f, 2.0f);
    s.pillScale = std::clamp(s.pillScale, 0.5f, 1.3f);
    s.pillWidth = std::clamp(s.pillWidth, 0.6f, 1.6f);
    s.openScale = std::clamp(s.openScale, 0.75f, 1.25f);
    s.pillHeight = std::clamp(s.pillHeight, 0.6f, 1.6f);
    s.offsetX = std::clamp(s.offsetX, -400.0f, 400.0f);
    s.topGap = std::clamp(s.topGap, 0.0f, 60.0f);
    s.displayMode = std::clamp(s.displayMode, 0, 2);
    s.standbyLeft = std::clamp(s.standbyLeft, 0, 5);
    s.standbyRight = std::clamp(s.standbyRight, 0, 5);
    if (s.stackLeft <= 0 || s.stackLeft > 654321) s.stackLeft = 123;
    if (s.stackRight <= 0 || s.stackRight > 654321) s.stackRight = 456;
    s.openDelay = std::clamp(s.openDelay, 0, 2);
    s.defaultTab = std::clamp(s.defaultTab, 0, 3);
    s.screen = std::max(s.screen, 0);
    s.timerSound = std::clamp(s.timerSound, 0, timer_sound_count() - 1);
    for (int& minutes : s.favourites) minutes = std::clamp(minutes, 1, 120);
    s.visualiserColour = std::clamp(s.visualiserColour, 0, 2);
#if defined(_WIN32)
    // Toujours l'état réel de Windows (l'utilisateur a pu le changer ailleurs).
#if defined(_WIN32)
    // Ancien démarrage automatique « VibranceIsland » : remplacé par NookUI.
    {
        HKEY key = nullptr;
        if (RegOpenKeyExW(HKEY_CURRENT_USER, kRunKey, 0, KEY_QUERY_VALUE | KEY_SET_VALUE, &key) == ERROR_SUCCESS)
        {
            const bool old = RegQueryValueExW(key, kOldRunValue, nullptr, nullptr, nullptr, nullptr) == ERROR_SUCCESS;
            RegDeleteValueW(key, kOldRunValue);
            RegCloseKey(key);
            if (old && !start_with_windows_registered()) settings_apply_start_with_windows(true);
        }
    }
#endif
    s.startWithWindows = start_with_windows_registered();
    if (s.startWithWindows) settings_apply_start_with_windows(true); // chemin à jour si l'app a bougé
#elif defined(__linux__)
    s.startWithWindows = desktop_autostart_enabled();
    if (s.startWithWindows) desktop_autostart_set(true); // chemin à jour si l'app a bougé
#endif
}

void settings_save()
{
    std::error_code error;
    std::filesystem::create_directories(settings_path().parent_path(), error);
    std::ofstream file(settings_path(), std::ios::trunc);
    for (const Field& field : fields(app.settings))
    {
        file << field.key << "=";
        if (field.kind == Field::eBool) file << (*static_cast<const bool*>(field.value) ? 1 : 0);
        else if (field.kind == Field::eInt) file << *static_cast<const int*>(field.value);
        else file << *static_cast<const float*>(field.value);
        file << "\n";
    }
}

bool settings_apply_start_with_windows(bool enabled)
{
#if defined(_WIN32)
    HKEY key = nullptr;
    if (RegCreateKeyExW(HKEY_CURRENT_USER, kRunKey, 0, nullptr, 0, KEY_SET_VALUE, nullptr, &key, nullptr) != ERROR_SUCCESS)
    {
        return false;
    }
    bool ok = false;
    if (enabled)
    {
        const std::wstring command = L"\"" + current_executable_path().wstring() + L"\"";
        ok = RegSetValueExW(key, kRunValue, 0, REG_SZ, reinterpret_cast<const BYTE*>(command.c_str()),
            static_cast<DWORD>((command.size() + 1) * sizeof(wchar_t))) == ERROR_SUCCESS;
    }
    else
    {
        const LONG result = RegDeleteValueW(key, kRunValue);
        ok = result == ERROR_SUCCESS || result == ERROR_FILE_NOT_FOUND;
    }
    RegCloseKey(key);
    return ok;
#elif defined(__linux__)
    return desktop_autostart_set(enabled);
#else
    (void)enabled;
    return false;
#endif
}

// ----------------------------------------------------------------- sons ---
namespace
{
struct TimerSound
{
    const char* name;
    const wchar_t* file;  // fichier de C:\Windows\Media (si présent)
    const wchar_t* alias; // son système de secours
};

constexpr TimerSound kSounds[] = {
    { "Aucun", nullptr, nullptr },
    { "Carillon", L"chimes.wav", L"SystemAsterisk" },
    { "Notification", L"Windows Notify System Generic.wav", L"SystemNotification" },
    { "Alarme", L"Alarm01.wav", L"SystemExclamation" },
    { "Sonnerie", L"Ring01.wav", L"SystemExclamation" },
    { "Cloche", L"Alarm05.wav", L"SystemAsterisk" },
};
} // namespace

int timer_sound_count()
{
    return static_cast<int>(sizeof(kSounds) / sizeof(kSounds[0]));
}

const char* timer_sound_name(int index)
{
    return tr(kSounds[std::clamp(index, 0, timer_sound_count() - 1)].name);
}

void timer_sound_play(int index)
{
#if defined(_WIN32)
    const TimerSound& sound = kSounds[std::clamp(index, 0, timer_sound_count() - 1)];
    if (!sound.file) return;
    wchar_t windows[MAX_PATH] {};
    GetWindowsDirectoryW(windows, MAX_PATH);
    const std::filesystem::path file = std::filesystem::path(windows) / L"Media" / sound.file;
    std::error_code error;
    if (std::filesystem::exists(file, error))
    {
        PlaySoundW(file.c_str(), nullptr, SND_FILENAME | SND_ASYNC | SND_NODEFAULT);
    }
    else
    {
        PlaySoundW(sound.alias, nullptr, SND_ALIAS | SND_ASYNC);
    }
#else
    (void)index;
#endif
}

// ------------------------------------------------- raccourci du bureau ---
#if defined(_WIN32)
#include <shlobj.h>
#include <shobjidl.h>
#include <objbase.h>
#endif

namespace
{
std::filesystem::path shortcut_path()
{
#if defined(_WIN32)
    PWSTR desktop = nullptr;
    std::filesystem::path path;
    if (SUCCEEDED(SHGetKnownFolderPath(FOLDERID_Desktop, 0, nullptr, &desktop)) && desktop)
    {
        path = std::filesystem::path(desktop) / L"NookUI.lnk";
        std::error_code ec; // ancien nom : retiré
        std::filesystem::remove(std::filesystem::path(desktop) / L"Vibrance Island.lnk", ec);
    }
    if (desktop) CoTaskMemFree(desktop);
    return path;
#else
    return {};
#endif
}
} // namespace

bool desktop_shortcut_exists()
{
    std::error_code error;
    const std::filesystem::path path = shortcut_path();
    return !path.empty() && std::filesystem::exists(path, error);
}

bool create_desktop_shortcut()
{
#if defined(_WIN32)
    const std::filesystem::path path = shortcut_path();
    if (path.empty()) return false;
    const HRESULT init = CoInitializeEx(nullptr, COINIT_APARTMENTTHREADED);
    bool ok = false;
    IShellLinkW* link = nullptr;
    if (SUCCEEDED(CoCreateInstance(CLSID_ShellLink, nullptr, CLSCTX_INPROC_SERVER, IID_IShellLinkW,
            reinterpret_cast<void**>(&link))) && link)
    {
        const std::filesystem::path exe = current_executable_path();
        link->SetPath(exe.c_str());
        link->SetWorkingDirectory(exe.parent_path().c_str());
        link->SetIconLocation(exe.c_str(), 0);
        link->SetDescription(L"Vibrance Island \u2014 ton \u00eele dynamique pour Windows");
        IPersistFile* file = nullptr;
        if (SUCCEEDED(link->QueryInterface(IID_IPersistFile, reinterpret_cast<void**>(&file))) && file)
        {
            ok = SUCCEEDED(file->Save(path.c_str(), TRUE));
            file->Release();
        }
        link->Release();
    }
    if (SUCCEEDED(init)) CoUninitialize();
    if (ok)
    {
        app.settings.shortcutOffered = true;
        settings_save();
        // Rafraîchit les icônes du bureau.
        SHChangeNotify(SHCNE_ASSOCCHANGED, SHCNF_IDLIST, nullptr, nullptr);
    }
    return ok;
#else
    return false;
#endif
}
