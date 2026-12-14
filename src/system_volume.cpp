// Volume général de Windows (le même que celui de la barre des tâches).
#include "app.h"

#include <algorithm>

#if defined(_WIN32)
#include <windows.h>
#include <mmdeviceapi.h>
#include <endpointvolume.h>
#endif

namespace
{
#if defined(_WIN32)
IAudioEndpointVolume* endpoint = nullptr;
double lastAttempt = -10.0;

IAudioEndpointVolume* volume_control()
{
    if (endpoint) return endpoint;
    const double now = now_seconds();
    if (now - lastAttempt < 2.0) return nullptr; // pas de sortie audio : on réessaie plus tard
    lastAttempt = now;
    CoInitializeEx(nullptr, COINIT_MULTITHREADED); // déjà fait ailleurs : sans effet
    IMMDeviceEnumerator* enumerator = nullptr;
    if (FAILED(CoCreateInstance(__uuidof(MMDeviceEnumerator), nullptr, CLSCTX_ALL,
            __uuidof(IMMDeviceEnumerator), reinterpret_cast<void**>(&enumerator))) || !enumerator)
    {
        return nullptr;
    }
    IMMDevice* device = nullptr;
    if (SUCCEEDED(enumerator->GetDefaultAudioEndpoint(eRender, eConsole, &device)) && device)
    {
        device->Activate(__uuidof(IAudioEndpointVolume), CLSCTX_ALL, nullptr, reinterpret_cast<void**>(&endpoint));
        device->Release();
    }
    enumerator->Release();
    return endpoint;
}

void forget_control()
{
    if (endpoint) endpoint->Release();
    endpoint = nullptr;
}
#endif
} // namespace

float system_volume()
{
#if defined(_WIN32)
    if (IAudioEndpointVolume* control = volume_control())
    {
        float level = 0.0f;
        if (SUCCEEDED(control->GetMasterVolumeLevelScalar(&level))) return level;
        forget_control(); // sortie audio changée (casque débranché...)
    }
#endif
    return -1.0f;
}

void set_system_volume(float level)
{
#if defined(_WIN32)
    if (IAudioEndpointVolume* control = volume_control())
    {
        if (level > 0.0f) control->SetMute(FALSE, nullptr);
        if (FAILED(control->SetMasterVolumeLevelScalar(std::clamp(level, 0.0f, 1.0f), nullptr))) forget_control();
    }
#else
    (void)level;
#endif
}
