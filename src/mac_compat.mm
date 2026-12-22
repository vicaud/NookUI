// Équivalents macOS des fonctions Windows utilisées par l'îlot (voir linux_compat.h).
#if defined(__APPLE__)
#include "linux_compat.h"

#import <AppKit/AppKit.h>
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
