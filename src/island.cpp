// La forme de l'îlot : position en haut de l'écran, animation à ressort,
// découpe de la fenêtre et détection du survol.
#include "app.h"
#include "widgets.h"

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <string>
#include <vector>
#include <cstdio>

#if defined(_WIN32)
#include <windows.h>
#else
#include "linux_compat.h"
#include "linux_desktop.h"
#endif
#if defined(__linux__)
#include <GLFW/glfw3.h>
#endif

namespace
{
HWND islandHwnd = nullptr;
double hoverSince = -1.0;
double outsideSince = -1.0;
double holdOpenUntil = 0.0;
int lastRegion[4] = { -1, -1, -1, -1 };
// Quand la forme change de taille sous une souris immobile (clic sur un bouton),
// on ne referme pas l'îlot tant que la souris n'a pas bougé.
glm::vec2 lastTarget { 0.0f };
POINT anchorCursor {};
bool waitForMove = false;

constexpr double kExpandDelay = 0.10;
constexpr double kCollapseDelay = 0.40;
// Ressort : raideur et amortissement (amortissement < critique = léger rebond).
constexpr float kStiffness = 240.0f;
constexpr float kDamping = 23.0f;
// Rayon circulaire pendant l'animation (proche du squircle de 88 de l'îlot ouvert).
constexpr float kAnimatedRadius = 55.0f;
constexpr float kShadowOpacity = sizes::kShadowOpacity;
constexpr float kShadowBlur = sizes::kShadowBlur;

int px(float logical)
{
    return static_cast<int>(std::lround(logical * app.scale));
}

} // namespace

// ------------------------------------------------- placement et taille ---
float island_top()
{
    return app.appliedDock ? 0.0f : app.appliedTop;
}

bool dock_active()
{
    return app.appliedDock;
}

// Les tailles de base sont faites pour un écran de 1440 px de haut (34" ultra
// large) : sur un écran plus petit, tout est réduit en proportion.
float screen_factor()
{
    if (!app.settings.fitScreen) return 1.0f;
    return std::clamp(std::pow(app.monitorSize.y / 1440.0f, 0.6f), 0.72f, 1.0f);
}

float compact_content_scale()
{
    return app.settings.pillScale * app.settings.pillHeight * screen_factor();
}

float compact_height()
{
    if (banner_active()) return banner_size().y * compact_content_scale();
    return static_cast<float>(sizes::kCompactHeight) * compact_content_scale();
}

bool standby_view()
{
    return app.settings.displayMode == 2 || app.autoStandby;
}

float compact_width()
{
    if (banner_active()) return banner_size().x * app.settings.pillScale * app.settings.pillWidth * screen_factor();
    return static_cast<float>(activity_running() || media_active() ?
        sizes::kCompactActiveWidth : sizes::kCompactWidth) * app.settings.pillScale * app.settings.pillWidth * screen_factor();
}

// Raccords courbes du mode dock (calcul identique à celui du moteur pour une
// profondeur d'encoche de kDockDepth).
float dock_flare()
{
    if (!app.appliedDock) return 0.0f;
    // Raccords un peu plus marqués une fois ouvert.
    const float t = std::clamp(island_progress(), 0.0f, 1.0f);
    const float s = compact_content_scale();
    return std::min((8.0f + 4.0f * t) * s, app.shapeHeight * 0.5f);
}

void island_request_reposition()
{
    app.placementDirty = true;
}

namespace
{
// Rectangle de la forme dans la fenêtre, en pixels.
RECT shape_rect()
{
    const float left = (static_cast<float>(sizes::kWindowWidth) - app.shapeWidth) * 0.5f;
    RECT rect {};
    rect.left = px(left);
    rect.top = px(island_top());
    rect.right = px(left + app.shapeWidth);
    rect.bottom = px(island_top() + app.shapeHeight);
    return rect;
}

// Retrait du bord d'un coin « squircle » du moteur (puissance 4) à la
// distance dy du haut (ou du bas).
float squircle_inset(float radius, float dy)
{
    if (radius <= 0.0f || dy >= radius) return 0.0f;
    const float u = (radius - dy) / radius;
    return radius * (1.0f - std::pow(std::max(1.0f - u * u * u * u, 0.0f), 0.25f));
}

float circle_inset(float radius, float dy)
{
    if (dy >= radius) return 0.0f;
    const float u = radius - dy;
    return radius - std::sqrt(std::max(radius * radius - u * u, 0.0f));
}

// ----------------------------------------------------------- l'ombre ---
// Une fenêtre à part, juste sous l'îlot, entièrement « transparente » aux
// clics : l'ombre ne bloque jamais ce qu'il y a dessous (onglets du
// navigateur...). Elle est calculée ici, pixel par pixel, à partir de la
// même forme que l'îlot.
#if defined(_WIN32)
HWND shadowHwnd = nullptr;
int lastShadow[6] = { -1, -1, -1, -1, -1, -1 };

LRESULT CALLBACK shadow_proc(HWND hwnd, UINT message, WPARAM wParam, LPARAM lParam)
{
    if (message == WM_NCHITTEST) return HTTRANSPARENT;
    if (message == WM_MOUSEACTIVATE) return MA_NOACTIVATE;
    return DefWindowProcW(hwnd, message, wParam, lParam);
}

void shadow_create()
{
    if (shadowHwnd) return;
    WNDCLASSW wc {};
    wc.lpfnWndProc = shadow_proc;
    wc.hInstance = GetModuleHandleW(nullptr);
    wc.lpszClassName = L"VibranceIslandShadow";
    RegisterClassW(&wc);
    shadowHwnd = CreateWindowExW(
        WS_EX_LAYERED | WS_EX_TRANSPARENT | WS_EX_TOOLWINDOW | WS_EX_NOACTIVATE | WS_EX_TOPMOST,
        wc.lpszClassName, L"", WS_POPUP, 0, 0, 1, 1, nullptr, nullptr, wc.hInstance, nullptr);
    if (shadowHwnd) ShowWindow(shadowHwnd, SW_SHOWNOACTIVATE);
}

// Distance signée au bord de la forme (négative à l'intérieur), en pixels.
float shape_distance(float px, float py, float halfW, float halfH, float radius, bool squircle)
{
    const float r = std::min(radius, std::min(halfW, halfH));
    const float qx = std::abs(px) - (halfW - r);
    const float qy = std::abs(py) - (halfH - r);
    const float ox = std::max(qx, 0.0f);
    const float oy = std::max(qy, 0.0f);
    float norm = 0.0f;
    if (ox <= 0.0f) norm = oy;
    else if (oy <= 0.0f) norm = ox;
    else if (squircle)
    {
        const float x2 = ox * ox, y2 = oy * oy;
        norm = std::pow(x2 * x2 + y2 * y2, 0.25f);
    }
    else norm = std::sqrt(ox * ox + oy * oy);
    return norm + std::min(std::max(qx, qy), 0.0f) - r;
}

void shadow_update()
{
#if defined(ISLAND_DEBUG_NOSHADOW)
    return;
#endif
    if (!app.settings.shadow)
    {
        if (shadowHwnd && IsWindowVisible(shadowHwnd)) ShowWindow(shadowHwnd, SW_HIDE);
        lastShadow[0] = -1;
        return;
    }
    shadow_create();
    if (!shadowHwnd || !islandHwnd) return;
    RECT window {};
    GetWindowRect(islandHwnd, &window);
    const RECT shape = shape_rect();
    const int width = shape.right - shape.left;
    const int height = shape.bottom - shape.top;
    const IslandCorner corner = island_corner(true);
    const float radius = corner.radius * app.scale;
    const bool squircle = corner.squircle > 0.5f;
    const int key[6] = { window.left + shape.left, window.top + shape.top, width, height,
        static_cast<int>(std::lround(radius * 8.0f)), squircle ? 1 : 0 };
    if (std::equal(key, key + 6, lastShadow)) return;
    std::copy(key, key + 6, lastShadow);
    if (width <= 0 || height <= 0) return;

    const float blur = kShadowBlur * app.scale;
    const int margin = static_cast<int>(std::ceil(blur)) + 2;
    const int w = width + margin * 2;
    const int h = height + margin * 2;

    BITMAPINFO info {};
    info.bmiHeader.biSize = sizeof(BITMAPINFOHEADER);
    info.bmiHeader.biWidth = w;
    info.bmiHeader.biHeight = -h; // de haut en bas
    info.bmiHeader.biPlanes = 1;
    info.bmiHeader.biBitCount = 32;
    info.bmiHeader.biCompression = BI_RGB;
    HDC screen = GetDC(nullptr);
    HDC memory = CreateCompatibleDC(screen);
    void* bits = nullptr;
    HBITMAP bitmap = CreateDIBSection(screen, &info, DIB_RGB_COLORS, &bits, nullptr, 0);
    if (!bitmap || !bits)
    {
        DeleteDC(memory);
        ReleaseDC(nullptr, screen);
        return;
    }
    std::uint32_t* pixels = static_cast<std::uint32_t*>(bits);
    const float halfW = width * 0.5f;
    const float halfH = height * 0.5f;
    for (int y = 0; y < h; ++y)
    {
        const float py = y + 0.5f - margin - halfH;
        for (int x = 0; x < w; ++x)
        {
            const float pxl = x + 0.5f - margin - halfW;
            const float d = shape_distance(pxl, py, halfW, halfH, radius, squircle);
            std::uint32_t alpha = 0;
            if (d > -1.5f && d < blur)
            {
                // Même dégradé que les ombres du moteur (smoothstep sur ±flou).
                const float t = std::clamp((d + blur) / (2.0f * blur), 0.0f, 1.0f);
                const float a = kShadowOpacity * (1.0f - t * t * (3.0f - 2.0f * t));
                alpha = static_cast<std::uint32_t>(std::lround(std::clamp(a, 0.0f, 1.0f) * 255.0f));
            }
            pixels[y * w + x] = alpha << 24; // noir prémultiplié
        }
    }
    HGDIOBJ old = SelectObject(memory, bitmap);
    POINT position { key[0] - margin, key[1] - margin };
    SIZE size { w, h };
    POINT origin { 0, 0 };
    BLENDFUNCTION blend { AC_SRC_OVER, 0, 255, AC_SRC_ALPHA };
    UpdateLayeredWindow(shadowHwnd, screen, &position, &size, memory, &origin, 0, &blend, ULW_ALPHA);
    SelectObject(memory, old);
    DeleteObject(bitmap);
    DeleteDC(memory);
    ReleaseDC(nullptr, screen);
    // Juste sous l'îlot.
    SetWindowPos(shadowHwnd, islandHwnd, 0, 0, 0, 0, SWP_NOMOVE | SWP_NOSIZE | SWP_NOACTIVATE);
}
#endif

void apply_region()
{
#if defined(_WIN32)
    if (!islandHwnd) return;
    if (app.composition)
    {
        // Fenêtre transparente : rien à découper. L'ombre est dessinée avec
        // l'îlot (parfaitement synchronisée), et les clics passent au travers
        // de tout ce qui n'est pas l'îlot (voir update_click_through).
        if (lastRegion[3] != -2)
        {
            SetWindowRgn(islandHwnd, nullptr, TRUE);
            lastRegion[0] = lastRegion[1] = lastRegion[2] = -1;
            lastRegion[3] = -2;
        }
        return;
    }
    shadow_update();
    if (app.settings.shadow && shadowHwnd && !IsWindowVisible(shadowHwnd)) ShowWindow(shadowHwnd, SW_SHOWNOACTIVATE);
#if defined(ISLAND_DEBUG_NOREGION)
    return;
#endif
    RECT rect = shape_rect();
    // Avec le module de Vibrance, les bords sont lissés par le rendu : on laisse
    // une petite marge. Sinon, la découpe est exactement la forme.
    const int margin = app.composition ? px(2.0f) : 0;
    const IslandCorner top = island_corner(true);
    const IslandCorner bottom = island_corner(false);
    const int bubbleCount = app.mode == IslandMode::eCompact ? static_cast<int>(island_bubbles().size()) : 0;
    const int key = static_cast<int>(std::lround(top.radius * 8.0f + top.squircle * 1000.0f)) + bubbleCount * 100000 +
        (app.appliedDock ? 1000000 : 0) + rect.top * 10000000;
    if (rect.left == lastRegion[0] && rect.right == lastRegion[1] &&
        rect.bottom == lastRegion[2] && key == lastRegion[3])
    {
        return;
    }
    lastRegion[0] = rect.left;
    lastRegion[1] = rect.right;
    lastRegion[2] = rect.bottom;
    lastRegion[3] = key;

    // Contour de la forme, ligne par ligne dans les coins.
    const auto inset = [&](const IslandCorner& corner, float dy) {
        return corner.squircle > 0.5f ? squircle_inset(corner.radius, dy) : circle_inset(corner.radius, dy);
    };
    const float height = app.shapeHeight;
    std::vector<POINT> left;
    const int rows = std::max(1, px(height));
    for (int row = 0; row <= rows; ++row)
    {
        const float y = static_cast<float>(row) / app.scale;
        const float fromTop = y;
        const float fromBottom = height - y;
        float x = 0.0f;
        const float flare = dock_flare();
        if (flare > 0.5f && fromTop < flare)
        {
            // Raccord courbe vers le bord de l'écran (mode dock).
            const float d = flare - fromTop;
            x = -(flare - std::sqrt(std::max(flare * flare - d * d, 0.0f)));
        }
        else if (fromTop < top.radius) x = inset(top, fromTop);
        else if (fromBottom < bottom.radius) x = inset(bottom, fromBottom);
        left.push_back({ rect.left - margin + px(x), rect.top + row + (row == rows ? margin : 0) });
    }
    std::vector<POINT> outline;
    outline.reserve(left.size() * 2);
    for (const POINT& point : left) outline.push_back(point);
    for (auto it = left.rbegin(); it != left.rend(); ++it)
    {
        // Côté droit : symétrique.
        outline.push_back({ rect.right + rect.left - it->x, it->y });
    }
    HRGN region = CreatePolygonRgn(outline.data(), static_cast<int>(outline.size()), WINDING);
    for (int i = 0; i < bubbleCount; ++i)
    {
        const glm::vec4 r = bubble_rect(i);
        HRGN bubble = CreateEllipticRgn(px(r.x), px(r.y), px(r.x + r.z) + 1, px(r.y + r.w) + 1);
        CombineRgn(region, region, bubble, RGN_OR);
        DeleteObject(bubble);
    }
    SetWindowRgn(islandHwnd, region, TRUE);
#endif
}
}

glm::vec2 classic_size()
{
    switch (app.tab)
    {
    case Tab::eMedia: return sizes::kMediaSize;
    case Tab::eTimer:
        return app.timer.active() ? sizes::kTimerActiveSize : sizes::kTimerSize;
    case Tab::eStopwatch: return sizes::kStopwatchSize;
    case Tab::eSettings: return { sizes::kSettingsSize.x, settings_page_height() };
    case Tab::eShelf: return sizes::kShelfSize;
    }
    return sizes::kTimerSize;
}

glm::vec2 expanded_size()
{
    if (app.tab != Tab::eSettings && app.tab != Tab::eShelf)
    {
        if (standby_view()) return sizes::kStandbySize;
        if (app.settings.displayMode == 1) return sizes::kCompactModeSize;
    }
    return classic_size();
    return sizes::kTimerSize;
}

void bring_to_front()
{
#if defined(_WIN32)
    // Toujours au-dessus des autres fenêtres, sans leur voler le clavier.
    if (islandHwnd)
    {
        SetWindowPos(islandHwnd, HWND_TOPMOST, 0, 0, 0, 0,
            SWP_NOMOVE | SWP_NOSIZE | SWP_NOACTIVATE | SWP_NOOWNERZORDER);
        if (shadowHwnd)
        {
            SetWindowPos(shadowHwnd, islandHwnd, 0, 0, 0, 0, SWP_NOMOVE | SWP_NOSIZE | SWP_NOACTIVATE);
        }
    }
#elif defined(__linux__)
    desktop_raise();
#endif
}

glm::vec2 island_target_size()
{
    if (app.mode == IslandMode::eExpanded)
    {
        return expanded_size() * app.settings.openScale * screen_factor(); // taille choisie, adaptée à l'écran
    }
    // Pilule, à la taille choisie dans les réglages ; elle s'agrandit un peu
    // sous la souris, comme les encoches animées du Mac.
    if (app.pillHovered)
    {
        const float s = compact_content_scale();
        return { compact_width() + 14.0f * s, compact_height() + 4.0f * s };
    }
    return { compact_width(), compact_height() };
}

bool island_content_ready()
{
    const glm::vec2 target = island_target_size();
    return app.mode == IslandMode::eExpanded &&
        std::abs(app.shapeWidth - target.x) < 24.0f &&
        std::abs(app.shapeHeight - target.y) < 14.0f;
}

// Échelle de l'île ouverte (taille choisie × adaptation à l'écran).
float open_factor()
{
    return app.settings.openScale * screen_factor();
}

float island_progress()
{
    // Par rapport à la taille réelle de l'île ouverte (sinon, réduite, elle
    // n'était jamais « complètement ouverte » et ses coins restaient faux).
    const float compact = compact_height();
    const float range = std::max(expanded_size().y * open_factor() - compact, 1.0f);
    return std::clamp((app.shapeHeight - compact) / range, 0.0f, 1.0f);
}

IslandCorner island_corner(bool top)
{
    // Pilule et animation : arrondis circulaires (demi-cercles parfaits en
    // pilule, comme Vibrance). Ouvert : grands coins « squircle » mesurés sur
    // Vibrance. Le moteur dessine toujours ses squircles en puissance 4 : un
    // cercle de rayon 55 en est très proche, d'où un passage sans à-coup.
    if (app.appliedDock)
    {
        // Encoche de Mac : bord du haut droit, coins du bas peu arrondis en
        // pilule, plus généreux une fois ouverte ; toujours des arcs de cercle
        // pour une animation sans à-coup.
        if (top) return { 0.0f, 0.0f };
        const float t = std::clamp(island_progress(), 0.0f, 1.0f);
        const float closed = std::min(app.shapeHeight * 0.5f, 11.0f * compact_content_scale());
        return { std::min(app.shapeHeight * 0.5f, closed + (30.0f * open_factor() - closed) * t), 0.0f };
    }
    const float t = island_progress();
    const float half = app.shapeHeight * 0.5f;
    // Arrondis proportionnels à la taille de l'île ouverte.
    if (t >= 0.97f) return { std::min(half, sizes::kCornerRadius * open_factor()), 1.0f };
    const float radius = std::min(half, half + (kAnimatedRadius * open_factor() - half) * t);
    return { std::max(radius, 0.0f), 0.0f };
}

float island_corner_radius()
{
    // Pilule : demi-hauteur. Îlot ouvert : grands arrondis.
    const float pill = app.shapeHeight * 0.5f;
    return std::min(pill, sizes::kExpandedRadius * open_factor());
}

glm::vec2 island_screen_origin()
{
    {
    RECT window {};
    GetWindowRect(islandHwnd, &window);
    const RECT shape = shape_rect();
    return { static_cast<float>(window.left + shape.left), static_cast<float>(window.top + shape.top) };
    }
}

#if defined(_WIN32)
namespace
{
BOOL CALLBACK collect_monitor(HMONITOR monitor, HDC, LPRECT, LPARAM data)
{
    reinterpret_cast<std::vector<HMONITOR>*>(data)->push_back(monitor);
    return TRUE;
}

std::vector<HMONITOR> monitors()
{
    std::vector<HMONITOR> list;
    EnumDisplayMonitors(nullptr, nullptr, collect_monitor, reinterpret_cast<LPARAM>(&list));
    return list;
}

// Écran choisi dans les réglages (0 = principal).
HMONITOR chosen_monitor()
{
    const std::vector<HMONITOR> list = monitors();
    const int index = app.settings.screen;
    if (index >= 1 && index <= static_cast<int>(list.size())) return list[static_cast<std::size_t>(index - 1)];
    const POINT origin { 0, 0 };
    return MonitorFromPoint(origin, MONITOR_DEFAULTTOPRIMARY);
}
} // namespace
#endif

int island_monitor_count()
{
#if defined(_WIN32)
    return static_cast<int>(monitors().size());
#else
    return linux_monitor_count();
#endif
}

void island_reposition()
{
    GLFWwindow* window = app.window->native_window();
    int x = 0;
    int y = 0;
#if defined(_WIN32)
    MONITORINFO info {};
    info.cbSize = sizeof(info);
    GetMonitorInfoW(chosen_monitor(), &info);
    // Échelle de cet écran (125 %, 150 %...).
    UINT dpiX = 96, dpiY = 96;
    using GetDpiForMonitorFn = HRESULT(WINAPI*)(HMONITOR, int, UINT*, UINT*);
    if (HMODULE shcore = LoadLibraryW(L"shcore.dll"))
    {
        if (auto getDpi = reinterpret_cast<GetDpiForMonitorFn>(GetProcAddress(shcore, "GetDpiForMonitor")))
        {
            if (getDpi(chosen_monitor(), 0, &dpiX, &dpiY) == S_OK) app.scale = std::max(static_cast<float>(dpiX) / 96.0f, 1.0f);
        }
        FreeLibrary(shcore);
    }
    const int windowWidth = px(static_cast<float>(sizes::kWindowWidth));
    app.appliedTop = app.settings.topGap;
    app.monitorSize = { static_cast<float>(info.rcMonitor.right - info.rcMonitor.left) / app.scale,
        static_cast<float>(info.rcMonitor.bottom - info.rcMonitor.top) / app.scale };
    app.appliedDock = app.settings.dock;
    app.placementDirty = false;
    // Centré, puis décalé selon le réglage, sans sortir de l'écran. En mode
    // dock, l'îlot touche le haut de l'écran (même au-dessus de la barre des
    // tâches placée en haut).
    const int areaLeft = app.appliedDock ? info.rcMonitor.left : info.rcWork.left;
    const int areaRight = app.appliedDock ? info.rcMonitor.right : info.rcWork.right;
    x = areaLeft + ((areaRight - areaLeft) - windowWidth) / 2 + px(app.settings.offsetX);
    x = std::clamp(x, areaLeft - windowWidth / 2 + px(130.0f), std::max(areaLeft - windowWidth / 2 + px(130.0f),
        areaRight - windowWidth / 2 - px(130.0f)));
    y = app.appliedDock ? info.rcMonitor.top : info.rcWork.top;
#else
    const LinuxMonitor info = linux_monitor(app.settings.screen);
    app.scale = info.scale;
    const int windowWidth = px(static_cast<float>(sizes::kWindowWidth));
    app.appliedTop = app.settings.topGap;
    app.monitorSize = { static_cast<float>(info.full.z - info.full.x) / app.scale,
        static_cast<float>(info.full.w - info.full.y) / app.scale };
    app.appliedDock = app.settings.dock;
    app.placementDirty = false;
    const int areaLeft = app.appliedDock ? info.full.x : info.work.x;
    const int areaRight = app.appliedDock ? info.full.z : info.work.z;
    x = areaLeft + ((areaRight - areaLeft) - windowWidth) / 2 + px(app.settings.offsetX);
    x = std::clamp(x, areaLeft - windowWidth / 2 + px(130.0f), std::max(areaLeft - windowWidth / 2 + px(130.0f),
        areaRight - windowWidth / 2 - px(130.0f)));
    y = app.appliedDock ? info.full.y : info.work.y;
#endif
    const int width = px(static_cast<float>(sizes::kWindowWidth));
    const int height = px(static_cast<float>(sizes::kWindowHeight));
    if (GlfwPanelWindow* panel = app.window->panel())
    {
        panel->set_size(width, height);
#if !defined(__APPLE__)
        // Écran à 125 %, 150 %, 200 %... : le moteur dessine à l'échelle
        // pixels / taille de fenêtre, toujours 1 sous X11 et Windows. On lui
        // donne celle de l'écran, sinon le contenu ne suit pas la fenêtre.
        int w = 0, h = 0, fw = 0, fh = 0;
        glfw_window_size(window, w, h);
        glfw_framebuffer_size(window, fw, fh);
        const float ratio = w > 0 && fw > 0 ? static_cast<float>(fw) / static_cast<float>(w) : 1.0f;
        panel->set_ui_scale(app.scale / ratio);
#endif
    }
    set_glfw_window_position(window, x, y);
    bring_to_front();
#if defined(_WIN32)
    lastRegion[0] = lastRegion[1] = lastRegion[2] = lastRegion[3] = -1;
#endif
    apply_region();
    app.rebuildRequested = true;
}

void island_initialise()
{
    GLFWwindow* window = app.window->native_window();
    islandHwnd = static_cast<HWND>(glfw_native_window_handle(window));
#if !defined(_WIN32)
    linux_compat_set_window(window);
    if (!islandHwnd) islandHwnd = window; // simple marqueur « fenêtre prête » sous Linux
#endif
    app.scale = std::max(glfw_content_scale(window).x, 1.0f);
    const glm::vec2 target = island_target_size();
    app.shapeWidth = target.x;
    app.shapeHeight = target.y;
    island_reposition();
}


// Sur quelle bulle (à côté de la pilule) est le curseur ? -1 : aucune.
int cursor_bubble(POINT cursor, const RECT& window)
{
    if (app.mode != IslandMode::eCompact) return -1;
    const std::vector<Bubble> bubbles = island_bubbles();
    for (int i = 0; i < static_cast<int>(bubbles.size()); ++i)
    {
        const glm::vec4 r = bubble_rect(i);
        const float cx = static_cast<float>(window.left) + (r.x + r.z * 0.5f) * app.scale;
        const float cy = static_cast<float>(window.top) + (r.y + r.w * 0.5f) * app.scale;
        const float radius = r.z * 0.5f * app.scale;
        const float dx = static_cast<float>(cursor.x) - cx;
        const float dy = static_cast<float>(cursor.y) - cy;
        if (dx * dx + dy * dy <= radius * radius) return i;
    }
    return -1;
}

bool cursor_on_bubble(POINT cursor, const RECT& window)
{
    return cursor_bubble(cursor, window) >= 0;
}

#if defined(__linux__)
// La zone cliquable de la fenêtre est exactement la forme de l'îlot : le
// bureau (X11 ou Wayland) laisse passer la souris partout ailleurs.
bool linux_input_region(const RECT& shape)
{
    std::vector<glm::ivec4> rects;
    const int left = static_cast<int>(shape.left), top = static_cast<int>(shape.top);
    const int width = static_cast<int>(shape.right - shape.left), height = static_cast<int>(shape.bottom - shape.top);
    // Sous Wayland la souris n'est connue que dans cette zone : elle prend tout
    // de suite la taille finale de l'îlot ouvert, marge tolérée comprise, et
    // garde l'ancienne tant que la souris n'a pas bougé (changement d'onglet).
    static glm::ivec4 kept { 0 };
    if (desktop_wayland() && app.mode == IslandMode::eExpanded)
    {
        const glm::vec2 target = island_target_size();
        const int w = std::max(width, px(target.x)) + 2 * px(24.0f), h = std::max(height, px(target.y)) + px(12.0f);
        glm::ivec4 zone { (px(static_cast<float>(sizes::kWindowWidth)) - w) / 2, top, w, h };
        if (waitForMove && kept.z > 0)
            zone = { std::min(zone.x, kept.x), zone.y, std::max(zone.z, kept.z), std::max(zone.w, kept.w) };
        if (zone != kept && app.scene) app.scene->mark_dirty(); // le bureau ne relit la zone qu'avec une nouvelle image
        kept = zone;
        rects.push_back(zone);
        return desktop_input_region(rects);
    }
    if (kept.z > 0 && app.scene) app.scene->mark_dirty();
    kept = { 0, 0, 0, 0 };
    {
        const IslandCorner corner = island_corner(true);
        const int r = std::min(px(corner.radius), height / 2);
        rects.push_back({ left, top + r, width, height - 2 * r });
        for (int dy = 0; dy < r; dy += 2)
        {
            const float at = (static_cast<float>(dy) + 1.0f) / app.scale;
            const int inset = px(corner.squircle > 0.5f ? squircle_inset(corner.radius, at) : circle_inset(corner.radius, at));
            const int h = std::min(2, r - dy);
            rects.push_back({ left + inset, top + dy, width - 2 * inset, h });
            rects.push_back({ left + inset, top + height - dy - h, width - 2 * inset, h });
        }
    }
    for (int i = 0; i < static_cast<int>(island_bubbles().size()) && app.mode == IslandMode::eCompact; ++i)
    {
        const glm::vec4 b = bubble_rect(i);
        rects.push_back({ px(b.x), px(b.y), px(b.z), px(b.w) });
    }
    return desktop_input_region(rects);
}
#endif

// Les clics traversent la fenêtre partout sauf sur l'îlot lui-même (la
// fenêtre est plus grande que l'îlot pour l'ombre et l'animation).
bool clickThrough = false;
void update_click_through(POINT cursor, const RECT& window)
{
    if (!app.composition || !app.window) return;
    const RECT shape = shape_rect();
#if defined(__linux__)
    if (linux_input_region(shape)) return;
#endif
    const float x = static_cast<float>(cursor.x - window.left - shape.left);
    const float y = static_cast<float>(cursor.y - window.top - shape.top);
    const float w = static_cast<float>(shape.right - shape.left);
    const float h = static_cast<float>(shape.bottom - shape.top);
    bool onShape = x >= 0.0f && y >= 0.0f && x < w && y < h;
    if (onShape)
    {
        // Les coins arrondis ne comptent pas.
        const IslandCorner corner = island_corner(true);
        const float r = corner.radius * app.scale;
        const float dy = std::min(y, h - y);
        const float inset = dy >= r ? 0.0f :
            (corner.squircle > 0.5f ? squircle_inset(corner.radius, dy / app.scale) :
                circle_inset(corner.radius, dy / app.scale)) * app.scale;
        onShape = x >= inset && x < w - inset;
    }
    onShape = onShape || cursor_on_bubble(cursor, window);
    const bool pressed = (GetAsyncKeyState(VK_LBUTTON) & 0x8000) != 0;
    const bool want = !onShape && !pressed && !app.dialDragging && !app.seekDragging;
    if (want != clickThrough)
    {
        set_glfw_mouse_passthrough(app.window->native_window(), want);
        clickThrough = want;
    }
}

#if defined(_WIN32)
// Floute la photo de l'écran (0x00RRGGBB, w x h) et la confie au moteur.
void process_backdrop(std::uint32_t* pixels, int w, int h)
{
    Engine* engine = app.window ? app.window->engine() : nullptr;
    if (!engine) return;
    // La pilule (et son ombre) est sur la photo : on la remplace par la
    // ligne juste en dessous, sous la partie opaque du haut de l'îlot.
    const int clean = std::min(h - 1, static_cast<int>(std::lround((island_top() +
        compact_height() + sizes::kShadowBlur + 4.0f) *
        static_cast<float>(h) / static_cast<float>(std::max(px(static_cast<float>(sizes::kWindowHeight)), 1)))));
    for (int y = 0; y < clean; ++y)
    {
        std::copy(pixels + clean * w, pixels + clean * w + w, pixels + y * w);
    }
#if defined(ISLAND_TEST_BACKDROP)
    // Test : un fond coloré à rayures à la place de l'écran.
    for (int y = 0; y < h; ++y)
        for (int x = 0; x < w; ++x)
            pixels[y * w + x] = ((x / 40 + y / 40) % 2) ? 0x00D02040u : 0x00F0B020u;
#endif
    // Flou fort et bon marché : on réduit fortement la photo (moyenne de
    // chaque bloc), puis on l'agrandit en interpolant ; le moteur lisse
    // ensuite le résultat.
    const int factor = std::max(1, static_cast<int>(std::lround(24.0f * app.scale)));
    const int sw = std::max(2, w / factor);
    const int sh = std::max(2, h / factor);
    std::vector<float> small(static_cast<std::size_t>(sw) * static_cast<std::size_t>(sh) * 3u, 0.0f);
    std::vector<int> counts(static_cast<std::size_t>(sw) * static_cast<std::size_t>(sh), 0);
    for (int y = 0; y < h; ++y)
    {
        const int sy = std::min(sh - 1, y * sh / h);
        for (int x = 0; x < w; ++x)
        {
            const int sx = std::min(sw - 1, x * sw / w);
            const std::uint32_t p = pixels[y * w + x];
            const std::size_t k = static_cast<std::size_t>(sy * sw + sx);
            small[k * 3u + 0u] += static_cast<float>((p >> 16) & 0xFFu);
            small[k * 3u + 1u] += static_cast<float>((p >> 8) & 0xFFu);
            small[k * 3u + 2u] += static_cast<float>(p & 0xFFu);
            ++counts[k];
        }
    }
    for (std::size_t k = 0; k < counts.size(); ++k)
    {
        const float n = static_cast<float>(std::max(counts[k], 1));
        small[k * 3u + 0u] /= n;
        small[k * 3u + 1u] /= n;
        small[k * 3u + 2u] /= n;
    }
    for (int y = 0; y < h; ++y)
    {
        const float fy = std::clamp((static_cast<float>(y) + 0.5f) * static_cast<float>(sh) / static_cast<float>(h) - 0.5f,
            0.0f, static_cast<float>(sh - 1));
        const int y0 = static_cast<int>(fy);
        const int y1 = std::min(y0 + 1, sh - 1);
        const float ty = fy - static_cast<float>(y0);
        for (int x = 0; x < w; ++x)
        {
            const float fx = std::clamp((static_cast<float>(x) + 0.5f) * static_cast<float>(sw) / static_cast<float>(w) - 0.5f,
                0.0f, static_cast<float>(sw - 1));
            const int x0 = static_cast<int>(fx);
            const int x1 = std::min(x0 + 1, sw - 1);
            const float tx = fx - static_cast<float>(x0);
            std::uint32_t out = 0;
            for (int c = 0; c < 3; ++c)
            {
                const auto at = [&](int xx, int yy) { return small[static_cast<std::size_t>(yy * sw + xx) * 3u + static_cast<std::size_t>(c)]; };
                const float top = at(x0, y0) + (at(x1, y0) - at(x0, y0)) * tx;
                const float bottom = at(x0, y1) + (at(x1, y1) - at(x0, y1)) * tx;
                const float v = std::clamp(top + (bottom - top) * ty, 0.0f, 255.0f);
                out |= static_cast<std::uint32_t>(std::lround(v)) << (16 - 8 * c);
            }
            pixels[y * w + x] = out;
        }
    }
    std::vector<unsigned char> rgba(static_cast<std::size_t>(w) * static_cast<std::size_t>(h) * 4u);
    double r = 0.0, g = 0.0, b = 0.0;
    for (int i = 0; i < w * h; ++i)
    {
        const std::uint32_t p = pixels[i];
        rgba[static_cast<std::size_t>(i) * 4u + 0u] = static_cast<unsigned char>((p >> 16) & 0xFFu);
        rgba[static_cast<std::size_t>(i) * 4u + 1u] = static_cast<unsigned char>((p >> 8) & 0xFFu);
        rgba[static_cast<std::size_t>(i) * 4u + 2u] = static_cast<unsigned char>(p & 0xFFu);
        rgba[static_cast<std::size_t>(i) * 4u + 3u] = 255u;
        r += (p >> 16) & 0xFFu;
        g += (p >> 8) & 0xFFu;
        b += p & 0xFFu;
    }
    const double n = 255.0 * w * h;
    app.backdropColour = { static_cast<float>(r / n), static_cast<float>(g / n), static_cast<float>(b / n) };
    app.backdropReady = engine->set_external_backdrop_rgba(static_cast<std::uint32_t>(w),
        static_cast<std::uint32_t>(h), rgba.data(), rgba.size());
}

// Fond « acrylique » : une photo de l'écran sous la fenêtre, prise quand
// l'îlot commence à s'ouvrir, que le moteur floute lui-même sous la forme.
// Tout est donc dessiné dans la même image que l'îlot : le fond ne change
// plus d'aspect pendant l'animation ni en changeant d'onglet.
void sample_backdrop()
{
    // Désactivé : la photo de l'écran posait problème (elle pouvait contenir
    // l'îlot lui-même). Le flou vient maintenant directement de Windows.
    if (true) return;
    if (!app.settings.glass || !app.window) return;
    Engine* engine = app.window->engine();
    if (!engine) return;
    const int w = static_cast<int>(engine->render_width());
    const int h = static_cast<int>(engine->render_height());
    if (w <= 0 || h <= 0) return;
    RECT window {};
    GetWindowRect(islandHwnd, &window);
    const int sourceW = window.right - window.left;
    const int sourceH = window.bottom - window.top;

    HDC screen = GetDC(nullptr);
    HDC memory = CreateCompatibleDC(screen);
    BITMAPINFO info {};
    info.bmiHeader.biSize = sizeof(BITMAPINFOHEADER);
    info.bmiHeader.biWidth = w;
    info.bmiHeader.biHeight = -h;
    info.bmiHeader.biPlanes = 1;
    info.bmiHeader.biBitCount = 32;
    info.bmiHeader.biCompression = BI_RGB;
    void* bits = nullptr;
    HBITMAP bitmap = CreateDIBSection(screen, &info, DIB_RGB_COLORS, &bits, nullptr, 0);
    if (bitmap && bits)
    {
        HGDIOBJ old = SelectObject(memory, bitmap);
        if (sourceW == w && sourceH == h)
        {
            BitBlt(memory, 0, 0, w, h, screen, window.left, window.top, SRCCOPY);
        }
        else
        {
            SetStretchBltMode(memory, HALFTONE);
            StretchBlt(memory, 0, 0, w, h, screen, window.left, window.top, sourceW, sourceH, SRCCOPY);
        }
        GdiFlush();
        std::uint32_t* pixels = static_cast<std::uint32_t*>(bits);
        process_backdrop(pixels, w, h);
        SelectObject(memory, old);
    }
    if (bitmap) DeleteObject(bitmap);
    DeleteDC(memory);
    ReleaseDC(nullptr, screen);
}
#endif

#if defined(_WIN32)
// Une application (film, jeu...) occupe-t-elle tout l'écran de l'îlot ?
bool fullscreen_app_active_impl()
{
    HWND foreground = GetForegroundWindow();
    if (!foreground || foreground == islandHwnd || foreground == shadowHwnd) return false;
    wchar_t name[64] {};
    GetClassNameW(foreground, name, 64);
    const std::wstring cls = name;
    if (cls == L"Progman" || cls == L"WorkerW" || cls == L"Shell_TrayWnd" || cls == L"XamlExplorerHostIslandWindow" ||
        cls == L"MultitaskingViewFrame" || cls == L"TaskSwitcherWnd" || cls == L"ForegroundStaging" ||
        cls == L"Windows.UI.Core.CoreWindow") return false; // bureau, barre des tâches, Alt+Tab
    HMONITOR monitor = MonitorFromWindow(foreground, MONITOR_DEFAULTTONEAREST);
    if (monitor != MonitorFromWindow(islandHwnd, MONITOR_DEFAULTTONEAREST)) return false;
    MONITORINFO info {};
    info.cbSize = sizeof(info);
    GetMonitorInfoW(monitor, &info);
    RECT rect {};
    GetWindowRect(foreground, &rect);
    return rect.left <= info.rcMonitor.left && rect.top <= info.rcMonitor.top &&
        rect.right >= info.rcMonitor.right && rect.bottom >= info.rcMonitor.bottom;
}

bool hiddenForFullscreen = false;
double lastFullscreenCheck = 0.0;

// Cache l'îlot pendant un film ou un jeu en plein écran. Renvoie vrai s'il est caché.
bool update_fullscreen_hiding(double now)
{
    if (now - lastFullscreenCheck < 0.5) return hiddenForFullscreen;
    lastFullscreenCheck = now;
    // (on laisse d'abord passer l'annonce « Ne pas déranger »)
    const bool hide = app.settings.hideInFullscreen && app.mode == IslandMode::eCompact && fullscreen_app_active() &&
        !(banner_active() && app.banner.kind == App::Banner::eFocus);
    if (hide != hiddenForFullscreen)
    {
        hiddenForFullscreen = hide;
        ShowWindow(islandHwnd, hide ? SW_HIDE : SW_SHOWNOACTIVATE);
        if (shadowHwnd) ShowWindow(shadowHwnd, hide || !app.settings.shadow || app.composition ? SW_HIDE : SW_SHOWNOACTIVATE);
        if (!hide) bring_to_front();
    }
    return hiddenForFullscreen;
}
#endif

void island_capture_backdrop()
{
#if defined(_WIN32)
    sample_backdrop();
#elif defined(__linux__)
    // Ce qui se trouve sous l'îlot, relu en continu tant qu'il est ouvert ; le
    // moteur le floute ou le déforme (Liquid glass). Rien n'est envoyé si
    // l'image n'a pas changé.
    if (!app.settings.glass || !app.window || !app.window->engine()) return;
    if (desktop_kwin() && !app.settings.liquidGlass) return; // KDE : flou du compositeur
    Engine* engine = app.window->engine();
    const int w = static_cast<int>(engine->render_width());
    const int h = static_cast<int>(engine->render_height());
    RECT window {};
    GetWindowRect(islandHwnd, &window);
    static std::vector<unsigned char> rgba;
    bool changed = false;
    if (!desktop_capture_below({ static_cast<int>(window.left), static_cast<int>(window.top),
            static_cast<int>(window.right - window.left), static_cast<int>(window.bottom - window.top) }, w, h, rgba, changed))
        return;
    if (!changed) return;
    app.backdropReady = engine->set_external_backdrop_rgba(static_cast<std::uint32_t>(w), static_cast<std::uint32_t>(h), rgba.data(), rgba.size());
    if (app.scene) app.scene->mark_dirty();
#endif
}

void island_update(double dt)
{
    {
    if (!islandHwnd) return;
    const double now = now_seconds();
#if defined(_WIN32)
    if (update_fullscreen_hiding(now)) return;
#elif defined(__linux__)
    desktop_update();
    {
        // Film ou jeu en plein écran : l'îlot s'efface.
        static double lastCheck = 0.0;
        static bool hidden = false;
        if (now - lastCheck > 0.5)
        {
            lastCheck = now;
            const bool hide = app.settings.hideInFullscreen && app.mode == IslandMode::eCompact &&
                desktop_fullscreen(linux_monitor(app.settings.screen).full);
            if (hide != hidden)
            {
                hidden = hide;
                GLFWwindow* native = app.window->native_window();
                if (hide) glfwHideWindow(native);
                else { glfwShowWindow(native); island_reposition(); }
            }
        }
        if (hidden) return;
        // Fond en direct : 30 images par seconde au plus.
        static double lastBackdrop = 0.0;
        if (island_progress() > 0.01f && now - lastBackdrop > 1.0 / 30.0)
        {
            lastBackdrop = now;
            island_capture_backdrop();
        }
    }
#endif

    // Nouveau placement (écart avec le haut, décalage, dock) : appliqué une
    // fois l'îlot replié, pour ne pas le déplacer sous la souris.
    if (app.placementDirty && app.mode == IslandMode::eCompact && !app.animating)
    {
        island_reposition();
        const glm::vec2 target = island_target_size();
        app.shapeWidth = target.x;
        app.shapeHeight = target.y;
    }

    if (app.expandRequested)
    {
        app.expandRequested = false;
        holdOpenUntil = now + 6.0;
        if (app.mode != IslandMode::eExpanded)
        {
            app.mode = IslandMode::eExpanded;
            island_capture_backdrop(); // après le changement de mode : hauteur de l'îlot ouvert
            app.rebuildRequested = true;
            bring_to_front();
        }
    }

    // Survol : on teste la forme visible, pas toute la fenêtre.
    POINT cursor {};
    RECT window {};
    GetCursorPos(&cursor);
    GetWindowRect(islandHwnd, &window);
    const RECT shape = shape_rect();
    // Ouvert, on tolère une marge autour de la forme : changer d'onglet la
    // rétrécit, et elle ne doit pas se refermer sous la souris pour autant.
    const int marginX = app.mode == IslandMode::eExpanded ? px(44.0f) : 0;
    const int marginY = app.mode == IslandMode::eExpanded ? px(16.0f) : 0;
    const int bubbleIndex = cursor_bubble(cursor, window);
    const bool onBubble = bubbleIndex >= 0;
    const std::vector<Bubble> bubblesNow = island_bubbles();
    bool inside = onBubble || (cursor.x >= window.left + shape.left - marginX &&
        cursor.x < window.left + shape.right + marginX &&
        cursor.y >= window.top + shape.top &&
        cursor.y < window.top + shape.bottom + marginY);

    update_click_through(cursor, window);
    static bool mouseWasDown = false;
    const bool mouseDown = (GetAsyncKeyState(VK_LBUTTON) & 0x8000) != 0;
    struct RememberMouse { const bool& now; bool& previous; ~RememberMouse() { previous = now; } }
        rememberMouse { mouseDown, mouseWasDown };

    const glm::vec2 currentTarget = island_target_size();
    if (app.mode == IslandMode::eExpanded && currentTarget != lastTarget && lastTarget.x > 0.0f &&
        lastTarget.y > compact_height() + 1.0f)
    {
        waitForMove = true;
        anchorCursor = cursor;
    }
    lastTarget = currentTarget;
    if (waitForMove && (std::abs(cursor.x - anchorCursor.x) > 4 || std::abs(cursor.y - anchorCursor.y) > 4))
    {
        waitForMove = false;
    }

    // Visualiser de la pilule : il ne fait pas partie de la zone qui ouvre
    // l'îlot ; un clic dessus met en pause / relance la musique.
    const int visualiserWidth = px(52.0f * compact_content_scale());
    app.onVisualiser = app.mode == IslandMode::eCompact && !app.animating && media_active() &&
        app.settings.visualiser && !banner_active() && !onBubble &&
        cursor.x >= window.left + shape.right - visualiserWidth && cursor.x < window.left + shape.right &&
        cursor.y >= window.top + shape.top && cursor.y < window.top + shape.bottom;
    static bool wasOnVisualiser = false;
    if (app.onVisualiser != wasOnVisualiser)
    {
        wasOnVisualiser = app.onVisualiser;
        app.rebuildRequested = true; // bouton lecture/pause par-dessus le visualiseur
    }
    if (app.onVisualiser)
    {
        if (mouseDown && !mouseWasDown) media_command(MediaSessionCommand::eTogglePlayPause)(PointerInputEvent {});
        inside = false;
    }
    // Annonce en cours : la survoler la garde affichée ; un clic l'ouvre
    // (notification : ouvre l'app concernée).
    if (banner_active() && app.mode == IslandMode::eCompact && inside && !onBubble)
    {
        banner_hold();
        if (mouseDown && !mouseWasDown) banner_click();
        inside = false;
    }
    // Ne pas déranger (plein écran) : l'île ne s'ouvre qu'au clic.
    if (app.doNotDisturb && app.mode == IslandMode::eCompact && inside && !(mouseDown && !mouseWasDown))
    {
        inside = false;
    }
#if defined(__linux__)
    if (desktop_dragging() && app.mode == IslandMode::eExpanded) inside = true; // l'îlot attend la fin du glissement
#endif
    app.pillHovered = inside && app.mode == IslandMode::eCompact;
    if (inside || app.dialDragging || waitForMove || app.shelfDragOver)
    {
        outsideSince = -1.0;
        if (hoverSince < 0.0) hoverSince = now;
        // Ouverture au survol, ou au clic si l'utilisateur l'a choisi.
        const bool clicked = mouseDown && !mouseWasDown;
        const double delays[] = { 0.0, kExpandDelay, 0.35 };
        const double delay = delays[std::clamp(app.settings.openDelay, 0, 2)];
        const bool open = app.settings.openOnHover ? now - hoverSince >= delay : clicked;
        if (app.mode == IslandMode::eCompact && open)
        {
            // Onglet choisi dans les réglages (sinon le dernier utilisé).
            switch (app.settings.defaultTab)
            {
            case 1: app.tab = Tab::eMedia; break;
            case 2: app.tab = Tab::eTimer; break;
            case 3: app.tab = Tab::eStopwatch; break;
            default: break;
            }
            // Une bulle ouvre son onglet (minuteur ou chrono).
            if (onBubble && bubbleIndex < static_cast<int>(bubblesNow.size()))
            {
                app.tab = bubblesNow[static_cast<std::size_t>(bubbleIndex)] == Bubble::eTimer ? Tab::eTimer : Tab::eStopwatch;
            }
            app.mode = IslandMode::eExpanded;
            island_capture_backdrop(); // après le changement de mode : hauteur de l'îlot ouvert
            app.rebuildRequested = true;
            bring_to_front();
        }
    }
    else
    {
        hoverSince = -1.0;
        if (outsideSince < 0.0) outsideSince = now;
        if (app.mode == IslandMode::eExpanded && now >= holdOpenUntil && !app.autoStandby &&
            now - outsideSince >= kCollapseDelay)
        {
            app.mode = IslandMode::eCompact;
            app.rebuildRequested = true;
        }
    }
    }

    // Ressort vers la taille visée, en petits pas pour rester stable.
    const glm::vec2 target = island_target_size();
    double remaining = std::min(dt, 0.1);
    while (remaining > 0.0)
    {
        const float step = static_cast<float>(std::min(remaining, 1.0 / 240.0));
        remaining -= step;
        app.velocityWidth += ((target.x - app.shapeWidth) * kStiffness - app.velocityWidth * kDamping) * step;
        app.velocityHeight += ((target.y - app.shapeHeight) * kStiffness - app.velocityHeight * kDamping) * step;
        app.shapeWidth += app.velocityWidth * step;
        app.shapeHeight += app.velocityHeight * step;
    }
    // La forme reste dans la fenêtre, même pendant le rebond.
    app.shapeWidth = std::clamp(app.shapeWidth, 30.0f, static_cast<float>(sizes::kWindowWidth));
    app.shapeHeight = std::clamp(app.shapeHeight, 14.0f, static_cast<float>(sizes::kWindowHeight) - island_top());

    const bool settled = std::abs(target.x - app.shapeWidth) < 0.3f &&
        std::abs(target.y - app.shapeHeight) < 0.3f &&
        std::abs(app.velocityWidth) < 2.0f && std::abs(app.velocityHeight) < 2.0f;
    if (settled)
    {
        if (app.animating)
        {
            app.shapeWidth = target.x;
            app.shapeHeight = target.y;
            app.velocityWidth = 0.0f;
            app.velocityHeight = 0.0f;
            app.animating = false;
            app.rebuildRequested = true; // dernière image, bien nette
        }
        apply_region(); // sans effet si rien n'a changé (bulle du minuteur...)
        return;
    }
    app.animating = true;
    app.rebuildRequested = true;
    apply_region();
}

bool fullscreen_app_active()
{
#if defined(_WIN32)
    return fullscreen_app_active_impl();
#else
    return false;
#endif
}

// ------------------------------------------------------ animation d'accueil ---
// La fenêtre couvre tout l'écran le temps de l'animation (intro.cpp), puis
// reprend sa place habituelle.
IntroFrame island_intro_enter()
{
    IntroFrame frame;
#if defined(_WIN32)
    RECT windowRect {};
    GetWindowRect(islandHwnd, &windowRect);
    MONITORINFO info {};
    info.cbSize = sizeof(info);
    GetMonitorInfoW(chosen_monitor(), &info);
    frame.monitor = { static_cast<float>(info.rcMonitor.right - info.rcMonitor.left) / app.scale,
        static_cast<float>(info.rcMonitor.bottom - info.rcMonitor.top) / app.scale };
    frame.origin = { static_cast<float>(info.rcMonitor.left), static_cast<float>(info.rcMonitor.top) };
    const float windowLeft = static_cast<float>(windowRect.left - info.rcMonitor.left) / app.scale;
    const float windowTop = static_cast<float>(windowRect.top - info.rcMonitor.top) / app.scale;
    const float w = compact_width();
    const float h = compact_height();
    frame.pill = { windowLeft + static_cast<float>(sizes::kWindowWidth) * 0.5f - w * 0.5f, windowTop + island_top(), w, h };
    if (shadowHwnd) ShowWindow(shadowHwnd, SW_HIDE);
    SetWindowRgn(islandHwnd, nullptr, TRUE);
    if (GlfwPanelWindow* panel = app.window->panel())
        panel->set_size(info.rcMonitor.right - info.rcMonitor.left, info.rcMonitor.bottom - info.rcMonitor.top);
    set_glfw_window_position(app.window->native_window(), info.rcMonitor.left, info.rcMonitor.top);
    set_glfw_mouse_passthrough(app.window->native_window(), false);
    clickThrough = false;
    bring_to_front();
#else
#if defined(__linux__)
    desktop_input_region({}); // toute la fenêtre reçoit la souris pendant l'accueil
#endif
    RECT windowRect {};
    GetWindowRect(islandHwnd, &windowRect);
    const LinuxMonitor info = linux_monitor(app.settings.screen);
    frame.origin = { static_cast<float>(info.full.x), static_cast<float>(info.full.y) };
    frame.monitor = { static_cast<float>(info.full.z - info.full.x) / app.scale,
        static_cast<float>(info.full.w - info.full.y) / app.scale };
    const float windowLeft = static_cast<float>(windowRect.left - info.full.x) / app.scale;
    const float windowTop = static_cast<float>(windowRect.top - info.full.y) / app.scale;
    const float w = compact_width();
    const float h = compact_height();
    frame.pill = { windowLeft + static_cast<float>(sizes::kWindowWidth) * 0.5f - w * 0.5f, windowTop + island_top(), w, h };
    if (GlfwPanelWindow* panel = app.window->panel())
        panel->set_size(info.full.z - info.full.x, info.full.w - info.full.y);
    set_glfw_window_position(app.window->native_window(), info.full.x, info.full.y);
    set_glfw_mouse_passthrough(app.window->native_window(), false);
    clickThrough = false;
#endif
    return frame;
}

void island_intro_leave()
{
#if defined(_WIN32)
    lastRegion[0] = lastRegion[1] = lastRegion[2] = lastRegion[3] = -1;
#endif
    island_reposition();
}
