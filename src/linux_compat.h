// Équivalents Linux des quelques fonctions Windows utilisées par l'îlot
// (position du curseur, bouton de la souris, rectangle de la fenêtre).
#pragma once
#if !defined(_WIN32)
#include <glm/vec4.hpp>

struct GLFWwindow;
using HWND = void*;
struct RECT { long left = 0; long top = 0; long right = 0; long bottom = 0; };
struct POINT { long x = 0; long y = 0; };
inline constexpr int VK_LBUTTON = 1;

void linux_compat_set_window(GLFWwindow* window);
bool GetCursorPos(POINT* point);
short GetAsyncKeyState(int key);
bool GetWindowRect(HWND window, RECT* rect);
// Écran choisi (index des réglages, 0 = principal) : zone complète et zone utile, en pixels, et échelle.
struct LinuxMonitor { glm::ivec4 full { 0 }; glm::ivec4 work { 0 }; float scale = 1.0f; };
LinuxMonitor linux_monitor(int index);
int linux_monitor_count();
// Photo d'une zone de l'écran (X11), mise à la taille outW x outH, en 0x00RRGGBB.
#include <cstdint>
#include <vector>
// Volume (0–1, -1 si inconnu), batterie, inactivité (secondes, -1 si inconnue).
float platform_volume();
bool platform_volume_cheap();
bool platform_power(int& percent, bool& ac);
double platform_idle_seconds();
bool linux_capture_screen(int x, int y, int w, int h, int outW, int outH, std::vector<std::uint32_t>& out);
#endif
