// Annonces temporaires dans la pilule, comme la Dynamic Island :
//  - notifications Windows (icône de l'app, titre, message qui défile) ;
//  - volume et luminosité (barre de niveau) ;
//  - branchement du chargeur et batterie faible ;
//  - aperçu de ce qui vient d'être copié ;
// et, en arrière-plan : « Ne pas déranger » en plein écran et veille
// automatique quand le PC est branché et inactif.
#include "app.h"
#include "widgets.h"

#include <vibranceUI/notifications/provider.h>

#include <algorithm>
#include <atomic>
#include <cmath>
#include <cstdlib>
#include <map>
#include <mutex>
#include <set>
#include <string>
#include <thread>

#if defined(_WIN32)
#include <windows.h>
#include <shellapi.h>
#include <wbemidl.h>
#include <oleauto.h>
#include <mmsystem.h>
#else
#include "linux_compat.h"
#endif
#if defined(__linux__)
#include "linux_desktop.h"
#endif

namespace
{
int priority(App::Banner::Kind kind)
{
    switch (kind)
    {
    case App::Banner::eNotification: return 5;
    case App::Banner::eFocus: return 6;
    case App::Banner::eDevice: return 4;
    case App::Banner::eCharging: case App::Banner::eBattery: return 3;
    case App::Banner::eClipboard: return 2;
    case App::Banner::eVolume: case App::Banner::eBrightness: return 1;
    default: return 0;
    }
}

// Effets sonores : fichiers WAV de assets/sounds (remplaçables par les siens).
void sfx_play(const char* name)
{
#if defined(_WIN32)
    if (!app.settings.soundEffects) return;
    const auto file = current_executable_path().parent_path() / "assets" / "sounds" / (std::string(name) + ".wav");
    static bool volumeSet = false;
    if (!volumeSet) { volumeSet = true; waveOutSetVolume(nullptr, 0xA600A600); }
    PlaySoundW(file.wstring().c_str(), nullptr, SND_FILENAME | SND_ASYNC | SND_NODEFAULT);
#else
    // Mêmes sons, à 65 % du volume.
    if (!app.settings.soundEffects) return;
    const auto file = current_executable_path().parent_path() / "assets" / "sounds" / (std::string(name) + ".wav");
#if defined(__APPLE__)
    const std::string command = "afplay -v 0.65 '" + file.string() + "' >/dev/null 2>&1 &";
    if (std::system(command.c_str()) != 0) {}
#else
    desktop_play_sound(file);
#endif
#endif
}

double duration(App::Banner::Kind kind)
{
    switch (kind)
    {
    case App::Banner::eNotification: return 6.0;
    case App::Banner::eVolume: case App::Banner::eBrightness: return 1.6;
    case App::Banner::eClipboard: return 2.6;
    default: return 3.5;
    }
}

// ------------------------------------------------- sources Windows ---
std::unique_ptr<SystemNotificationProvider> notifier;
std::set<std::uint32_t> seenNotifications;
bool notifierPrimed = false;
double lastNotifierPoll = 0.0;
std::map<std::string, Media2DHandle> iconCache;

float lastVolume = -2.0f;
double lastVolumePoll = 0.0;
int lastBrightness = -2;
std::atomic<int> brightness { -1 };
std::atomic<bool> brightnessStop { false };
std::thread brightnessThread;

int lastAc = -1;
int lastLowWarned = 101;
double lastPowerPoll = 0.0;
unsigned long lastClipboard = 0;
double lastClipboardPoll = 0.0;

#if defined(_WIN32)
std::string narrow(const wchar_t* text, int length = -1)
{
    if (!text) return {};
    const int n = WideCharToMultiByte(CP_UTF8, 0, text, length, nullptr, 0, nullptr, nullptr);
    if (n <= 0) return {};
    std::string out(static_cast<std::size_t>(n), '\0');
    WideCharToMultiByte(CP_UTF8, 0, text, length, out.data(), n, nullptr, nullptr);
    while (!out.empty() && out.back() == '\0') out.pop_back();
    return out;
}

// Luminosité de l'écran intégré (WMI), lue dans un fil à part.
void brightness_loop()
{
    CoInitializeEx(nullptr, COINIT_MULTITHREADED);
    IWbemLocator* locator = nullptr;
    IWbemServices* services = nullptr;
    if (SUCCEEDED(CoCreateInstance(CLSID_WbemLocator, nullptr, CLSCTX_INPROC_SERVER, IID_IWbemLocator,
            reinterpret_cast<void**>(&locator))) && locator)
    {
        BSTR ns = SysAllocString(L"ROOT\\WMI");
        if (FAILED(locator->ConnectServer(ns, nullptr, nullptr, nullptr, 0, nullptr, nullptr, &services))) services = nullptr;
        SysFreeString(ns);
        if (services)
        {
            CoSetProxyBlanket(services, RPC_C_AUTHN_WINNT, RPC_C_AUTHZ_NONE, nullptr, RPC_C_AUTHN_LEVEL_CALL,
                RPC_C_IMP_LEVEL_IMPERSONATE, nullptr, EOAC_NONE);
        }
    }
    BSTR language = SysAllocString(L"WQL");
    BSTR query = SysAllocString(L"SELECT CurrentBrightness FROM WmiMonitorBrightness");
    while (!brightnessStop && services)
    {
        IEnumWbemClassObject* results = nullptr;
        int value = -1;
        if (SUCCEEDED(services->ExecQuery(language, query, WBEM_FLAG_FORWARD_ONLY | WBEM_FLAG_RETURN_IMMEDIATELY, nullptr, &results)) && results)
        {
            IWbemClassObject* object = nullptr;
            ULONG count = 0;
            if (results->Next(2000, 1, &object, &count) == S_OK && object)
            {
                VARIANT v;
                VariantInit(&v);
                if (SUCCEEDED(object->Get(L"CurrentBrightness", 0, &v, nullptr, nullptr)))
                {
                    if (v.vt == VT_UI1) value = v.bVal;
                    else if (v.vt == VT_I4) value = v.lVal;
                }
                VariantClear(&v);
                object->Release();
            }
            results->Release();
        }
        if (value < 0) break; // pas d'écran intégré : inutile d'insister
        brightness = value;
        for (int i = 0; i < 4 && !brightnessStop; ++i) Sleep(100);
    }
    SysFreeString(language);
    SysFreeString(query);
    if (services) services->Release();
    if (locator) locator->Release();
    CoUninitialize();
}

std::string clipboard_preview()
{
    if (!OpenClipboard(nullptr)) return {};
    std::string result;
    if (HANDLE text = GetClipboardData(CF_UNICODETEXT))
    {
        if (const wchar_t* data = static_cast<const wchar_t*>(GlobalLock(text)))
        {
            std::wstring w(data);
            GlobalUnlock(text);
            for (wchar_t& c : w) if (c == L'\r' || c == L'\n' || c == L'\t') c = L' ';
            if (w.size() > 160) w.resize(160);
            result = narrow(w.c_str());
        }
    }
    else if (HANDLE drop = GetClipboardData(CF_HDROP))
    {
        HDROP files = static_cast<HDROP>(drop);
        const UINT count = DragQueryFileW(files, 0xFFFFFFFF, nullptr, 0);
        wchar_t path[MAX_PATH] {};
        if (count > 0 && DragQueryFileW(files, 0, path, MAX_PATH))
        {
            std::wstring name = path;
            const std::size_t slash = name.find_last_of(L"\\/");
            if (slash != std::wstring::npos) name = name.substr(slash + 1);
            result = narrow(name.c_str());
            if (count > 1) result += " +" + std::to_string(count - 1);
        }
    }
    else if (IsClipboardFormatAvailable(CF_DIB) || IsClipboardFormatAvailable(CF_BITMAP))
    {
        result = "\x01image";
    }
    CloseClipboard();
    return result;
}
#endif

// ------------------------------------------------------------ dessin ---
void level_bar(UiWindowContext& view, float left, float right, float centreY, float value)
{
    const float h = 6.0f;
    iblock(view, colours::fg(0x33), h * 0.5f).at(UiAlignment::eTopLeft).offset(left, centreY - h * 0.5f).size(right - left, h).layer(2);
    iblock(view, "#FFFFFFFF", h * 0.5f).at(UiAlignment::eTopLeft).offset(left, centreY - h * 0.5f)
        .size(std::max((right - left) * std::clamp(value, 0.0f, 1.0f), h), h).layer(3);
}

void sun_icon(UiWindowContext& view, glm::vec2 c)
{
    iblock(view, "#FFFFFFFF", 4.5f).at(UiAlignment::eTopLeft).offset(c.x - 4.5f, c.y - 4.5f).size(9.0f, 9.0f).layer(2);
    for (int i = 0; i < 8; ++i)
    {
        const float a = static_cast<float>(i) * 0.785398f;
        const glm::vec2 p = c + glm::vec2(std::cos(a), std::sin(a)) * 8.0f;
        iblock(view, "#FFFFFFFF", 1.2f).at(UiAlignment::eTopLeft).offset(p.x - 1.2f, p.y - 1.2f).size(2.4f, 2.4f).layer(2);
    }
}

// Pile : contour, remplissage selon la charge, borne.
void battery_icon(UiWindowContext& view, glm::vec2 at, float level, const std::string& colour)
{
    const entt::entity body = iblock(view, "#00000000", 3.5f).at(UiAlignment::eTopLeft).offset(at.x, at.y).size(25.0f, 12.0f).layer(2).entity();
    if (ShapeStyleComponent* style = view.ui.registry().try_get<ShapeStyleComponent>(body))
    {
        style->outlineColor = { 1.0f, 1.0f, 1.0f, 0.45f };
        style->outlineWidth = scaled_scalar(1.2f, view.ui.scale());
    }
    iblock(view, colour, 2.0f).at(UiAlignment::eTopLeft).offset(at.x + 2.0f, at.y + 2.0f)
        .size(std::max(21.0f * std::clamp(level, 0.0f, 1.0f), 3.0f), 8.0f).layer(3);
    iblock(view, colours::fg(0x73), 1.0f).at(UiAlignment::eTopLeft).offset(at.x + 26.0f, at.y + 3.5f).size(2.0f, 5.0f).layer(2);
}

Media2DHandle notification_icon(UiWindowContext& view, const std::string& path)
{
    if (path.empty()) return {};
    auto found = iconCache.find(path);
    if (found != iconCache.end()) return found->second;
    Media2DLoadOptions options {};
    options.rasterWidth = 96;
    options.rasterHeight = 96;
    const Media2DHandle handle = view.engine.load_media_2d(path, options);
    iconCache[path] = handle;
    return handle;
}
} // namespace

void banner_show(const App::Banner& banner)
{
    const double now = now_seconds();
    App::Banner& current = app.banner;
    const bool busy = current.kind != App::Banner::eNone && now < current.until;
    if (busy && current.kind != banner.kind && priority(banner.kind) < priority(current.kind)) return;
    if (app.doNotDisturb && banner.kind != App::Banner::eVolume && banner.kind != App::Banner::eBrightness &&
        banner.kind != App::Banner::eFocus) return;
    const bool fresh = !busy || current.kind != banner.kind;
    current = banner;
    current.until = now + duration(banner.kind);
    if (fresh)
    {
        switch (banner.kind)
        {
        case App::Banner::eDevice: sfx_play("connexion"); break;
        case App::Banner::eFocus: sfx_play("ne_pas_deranger"); break;
        case App::Banner::eNotification: sfx_play("notification"); break;
        case App::Banner::eCharging: sfx_play("charge"); break;
        default: break;
        }
    }
    app.rebuildRequested = true;
}

bool banner_active()
{
    return app.banner.kind != App::Banner::eNone && now_seconds() < app.banner.until;
}

glm::vec2 banner_size()
{
    switch (app.banner.kind)
    {
    case App::Banner::eNotification: return { 420.0f, 37.0f }; // même hauteur, plus large
    case App::Banner::eDevice: return { 230.0f, 37.0f };
    case App::Banner::eFocus: return { 230.0f, 37.0f };
    case App::Banner::eClipboard: return { 290.0f, 37.0f };
    default: return { 236.0f, 37.0f };
    }
}

void banner_hold()
{
    // Survolée, l'annonce reste affichée.
    app.banner.until = std::max(app.banner.until, now_seconds() + 1.2);
}

void banner_click()
{
    const App::Banner banner = app.banner;
    app.banner.kind = App::Banner::eNone;
    app.rebuildRequested = true;
    if (banner.kind == App::Banner::eNotification && banner.activationKind == kUpdateActivation)
    {
        update_activate();
        return;
    }
    if (banner.kind == App::Banner::eNotification && notifier)
    {
        notifier->activate_notification(banner.activationTarget, banner.activationArguments,
            static_cast<SystemNotificationActivationKind>(banner.activationKind));
        return;
    }
    app.expandRequested = true; // les autres annonces : ouvrir l'île
}

void draw_moon(UiWindowContext& view, float x, float centreY, float d)
{
    iblock(view, "#BF5AF2FF", d * 0.5f).at(UiAlignment::eTopLeft).offset(x, centreY - d * 0.5f).size(d, d).layer(2);
    iblock(view, colours::island(), d * 0.4f).at(UiAlignment::eTopLeft).offset(x + d * 0.38f, centreY - d * 0.5f - d * 0.12f)
        .size(d * 0.8f, d * 0.8f).layer(3);
}

void build_banner(UiWindowContext& view)
{
    const App::Banner& b = app.banner;
    const glm::vec2 size = banner_size();
    const float cy = size.y * 0.5f;
    switch (b.kind)
    {
    case App::Banner::eNotification:
    {
        // Même hauteur que la pilule, élargie : icône de l'app à gauche (toute la
        // hauteur), titre + « maintenant » en haut, message qui défile dessous.
        const float icon = 27.0f;
        const float ix = 12.0f;
        const Media2DHandle handle = notification_icon(view, b.iconPath);
        if (handle.valid())
        {
            const entt::entity image = view.ui.media(handle, { icon, icon }, Media2DFit::eCover);
            view.ui.place(image).inside(app.island).at(UiAlignment::eTopLeft).offset(ix, cy - icon * 0.5f).size(icon, icon).layer(2);
        }
        else
        {
            iblock(view, colours::accent(), 7.0f).at(UiAlignment::eTopLeft).offset(ix, cy - icon * 0.5f).size(icon, icon).layer(2);
            const std::string letter = b.text.empty() ? std::string("?") : b.text.substr(0, 1);
            weight(view, itext(view, letter, 15.0f, "#FFFFFFFF").at(UiAlignment::eTopLeft)
                .offset(ix + icon * 0.5f - 5.0f, cy - 10.0f).layer(3), 700.0f);
        }
        const float left = ix + icon + 10.0f;
        const float width = size.x - left - 16.0f;
        // Titre (le nom de l'app seulement s'il apporte quelque chose).
        std::string title = b.title;
        if (!b.text.empty() && b.title != b.text) title = b.text + " \xC2\xB7 " + b.title;
        const float nowWidth = ui_text_width(view.fontAtlas, tr("maintenant"), 10.5f) + 8.0f;
        weight(view, itext(view, fit_text(view.fontAtlas, title, 12.5f, width - nowWidth), 12.5f, colours::text())
            .at(UiAlignment::eTopLeft).offset(left, 3.5f).layer(2), 600.0f);
        itext(view, tr("maintenant"), 10.5f, colours::secondary()).at(UiAlignment::eTopRight).offset(-16.0f, 5.0f).layer(2);
        if (const std::string key = b.title + "\n" + app.notificationMessage + std::to_string(b.id); key != app.marqueeKey)
        {
            app.marqueeKey = key;
            app.marqueeStart = now_seconds();
        }
        media_marquee(view, app.notificationMessage, 11.5f, colours::secondary(), 400.0f, left, 19.5f, width,
            glm::vec4(colours::island_rgb(), 1.0f));
        break;
    }
    case App::Banner::eVolume:
    {
        const Media2DHandle icon = b.value < 34 ? app.iconVolumeLow : app.iconVolume;
        if (icon.valid())
        {
            const entt::entity image = view.ui.media(icon, { 17.0f, 17.0f });
            view.ui.place(image).inside(app.island).at(UiAlignment::eTopLeft).offset(15.0f, cy - 8.5f).size(17.0f, 17.0f).layer(2);
        }
        level_bar(view, 42.0f, size.x - 54.0f, cy, static_cast<float>(b.value) / 100.0f);
        weight(view, itext(view, std::to_string(b.value), 13.0f, colours::text()).at(UiAlignment::eMiddleRight).offset(-16.0f, 0.0f).layer(2), 600.0f);
        break;
    }
    case App::Banner::eBrightness:
        sun_icon(view, { 24.0f, cy });
        level_bar(view, 42.0f, size.x - 54.0f, cy, static_cast<float>(b.value) / 100.0f);
        weight(view, itext(view, std::to_string(b.value), 13.0f, colours::text()).at(UiAlignment::eMiddleRight).offset(-16.0f, 0.0f).layer(2), 600.0f);
        break;
    case App::Banner::eCharging:
    case App::Banner::eBattery:
    {
        const bool charging = b.kind == App::Banner::eCharging;
        const std::string colour = charging ? "#30D158FF" : "#FF453AFF";
        weight(view, itext(view, tr(charging ? "En charge" : "Batterie faible"), 13.5f, charging ? colours::text() : colour)
            .at(UiAlignment::eMiddleLeft).offset(16.0f, 0.0f).layer(2), 600.0f);
        battery_icon(view, { size.x - 44.0f, cy - 6.0f }, static_cast<float>(b.value) / 100.0f, colour);
        weight(view, itext(view, std::to_string(b.value) + " %", 13.0f, colour).at(UiAlignment::eMiddleRight)
            .offset(-52.0f, 0.0f).layer(2), 600.0f);
        break;
    }
    case App::Banner::eClipboard:
    {
        weight(view, itext(view, tr("Copi\xC3\xA9"), 13.0f, colours::accent()).at(UiAlignment::eMiddleLeft).offset(16.0f, 0.0f).layer(2), 650.0f);
        const float left = 16.0f + ui_text_width(view.fontAtlas, tr("Copi\xC3\xA9"), 13.0f) * 1.06f + 12.0f;
        const std::string text = b.text == "\x01image" ? std::string(tr("Image")) : b.text;
        itext(view, fit_text(view.fontAtlas, text, 13.0f, size.x - left - 16.0f), 13.0f, colours::text())
            .at(UiAlignment::eMiddleLeft).offset(left, 0.0f).layer(2);
        break;
    }
    case App::Banner::eDevice:
        build_device_banner(view);
        break;
    case App::Banner::eFocus:
        // Comme le mode Concentration de l'iPhone : lune + « Ne pas déranger ».
        draw_moon(view, 16.0f, cy, 15.0f);
        weight(view, itext(view, tr("Ne pas d\xC3\xA9ranger"), 13.5f, "#BF5AF2FF").at(UiAlignment::eMiddleLeft)
            .offset(40.0f, 0.0f).layer(2), 600.0f);
        weight(view, itext(view, tr("Activ\xC3\xA9"), 12.5f, colours::secondary()).at(UiAlignment::eMiddleRight)
            .offset(-16.0f, 0.0f).layer(2), 500.0f);
        break;
    default:
        break;
    }
}

// Appelé à chaque image.
#if defined(_WIN32)
float platform_volume() { return system_volume(); }
bool platform_volume_cheap() { return true; }
bool platform_power(int& percent, bool& ac)
{
    SYSTEM_POWER_STATUS power {};
    if (!GetSystemPowerStatus(&power) || power.BatteryFlag == 128 || power.BatteryLifePercent > 100) return false;
    percent = power.BatteryLifePercent;
    ac = power.ACLineStatus == 1;
    return true;
}
double platform_idle_seconds()
{
    LASTINPUTINFO input { sizeof(LASTINPUTINFO), 0 };
    GetLastInputInfo(&input);
    return static_cast<double>(GetTickCount() - input.dwTime) / 1000.0;
}
#endif

void banners_update()
{
    const double now = now_seconds();
    const Settings& s = app.settings;
    if (app.banner.kind != App::Banner::eNone && now >= app.banner.until)
    {
        app.banner.kind = App::Banner::eNone;
        app.rebuildRequested = true;
    }

    // Ne pas déranger : application en plein écran au premier plan.
    // Hystérésis : il faut 3 s de plein écran (ou 3 s sans) pour basculer,
    // et l'annonce ne revient pas plus d'une fois par minute (Alt+Tab).
    static double dndSince = 0.0;
    static bool dndRaw = false;
    static double lastFocusBanner = -1e9;
    const bool raw = false; // mode « Ne pas déranger » retiré
    if (raw != dndRaw) { dndRaw = raw; dndSince = now; }
    const bool dnd = (raw != app.doNotDisturb && now - dndSince >= 3.0) ? raw : app.doNotDisturb;
    if (dnd != app.doNotDisturb)
    {
        app.doNotDisturb = dnd;
        app.rebuildRequested = true;
        if (dnd && now - lastFocusBanner > 60.0)
        {
            lastFocusBanner = now;
            App::Banner b;
            b.kind = App::Banner::eFocus;
            banner_show(b);
        }
    }

    // Volume.
    if (s.levelHud && now - lastVolumePoll > (platform_volume_cheap() ? 0.12 : 0.5))
    {
        lastVolumePoll = now;
        const float volume = platform_volume();
        if (volume >= 0.0f && lastVolume > -1.5f && std::abs(volume - lastVolume) > 0.004f &&
            !(app.mode == IslandMode::eExpanded && app.tab == Tab::eMedia))
        {
            App::Banner b;
            b.kind = App::Banner::eVolume;
            b.value = static_cast<int>(std::lround(volume * 100.0f));
            banner_show(b);
        }
        // Butées : petit son au maximum et au minimum.
        if (volume >= 0.0f && lastVolume > -1.5f)
        {
            if (volume >= 0.995f && lastVolume < 0.995f) sfx_play("volume_max");
            else if (volume <= 0.005f && lastVolume > 0.005f) sfx_play("volume_min");
        }
        if (volume >= 0.0f) lastVolume = volume;
#if defined(_WIN32)
        // Luminosité (fil WMI).
        if (!brightnessThread.joinable()) brightnessThread = std::thread(brightness_loop);
        const int level = brightness.load();
        if (level >= 0 && lastBrightness >= 0 && level != lastBrightness)
        {
            App::Banner b;
            b.kind = App::Banner::eBrightness;
            b.value = level;
            banner_show(b);
        }
        if (level >= 0) lastBrightness = level;
#elif defined(__linux__)
        const int level = desktop_brightness();
        if (level >= 0 && lastBrightness >= 0 && level != lastBrightness)
        {
            App::Banner b;
            b.kind = App::Banner::eBrightness;
            b.value = level;
            banner_show(b);
        }
        if (level >= 0) lastBrightness = level;
#endif
    }

    // Batterie : branchement du chargeur, batterie faible (20 % et 10 %).
    if (s.batteryAlerts && now - lastPowerPoll > 1.0)
    {
        lastPowerPoll = now;
        int percent = 0;
        bool onAc = false;
        if (platform_power(percent, onAc))
        {
            const int ac = onAc ? 1 : 0;
            if (lastAc == 0 && ac == 1)
            {
                App::Banner b;
                b.kind = App::Banner::eCharging;
                b.value = percent;
                banner_show(b);
                lastLowWarned = 101;
            }
            if (ac == 0 && ((percent <= 20 && lastLowWarned > 20) || (percent <= 10 && lastLowWarned > 10)))
            {
                App::Banner b;
                b.kind = App::Banner::eBattery;
                b.value = percent;
                banner_show(b);
                lastLowWarned = percent;
            }
            lastAc = ac;
        }
    }

#if defined(_WIN32)
    // Presse-papiers.
    if (s.clipboardPreview && now - lastClipboardPoll > 0.3)
    {
        lastClipboardPoll = now;
        const unsigned long sequence = GetClipboardSequenceNumber();
        if (lastClipboard != 0 && sequence != lastClipboard)
        {
            const std::string preview = clipboard_preview();
            if (!preview.empty())
            {
                App::Banner b;
                b.kind = App::Banner::eClipboard;
                b.text = preview;
                banner_show(b);
            }
        }
        lastClipboard = sequence;
    }
#endif

#if defined(__linux__)
    {
        std::string preview;
        if (desktop_take_clipboard(preview) && s.clipboardPreview)
        {
            App::Banner b;
            b.kind = App::Banner::eClipboard;
            b.text = preview;
            banner_show(b);
        }
        DesktopNotification n;
        if (desktop_take_notification(n) && s.notifications)
        {
            App::Banner b;
            b.kind = App::Banner::eNotification;
            b.text = n.app;
            b.title = n.title;
            b.iconPath = n.icon;
            app.notificationMessage = n.body;
            banner_show(b);
        }
    }
#endif

    // Veille automatique : branché et inactif depuis le délai choisi.
    {
        int percent = 0;
        bool onAc = false;
        const bool hasBattery = platform_power(percent, onAc);
        const bool plugged = !hasBattery || onAc; // ordinateur fixe : toujours branché
        const double idle = platform_idle_seconds();
        const double delays[] = { 60.0, 300.0, 600.0 };
        const double delay = delays[std::clamp(s.autoStandbyDelay, 0, 2)];
        if (idle < 0.0) {}
        else if (!app.autoStandby && s.autoStandby && plugged && idle >= delay && app.mode == IslandMode::eCompact && !app.doNotDisturb)
        {
            app.autoStandby = true;
            if (app.tab == Tab::eSettings || app.tab == Tab::eShelf) app.tab = Tab::eMedia;
            app.expandRequested = true;
            app.rebuildRequested = true;
        }
        else if (app.autoStandby && (idle < 0.5 || !plugged))
        {
            app.autoStandby = false;
            app.mode = IslandMode::eCompact;
            app.rebuildRequested = true;
        }
    }

    // Notifications Windows (pont Vibrance).
    if (s.notifications && now - lastNotifierPoll > 1.0)
    {
        lastNotifierPoll = now;
        if (!notifier && SystemNotificationProvider::platform_supported())
        {
            notifier = std::make_unique<SystemNotificationProvider>();
            notifier->request_access();
        }
        if (notifier && notifier->refresh())
        {
            const SystemNotificationSnapshot& snap = notifier->snapshot();
            for (const SystemNotificationItem& item : snap.items)
            {
                if (!seenNotifications.insert(item.providerId).second) continue;
                if (!notifierPrimed) continue; // déjà là au démarrage : on ne les rejoue pas
                App::Banner b;
                b.kind = App::Banner::eNotification;
                b.id = item.providerId;
                b.text = item.source;
                b.title = item.title.empty() ? item.source : item.title;
                b.iconPath = item.iconPath;
                if (b.iconPath.empty() && !item.activationTarget.empty())
                    b.iconPath = notifier->resolve_application_icon(item.activationTarget).path;
                b.activationTarget = item.activationTarget;
                b.activationArguments = item.activationArguments;
                b.activationKind = static_cast<int>(item.activationKind);
                app.notificationMessage = item.message;
                banner_show(b);
            }
            notifierPrimed = true;
        }
    }
}

void banners_shutdown()
{
    brightnessStop = true;
    if (brightnessThread.joinable()) brightnessThread.join();
    notifier.reset();
}

// Son de l'animation d'accueil (intro.cpp).
void intro_sound(const char* name)
{
    sfx_play(name);
}
