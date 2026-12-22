#if !defined(_WIN32) && !defined(__APPLE__)
#include "linux_compat.h"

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
}

bool GetCursorPos(POINT* point)
{
    int x = 0, y = 0;
    unsigned mask = 0;
    if (query_pointer(x, y, mask))
    {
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
    if (query_pointer(x, y, mask)) return (mask & Button1Mask) ? static_cast<short>(0x8000) : 0;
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

bool linux_capture_screen(int x, int y, int w, int h, int outW, int outH, std::vector<std::uint32_t>& out)
{
    Display* d = x11();
    if (!d || w <= 0 || h <= 0 || outW <= 0 || outH <= 0) return false;
    // Rogner à l'écran.
    const int sw = DisplayWidth(d, DefaultScreen(d));
    const int sh = DisplayHeight(d, DefaultScreen(d));
    const int x0 = std::max(0, x), y0 = std::max(0, y);
    const int x1 = std::min(sw, x + w), y1 = std::min(sh, y + h);
    if (x1 <= x0 || y1 <= y0) return false;
    XImage* image = XGetImage(d, DefaultRootWindow(d), x0, y0, static_cast<unsigned>(x1 - x0),
        static_cast<unsigned>(y1 - y0), AllPlanes, ZPixmap);
    if (!image) return false;
    out.assign(static_cast<std::size_t>(outW) * static_cast<std::size_t>(outH), 0u);
    const bool fast = image->bits_per_pixel == 32;
    for (int oy = 0; oy < outH; ++oy)
    {
        const int sy = std::clamp(y + oy * h / outH - y0, 0, y1 - y0 - 1);
        for (int ox = 0; ox < outW; ++ox)
        {
            const int sx = std::clamp(x + ox * w / outW - x0, 0, x1 - x0 - 1);
            unsigned long p = 0;
            if (fast)
                p = reinterpret_cast<const std::uint32_t*>(image->data + static_cast<std::size_t>(sy) * static_cast<std::size_t>(image->bytes_per_line))[sx];
            else
                p = XGetPixel(image, sx, sy);
            out[static_cast<std::size_t>(oy * outW + ox)] = static_cast<std::uint32_t>(p & 0x00FFFFFFu);
        }
    }
    XDestroyImage(image);
    return true;
}

float platform_volume()
{
    // PulseAudio / PipeWire : « Volume: front-left: 32768 /  50% ... »
    FILE* pipe = popen("pactl get-sink-volume @DEFAULT_SINK@ 2>/dev/null", "r");
    if (!pipe) return -1.0f;
    char buffer[256] {};
    std::string out;
    while (fgets(buffer, sizeof(buffer), pipe)) out += buffer;
    pclose(pipe);
    const std::size_t percent = out.find('%');
    if (percent == std::string::npos) return -1.0f;
    std::size_t start = percent;
    while (start > 0 && (std::isdigit(static_cast<unsigned char>(out[start - 1])) != 0)) --start;
    if (start == percent) return -1.0f;
    return std::clamp(std::stof(out.substr(start, percent - start)) / 100.0f, 0.0f, 1.0f);
}

bool platform_volume_cheap() { return false; }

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

double platform_idle_seconds() { return -1.0; } // (pas de mesure fiable sous Wayland)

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
