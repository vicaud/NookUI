// Connexion d'un appareil audio (écouteurs Bluetooth, casque...) : la pilule
// s'élargit quelques secondes avec une icône de casque, le nom de l'appareil
// et sa batterie dans un anneau vert (quand Windows la connaît), comme sur
// iPhone avec des AirPods.
//
// Un fil d'arrière-plan relève toutes les 2 s les sorties audio actives ;
// une sortie qui apparaît = un appareil vient de se connecter.
#include "app.h"
#include "widgets.h"

#include <algorithm>
#include <atomic>
#include <cmath>
#include <chrono>
#include <mutex>
#include <set>
#include <string>
#include <thread>

#if defined(__linux__)
#include "linux_desktop.h"
#endif
#if defined(_WIN32)
#include <windows.h>
#include <initguid.h>
#include <devpropdef.h>
#include <setupapi.h>
#include <mmdeviceapi.h>
#include <functiondiscoverykeys_devpkey.h>
#endif

namespace
{
std::mutex mutex;
std::string pendingName;
int pendingBattery = -1;
bool pending = false;
std::thread worker;
std::atomic<bool> stopping { false };
bool started = false;

#if defined(_WIN32)
std::string narrow(const wchar_t* text)
{
    if (!text) return {};
    const int n = WideCharToMultiByte(CP_UTF8, 0, text, -1, nullptr, 0, nullptr, nullptr);
    if (n <= 1) return {};
    std::string out(static_cast<std::size_t>(n - 1), '\0');
    WideCharToMultiByte(CP_UTF8, 0, text, -1, out.data(), n, nullptr, nullptr);
    return out;
}

// Nom de l'appareil sans le type de sortie : « Casque (AirPods Pro) » -> « AirPods Pro ».
std::string core_name(const std::string& endpoint)
{
    const std::size_t open = endpoint.find('(');
    const std::size_t close = endpoint.rfind(')');
    if (open != std::string::npos && close != std::string::npos && close > open + 1)
        return endpoint.substr(open + 1, close - open - 1);
    return endpoint;
}

// Batterie Bluetooth (propriété exposée par Windows 10/11 pour la plupart des
// écouteurs), cherchée parmi les périphériques dont le nom correspond.
DEFINE_DEVPROPKEY(kBatteryKey, 0x104EA319, 0x6EE2, 0x4701, 0xBD, 0x47, 0x8D, 0xDB, 0xF4, 0x25, 0xBB, 0xE5, 2);

int battery_for(const std::string& name)
{
    if (name.empty()) return -1;
    HDEVINFO set = SetupDiGetClassDevsW(nullptr, nullptr, nullptr, DIGCF_ALLCLASSES | DIGCF_PRESENT);
    if (set == INVALID_HANDLE_VALUE) return -1;
    int result = -1;
    SP_DEVINFO_DATA data {};
    data.cbSize = sizeof(data);
    for (DWORD i = 0; SetupDiEnumDeviceInfo(set, i, &data); ++i)
    {
        DEVPROPTYPE type = 0;
        BYTE battery = 0;
        if (!SetupDiGetDevicePropertyW(set, &data, &kBatteryKey, &type, &battery, sizeof(battery), nullptr, 0)) continue;
        wchar_t friendly[256] {};
        if (!SetupDiGetDeviceRegistryPropertyW(set, &data, SPDRP_FRIENDLYNAME, nullptr,
                reinterpret_cast<BYTE*>(friendly), sizeof(friendly), nullptr))
        {
            SetupDiGetDeviceRegistryPropertyW(set, &data, SPDRP_DEVICEDESC, nullptr,
                reinterpret_cast<BYTE*>(friendly), sizeof(friendly), nullptr);
        }
        const std::string device = narrow(friendly);
        if (!device.empty() && (device.rfind(name, 0) == 0 || name.rfind(device, 0) == 0))
        {
            result = std::min<int>(battery, 100);
            break;
        }
    }
    SetupDiDestroyDeviceInfoList(set);
    return result;
}

void run()
{
    CoInitializeEx(nullptr, COINIT_MULTITHREADED);
    IMMDeviceEnumerator* enumerator = nullptr;
    if (FAILED(CoCreateInstance(__uuidof(MMDeviceEnumerator), nullptr, CLSCTX_ALL, __uuidof(IMMDeviceEnumerator),
            reinterpret_cast<void**>(&enumerator))) || !enumerator)
    {
        CoUninitialize();
        return;
    }
    std::set<std::wstring> known;
    bool first = true;
    while (!stopping)
    {
        std::set<std::wstring> now;
        IMMDeviceCollection* devices = nullptr;
        if (SUCCEEDED(enumerator->EnumAudioEndpoints(eRender, DEVICE_STATE_ACTIVE, &devices)) && devices)
        {
            UINT count = 0;
            devices->GetCount(&count);
            for (UINT i = 0; i < count; ++i)
            {
                IMMDevice* device = nullptr;
                if (FAILED(devices->Item(i, &device)) || !device) continue;
                LPWSTR id = nullptr;
                if (SUCCEEDED(device->GetId(&id)) && id)
                {
                    now.insert(id);
                    if (!first && known.find(id) == known.end())
                    {
                        // Nouvelle sortie : son nom, puis sa batterie si possible.
                        std::string name;
                        IPropertyStore* store = nullptr;
                        if (SUCCEEDED(device->OpenPropertyStore(STGM_READ, &store)) && store)
                        {
                            PROPVARIANT value;
                            PropVariantInit(&value);
                            if (SUCCEEDED(store->GetValue(PKEY_Device_FriendlyName, &value)) && value.vt == VT_LPWSTR)
                                name = narrow(value.pwszVal);
                            PropVariantClear(&value);
                            store->Release();
                        }
                        const std::string core = core_name(name);
                        // La batterie arrive parfois une seconde après la connexion.
                        int battery = battery_for(core);
                        if (battery < 0) { Sleep(1200); battery = battery_for(core); }
                        std::lock_guard<std::mutex> lock(mutex);
                        pendingName = core;
                        pendingBattery = battery;
                        pending = true;
                    }
                    CoTaskMemFree(id);
                }
                device->Release();
            }
            devices->Release();
        }
        known = std::move(now);
        first = false;
        for (int i = 0; i < 20 && !stopping; ++i) Sleep(100);
    }
    enumerator->Release();
    CoUninitialize();
}
#endif
} // namespace

void device_spin_update();
namespace { extern double spinStart; }

// Appelé à chaque image : démarre la surveillance, et affiche l'annonce.
void devices_update()
{
#if defined(_WIN32)
    if (!started)
    {
        started = true;
        worker = std::thread(run);
    }
#endif
#if defined(__linux__)
    {
        std::string name;
        int battery = -1;
        if (desktop_take_device(name, battery))
        {
            std::lock_guard<std::mutex> lock(mutex);
            pending = true;
            pendingName = name;
            pendingBattery = battery;
        }
    }
#endif
    bool show = false;
    {
        std::lock_guard<std::mutex> lock(mutex);
        if (pending)
        {
            pending = false;
            show = true;
            app.deviceName = pendingName;
            app.deviceBattery = pendingBattery;
        }
    }
    if (show)
    {
        App::Banner b;
        b.kind = App::Banner::eDevice;
        b.title = app.deviceName;
        b.value = app.deviceBattery;
        banner_show(b);
        spinStart = now_seconds() + 0.25; // après l'ouverture de la pilule
    }
    device_spin_update();
}

void devices_shutdown()
{
    stopping = true;
    if (worker.joinable()) worker.join();
}

// Contenu de la pilule pendant l'annonce (comme les AirPods sur iPhone) :
// l'appareil à gauche, qui fait un tour sur lui-même, et l'anneau vert de
// la batterie à droite.
namespace
{
entt::entity spinIcon = entt::null;
LayoutScale spinScale {};
double spinStart = 0.0;
constexpr float kIconSize = 30.0f;
constexpr float kIconCentreX = 30.0f;
constexpr int kSpinFrames = 24;
Media2DHandle deviceImages[3][kSpinFrames];
bool deviceImagesLoaded = false;

int device_kind(const std::string& name)
{
    std::string n = name;
    for (char& c : n) c = static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
    for (const char* k : { "speaker", "enceinte", "jbl", "boom", "soundlink", "flip", "charge ", "sonos", "marshall", "soundcore motion",
        "willen", "emberton", "stanmore", "acton", "woburn", "middleton", "tufton", "kilburn", "stockwell", "uxbridge", "smsl" })
        if (n.find(k) != std::string::npos) return 2;
    for (const char* k : { "pods", "bud", "ecouteur", "\xC3\xA9" "couteur", "earbud", "free", "tws", "wf-", "beats" })
        if (n.find(k) != std::string::npos) return 0;
    return 1; // casque
}
} // namespace

void build_device_banner(UiWindowContext& view)
{
    const float h = static_cast<float>(sizes::kCompactHeight);
    if (!deviceImagesLoaded)
    {
        deviceImagesLoaded = true;
        // Rendus 3D : 24 vues tout autour de chaque appareil.
        const auto folder = current_executable_path().parent_path() / "assets" / "devices";
        Media2DLoadOptions options {};
        const char* names[3] = { "earbuds", "headphones", "speaker" };
        for (int k = 0; k < 3; ++k)
            for (int f = 0; f < kSpinFrames; ++f)
            {
                char file[64];
                std::snprintf(file, sizeof(file), "%s_%02d.png", names[k], f);
                deviceImages[k][f] = view.engine.load_media_2d(folder / file, options);
            }
    }
    // Vue du moment : un tour complet (accélère puis ralentit) en 1,3 s.
    const double t = std::clamp((now_seconds() - spinStart) / 1.3, 0.0, 1.0);
    const float k = static_cast<float>(t);
    const float eased = k < 0.5f ? 4.0f * k * k * k : 1.0f - std::pow(-2.0f * k + 2.0f, 3.0f) * 0.5f;
    const int frame = static_cast<int>(std::lround(eased * kSpinFrames)) % kSpinFrames;
    const Media2DHandle image = deviceImages[device_kind(app.deviceName)][frame];
    spinIcon = entt::null;
    if (image.valid())
    {
        spinIcon = view.ui.media(image, { kIconSize, kIconSize }, Media2DFit::eContain);
        view.ui.place(spinIcon).inside(app.island).at(UiAlignment::eTopLeft)
            .offset(kIconCentreX - kIconSize * 0.5f, h * 0.5f - kIconSize * 0.5f).size(kIconSize, kIconSize).layer(2);
        spinScale = view.ui.scale();
    }
    // Anneau de batterie (plein si inconnue), vert ; rouge sous 20 %.
    const float d = 22.0f;
    const std::string colour = app.deviceBattery >= 0 && app.deviceBattery < 20 ? "#FF453AFF" : "#30D158FF";
    for (int pass = 0; pass < 2; ++pass)
    {
        const entt::entity ring = iblock(view, pass == 0 ? std::string("#30D15833") : colour, 0.0f)
            .at(UiAlignment::eTopRight).offset(-16.0f, h * 0.5f - d * 0.5f).size(d, d).layer(2).entity();
        if (ShapeComponent* shape = view.ui.registry().try_get<ShapeComponent>(ring))
        {
            shape->primitive = Renderer2DPrimitive::eCircularProgress;
            shape->arcProgress = pass == 0 ? 1.0f : (app.deviceBattery >= 0 ? app.deviceBattery / 100.0f : 1.0f);
            shape->arcThickness = scaled_scalar(2.8f, view.ui.scale());
            shape->arcStartAngleRadians = -1.57079632679f;
            shape->arcClockwise = true;
        }
    }
}

// Pendant le tour, la pilule est redessinée à chaque image (vue suivante).
void device_spin_update()
{
    if (spinIcon == entt::null || app.banner.kind != App::Banner::eDevice) return;
    const double t = now_seconds() - spinStart;
    if (t > -0.3 && t < 1.35) app.rebuildRequested = true;
}
