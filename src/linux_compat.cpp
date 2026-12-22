#if !defined(_WIN32) && !defined(__APPLE__)
#include "linux_compat.h"
#include "linux_desktop.h"

#include <GLFW/glfw3.h>
#include <X11/Xlib.h>
#include <X11/Xutil.h>

#include <algorithm>
#include <cctype>
#include <cstdio>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <string>

namespace
{
GLFWwindow* appWindow = nullptr;
Display* display = nullptr;
bool triedDisplay = false;

Display* x11()
{
    if (!triedDisplay)
    {
        triedDisplay = true;
        display = XOpenDisplay(nullptr);
    }
    return display;
}

bool query_pointer(int& x, int& y, unsigned& mask)
{
    Display* d = x11();
    if (!d) return false;
    Window root = 0, child = 0;
    int wx = 0, wy = 0;
    return XQueryPointer(d, DefaultRootWindow(d), &root, &child, &x, &y, &wx, &wy, &mask) != 0;
}
} // namespace

void linux_compat_set_window(GLFWwindow* window)
{
    appWindow = window;
    desktop_attach(window);
}

bool GetCursorPos(POINT* point)
{
    int x = 0, y = 0;
    unsigned mask = 0;
    if (glfwGetPlatform() == GLFW_PLATFORM_X11 && query_pointer(x, y, mask))
    {
        if (!desktop_pointer_known())
        {
            point->x = point->y = -100000; // Wayland : la souris est ailleurs
            return true;
        }
        point->x = x;
        point->y = y;
        return true;
    }
    // Wayland : position relative à la fenêtre de l'îlot.
    if (!appWindow) return false;
    double cx = 0.0, cy = 0.0;
    int wx = 0, wy = 0;
    glfwGetCursorPos(appWindow, &cx, &cy);
    glfwGetWindowPos(appWindow, &wx, &wy);
    point->x = wx + static_cast<long>(cx);
    point->y = wy + static_cast<long>(cy);
    return true;
}

short GetAsyncKeyState(int)
{
    int x = 0, y = 0;
    unsigned mask = 0;
    if (glfwGetPlatform() == GLFW_PLATFORM_X11 && query_pointer(x, y, mask)) return (mask & Button1Mask) ? static_cast<short>(0x8000) : 0;
    if (appWindow && glfwGetMouseButton(appWindow, GLFW_MOUSE_BUTTON_LEFT) == GLFW_PRESS) return static_cast<short>(0x8000);
    return 0;
}

bool GetWindowRect(HWND, RECT* rect)
{
    if (!appWindow) return false;
    int x = 0, y = 0, w = 0, h = 0;
    glfwGetWindowPos(appWindow, &x, &y);
    glfwGetWindowSize(appWindow, &w, &h);
    // Taille de la fenêtre en pixels (comme sous Windows).
    int fw = w, fh = h;
    glfwGetFramebufferSize(appWindow, &fw, &fh);
    rect->left = x;
    rect->top = y;
    rect->right = x + std::max(fw, w);
    rect->bottom = y + std::max(fh, h);
    return true;
}

float platform_volume() { return desktop_volume(); }

bool platform_volume_cheap() { return true; }

bool platform_power(int& percent, bool& ac)
{
    namespace fs = std::filesystem;
    std::error_code ec;
    bool found = false;
    ac = false;
    for (const fs::directory_entry& entry : fs::directory_iterator("/sys/class/power_supply", ec))
    {
        const auto read = [&](const char* name) {
            std::ifstream in(entry.path() / name);
            std::string value;
            std::getline(in, value);
            return value;
        };
        const std::string type = read("type");
        if (type == "Battery" && !found)
        {
            const std::string capacity = read("capacity");
            if (!capacity.empty()) { percent = std::atoi(capacity.c_str()); found = true; }
        }
        else if (type == "Mains" && read("online") == "1") ac = true;
    }
    return found;
}

double platform_idle_seconds() { return desktop_idle_seconds(); }

int linux_monitor_count()
{
    int count = 0;
    glfwGetMonitors(&count);
    return std::max(count, 1);
}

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
    float sx = 1.0f, sy = 1.0f;
    glfwGetMonitorContentScale(monitor, &sx, &sy);
    result.scale = std::max(sx, 1.0f);
    return result;
}
#endif
