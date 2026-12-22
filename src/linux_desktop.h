// Intégration au bureau Linux : zone cliquable, image de ce qui se trouve sous
// l'îlot, glisser vers une autre application, volume, luminosité, presse-papiers,
// notifications et Bluetooth.
#pragma once
#if defined(__linux__)
#include <glm/vec2.hpp>
#include <glm/vec4.hpp>

#include <cstdint>
#include <filesystem>
#include <string>
#include <vector>

struct GLFWwindow;

// À appeler avant l'ouverture de la fenêtre : une seule île à la fois, et
// fenêtre X11 (XWayland compris) quand un serveur X est disponible.
void desktop_prepare();
void desktop_attach(GLFWwindow* window);
bool desktop_wayland(); // session Wayland (l'app y passe par XWayland)
bool desktop_kwin();    // KDE : le flou est fourni par le compositeur
bool desktop_attached(); // fenêtre X11 prise en charge
void desktop_update();  // une fois par image

// Zone de la fenêtre qui reçoit la souris (rectangles x, y, l, h en pixels).
// Liste vide : toute la fenêtre. Renvoie faux si le système ne sait pas le faire.
bool desktop_input_region(const std::vector<glm::ivec4>& rects);
void desktop_raise();
// Position réelle du curseur ; faux s'il est hors de l'îlot sous Wayland.
bool desktop_pointer_known();

// Image de ce qui est SOUS la fenêtre, sans l'îlot. « changed » : différente de
// la précédente.
bool desktop_capture_below(const glm::ivec4& rect, int outW, int outH, std::vector<unsigned char>& rgba, bool& changed);
bool desktop_fullscreen(const glm::ivec4& monitor);

// Glisser un élément de l'étagère vers une autre application (XDND).
enum class DragState { eNone, eRunning, eDropped, eCancelled };
bool desktop_drag_begin(bool text, const std::string& value);
DragState desktop_drag_update();
bool desktop_dragging();

float desktop_volume();
int desktop_brightness(); // 0–100, -1 si inconnue
double desktop_idle_seconds();
bool desktop_take_clipboard(std::string& preview);
struct DesktopNotification { std::string app, title, body, icon; };
bool desktop_take_notification(DesktopNotification& out);
bool desktop_take_device(std::string& name, int& battery);

std::filesystem::path desktop_cache_dir();
void desktop_play_sound(const std::filesystem::path& file);
bool desktop_autostart_enabled();
bool desktop_autostart_set(bool enabled);
// Programme lancé à part, qui survit à NookUI (mise à jour).
bool desktop_spawn_detached(const std::vector<std::string>& arguments);
std::string desktop_appimage(); // chemin du fichier .AppImage, vide sinon
#endif
