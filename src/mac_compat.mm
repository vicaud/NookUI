// Équivalents macOS des fonctions Windows utilisées par l'îlot (voir linux_compat.h).
#if defined(__APPLE__)
#include "linux_compat.h"

#import <AppKit/AppKit.h>
#include <CoreAudio/CoreAudio.h>
#include <AudioToolbox/AudioServices.h>
#include <IOKit/ps/IOPowerSources.h>
#include <IOKit/ps/IOPSKeys.h>
#include <GLFW/glfw3.h>

#include <algorithm>

namespace
{
GLFWwindow* appWindow = nullptr;

// Hauteur de l'écran principal (les coordonnées AppKit partent du bas).
double main_height()
{
    NSScreen* screen = [NSScreen screens].firstObject;
    return screen ? screen.frame.size.height : 0.0;
}
} // namespace

void linux_compat_set_window(GLFWwindow* window)
{
    appWindow = window;
}

bool GetCursorPos(POINT* point)
{
    const NSPoint p = [NSEvent mouseLocation];
    point->x = static_cast<long>(p.x);
    point->y = static_cast<long>(main_height() - p.y);
    return true;
}

short GetAsyncKeyState(int)
{
    return ([NSEvent pressedMouseButtons] & 1) ? static_cast<short>(0x8000) : 0;
}

bool GetWindowRect(HWND, RECT* rect)
{
    if (!appWindow) return false;
    int x = 0, y = 0, w = 0, h = 0;
    glfwGetWindowPos(appWindow, &x, &y);
    glfwGetWindowSize(appWindow, &w, &h);
    rect->left = x;
    rect->top = y;
    rect->right = x + w;
    rect->bottom = y + h;
    return true;
}

bool linux_capture_screen(int, int, int, int, int, int, std::vector<std::uint32_t>&)
{
    return false; // macOS : flou natif du système
}

float platform_volume()
{
    AudioObjectPropertyAddress address { kAudioHardwarePropertyDefaultOutputDevice,
        kAudioObjectPropertyScopeGlobal, kAudioObjectPropertyElementMain };
    AudioDeviceID device = 0;
    UInt32 size = sizeof(device);
    if (AudioObjectGetPropertyData(kAudioObjectSystemObject, &address, 0, nullptr, &size, &device) != noErr) return -1.0f;
    address = { kAudioHardwareServiceDeviceProperty_VirtualMainVolume, kAudioDevicePropertyScopeOutput, kAudioObjectPropertyElementMain };
    Float32 volume = 0.0f;
    size = sizeof(volume);
    if (!AudioObjectHasProperty(device, &address) ||
        AudioObjectGetPropertyData(device, &address, 0, nullptr, &size, &volume) != noErr)
    {
        address.mSelector = kAudioDevicePropertyVolumeScalar;
        address.mElement = 1; // canal gauche
        size = sizeof(volume);
        if (AudioObjectGetPropertyData(device, &address, 0, nullptr, &size, &volume) != noErr) return -1.0f;
    }
    UInt32 muted = 0;
    address = { kAudioDevicePropertyMute, kAudioDevicePropertyScopeOutput, kAudioObjectPropertyElementMain };
    size = sizeof(muted);
    if (AudioObjectGetPropertyData(device, &address, 0, nullptr, &size, &muted) == noErr && muted) return 0.0f;
    return std::clamp(static_cast<float>(volume), 0.0f, 1.0f);
}

bool platform_volume_cheap() { return true; }

bool platform_power(int& percent, bool& ac)
{
    CFTypeRef info = IOPSCopyPowerSourcesInfo();
    if (!info) return false;
    CFArrayRef list = IOPSCopyPowerSourcesList(info);
    bool found = false;
    if (list)
    {
        for (CFIndex i = 0; i < CFArrayGetCount(list) && !found; ++i)
        {
            CFDictionaryRef source = IOPSGetPowerSourceDescription(info, CFArrayGetValueAtIndex(list, i));
            if (!source) continue;
            CFNumberRef current = static_cast<CFNumberRef>(CFDictionaryGetValue(source, CFSTR(kIOPSCurrentCapacityKey)));
            CFNumberRef maximum = static_cast<CFNumberRef>(CFDictionaryGetValue(source, CFSTR(kIOPSMaxCapacityKey)));
            CFStringRef state = static_cast<CFStringRef>(CFDictionaryGetValue(source, CFSTR(kIOPSPowerSourceStateKey)));
            int cur = 0, max = 100;
            if (current && maximum && CFNumberGetValue(current, kCFNumberIntType, &cur) && CFNumberGetValue(maximum, kCFNumberIntType, &max) && max > 0)
            {
                percent = cur * 100 / max;
                ac = state && CFStringCompare(state, CFSTR(kIOPSACPowerValue), 0) == kCFCompareEqualTo;
                found = true;
            }
        }
        CFRelease(list);
    }
    CFRelease(info);
    return found;
}

double platform_idle_seconds()
{
    return CGEventSourceSecondsSinceLastEventType(kCGEventSourceStateCombinedSessionState, kCGAnyInputEventType);
}

int linux_monitor_count()
{
    int count = 0;
    glfwGetMonitors(&count);
    return std::max(count, 1);
}

// macOS : tout est en points (coordonnées d'écran GLFW), échelle 1.
LinuxMonitor linux_monitor(int index)
{
    LinuxMonitor result;
    int count = 0;
    GLFWmonitor** list = glfwGetMonitors(&count);
    GLFWmonitor* monitor = glfwGetPrimaryMonitor();
    if (index >= 1 && index <= count) monitor = list[index - 1];
    if (!monitor) return result;
    int x = 0, y = 0;
    glfwGetMonitorPos(monitor, &x, &y);
    if (const GLFWvidmode* mode = glfwGetVideoMode(monitor)) result.full = { x, y, x + mode->width, y + mode->height };
    int wx = 0, wy = 0, ww = 0, wh = 0;
    glfwGetMonitorWorkarea(monitor, &wx, &wy, &ww, &wh);
    result.work = ww > 0 ? glm::ivec4(wx, wy, wx + ww, wy + wh) : result.full;
    result.scale = 1.0f;
    return result;
}
#endif
