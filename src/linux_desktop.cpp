#if defined(__linux__)
#include "linux_desktop.h"

#include <GLFW/glfw3.h>
#define GLFW_EXPOSE_NATIVE_X11
#include <GLFW/glfw3native.h>
#include <X11/Xatom.h>
#include <X11/Xlib.h>
#include <X11/Xutil.h>
#include <X11/cursorfont.h>
#include <X11/extensions/Xfixes.h>
#include <X11/extensions/Xrender.h>
#include <X11/extensions/shape.h>

#include <dlfcn.h>
#include <fcntl.h>
#include <signal.h>
#include <sys/file.h>
#include <sys/prctl.h>
#include <sys/wait.h>
#include <unistd.h>

#include <algorithm>
#include <atomic>
#include <cctype>
#include <chrono>
#include <cmath>
#include <cstdlib>
#include <cstring>
#include <deque>
#include <fstream>
#include <functional>
#include <mutex>
#include <sstream>
#include <thread>

namespace fs = std::filesystem;

namespace
{
GLFWwindow* appWindow = nullptr;
Window appXid = 0;
Display* dpy = nullptr;
Window helper = 0; // petite fenêtre invisible : sélections et glisser-déposer
XErrorHandler previousHandler = nullptr;
bool overrideRedirect = false;

double seconds()
{
    using namespace std::chrono;
    return duration<double>(steady_clock::now().time_since_epoch()).count();
}

std::string env(const char* name)
{
    const char* value = std::getenv(name);
    return value ? value : "";
}

bool contains(std::string text, std::string part)
{
    for (char& c : text) c = static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
    return text.find(part) != std::string::npos;
}

// Une fenêtre peut disparaître entre deux requêtes : ces erreurs-là sont
// normales sur notre connexion et ne doivent pas fermer l'app.
int on_x_error(Display* display, XErrorEvent* event)
{
    if (display == dpy) return 0;
    return previousHandler ? previousHandler(display, event) : 0;
}

Atom atom(const char* name) { return XInternAtom(dpy, name, False); }

std::vector<unsigned long> property(Window window, const char* name, Atom type)
{
    Atom actual = 0;
    int format = 0;
    unsigned long count = 0, left = 0;
    unsigned char* data = nullptr;
    std::vector<unsigned long> out;
    if (XGetWindowProperty(dpy, window, atom(name), 0, 1024, False, type, &actual, &format, &count, &left, &data) == Success && data)
    {
        if (format == 32)
        {
            const unsigned long* values = reinterpret_cast<const unsigned long*>(data);
            out.assign(values, values + count);
        }
        XFree(data);
    }
    return out;
}

// ----------------------------------------------- programmes extérieurs ---
// Lit la sortie d'un programme ligne par ligne ; il s'arrête avec NookUI.
bool read_program(const std::vector<std::string>& arguments, const std::function<bool(const std::string&)>& line)
{
    int fds[2];
    if (pipe2(fds, O_CLOEXEC) != 0) return false;
    std::vector<char*> argv;
    for (const std::string& a : arguments) argv.push_back(const_cast<char*>(a.c_str()));
    argv.push_back(nullptr);
    // Langue neutre : la sortie des programmes doit rester lisible par NookUI.
    std::vector<char*> envp;
    for (char** e = environ; *e; ++e)
        if (std::strncmp(*e, "LC_ALL=", 7) != 0 && std::strncmp(*e, "LANGUAGE=", 9) != 0) envp.push_back(*e);
    static char neutral[] = "LC_ALL=C.UTF-8";
    envp.push_back(neutral);
    envp.push_back(nullptr);
    const pid_t pid = fork();
    if (pid < 0) { close(fds[0]); close(fds[1]); return false; }
    if (pid == 0)
    {
        prctl(PR_SET_PDEATHSIG, SIGTERM);
        dup2(fds[1], 1);
        const int null = open("/dev/null", O_RDWR);
        dup2(null, 0);
        dup2(null, 2);
        execvpe(argv[0], argv.data(), envp.data());
        _exit(127);
    }
    close(fds[1]);
    std::string pending;
    char buffer[4096];
    ssize_t n = 0;
    bool go = true;
    while (go && (n = read(fds[0], buffer, sizeof(buffer))) != 0)
    {
        if (n < 0) { if (errno == EINTR) continue; break; }
        pending.append(buffer, static_cast<std::size_t>(n));
        std::size_t at = 0;
        while (go && (at = pending.find('\n')) != std::string::npos)
        {
            go = line(pending.substr(0, at));
            pending.erase(0, at + 1);
        }
    }
    if (go && !pending.empty()) line(pending);
    close(fds[0]);
    if (!go) kill(pid, SIGTERM);
    int status = 0;
    waitpid(pid, &status, 0);
    return !go || (WIFEXITED(status) && WEXITSTATUS(status) == 0);
}

std::string run(const std::vector<std::string>& arguments)
{
    std::string out;
    if (!read_program(arguments, [&](const std::string& l) { out += l + "\n"; return true; })) return {};
    return out;
}

// -------------------------------------------------------------- volume ---
std::atomic<float> volume { -1.0f };

float number_before_percent(const std::string& text)
{
    const std::size_t percent = text.find('%');
    if (percent == std::string::npos) return -1.0f;
    std::size_t start = percent;
    while (start > 0 && std::isdigit(static_cast<unsigned char>(text[start - 1]))) --start;
    if (start == percent) return -1.0f;
    return std::clamp(static_cast<float>(std::atoi(text.substr(start, percent - start).c_str())) / 100.0f, 0.0f, 1.0f);
}

void volume_loop()
{
    const auto refresh = [] { volume = number_before_percent(run({ "pactl", "get-sink-volume", "@DEFAULT_SINK@" })); };
    for (;;)
    {
        // PulseAudio et PipeWire : prévenus à chaque changement, sans attente.
        refresh();
        if (volume >= 0.0f)
        {
            read_program({ "pactl", "subscribe" }, [&](const std::string& l) {
                if (l.find(" on sink #") != std::string::npos || l.find(" on server") != std::string::npos) refresh();
                return true;
            });
        }
        // Sinon WirePlumber, puis ALSA.
        for (int i = 0; i < 40 && volume < 0.0f; ++i)
        {
            const std::string wp = run({ "wpctl", "get-volume", "@DEFAULT_AUDIO_SINK@" });
            const std::size_t colon = wp.find(':');
            if (colon != std::string::npos)
            {
                for (;;)
                {
                    const std::string now = run({ "wpctl", "get-volume", "@DEFAULT_AUDIO_SINK@" });
                    const std::size_t c = now.find(':');
                    if (c == std::string::npos) break;
                    // « Volume: 0.45 » : le point décimal ne dépend pas de la langue.
                    std::istringstream in(now.substr(c + 1));
                    in.imbue(std::locale::classic());
                    float v = 0.0f;
                    in >> v;
                    volume = std::clamp(v, 0.0f, 1.0f);
                    std::this_thread::sleep_for(std::chrono::milliseconds(300));
                }
            }
            const float alsa = number_before_percent(run({ "amixer", "get", "Master" }));
            if (alsa >= 0.0f)
            {
                for (;;)
                {
                    const float v = number_before_percent(run({ "amixer", "get", "Master" }));
                    if (v < 0.0f) break;
                    volume = v;
                    std::this_thread::sleep_for(std::chrono::milliseconds(300));
                }
            }
            std::this_thread::sleep_for(std::chrono::seconds(3));
        }
        std::this_thread::sleep_for(std::chrono::seconds(2));
    }
}

// ------------------------------------------------------- notifications ---
std::mutex feedMutex;
std::deque<DesktopNotification> notifications;
struct Device { std::string name; int battery = -1; };
std::deque<Device> devices;

std::string strip_markup(const std::string& text)
{
    std::string out;
    for (std::size_t i = 0; i < text.size(); ++i)
    {
        if (text[i] == '<')
        {
            const std::size_t end = text.find('>', i);
            if (end != std::string::npos && end - i < 200) { i = end; continue; }
        }
        out += text[i] == '\n' || text[i] == '\t' ? ' ' : text[i];
    }
    const std::pair<const char*, const char*> entities[] = { { "&lt;", "<" }, { "&gt;", ">" }, { "&quot;", "\"" }, { "&apos;", "'" }, { "&#39;", "'" }, { "&amp;", "&" } };
    for (const auto& [from, to] : entities)
        for (std::size_t at = 0; (at = out.find(from, at)) != std::string::npos; at += std::strlen(to)) out.replace(at, std::strlen(from), to);
    return out;
}

std::string find_icon(std::string name)
{
    std::error_code ec;
    if (name.rfind("file://", 0) == 0) name = name.substr(7);
    if (name.empty()) return {};
    if (name[0] == '/') return fs::exists(name, ec) ? name : std::string();
    if (name.find('/') != std::string::npos) return {};
    std::vector<std::string> roots { env("HOME") + "/.local/share/icons/hicolor", "/usr/share/icons/hicolor",
        "/var/lib/flatpak/exports/share/icons/hicolor", env("HOME") + "/.local/share/flatpak/exports/share/icons/hicolor" };
    for (const std::string& root : roots)
        for (const char* size : { "128x128", "96x96", "64x64", "48x48", "256x256", "scalable" })
            for (const char* ext : { ".png", ".svg" })
            {
                const std::string path = root + "/" + size + "/apps/" + name + ext;
                if (fs::exists(path, ec)) return path;
            }
    for (const char* ext : { ".png", ".svg" })
        if (fs::exists("/usr/share/pixmaps/" + name + ext, ec)) return "/usr/share/pixmaps/" + name + ext;
    return {};
}

// Appel Notify vu par dbus-monitor : app, id remplacé, icône, titre, message.
void parse_notification(const std::string& block)
{
    std::vector<std::string> values;
    std::size_t at = 0;
    while (values.size() < 5 && at < block.size())
    {
        if (block.compare(at, 11, "   string \"") == 0)
        {
            at += 11;
            // Fin de la chaîne : guillemet suivi d'une nouvelle valeur.
            std::size_t end = at;
            for (;;)
            {
                end = block.find("\"\n   ", end);
                if (end == std::string::npos) { end = block.rfind('"'); break; }
                const std::string next = block.substr(end + 5, 6);
                if (next == "string" || next == "uint32" || next == "array ") break;
                ++end;
            }
            if (end == std::string::npos || end < at) return;
            values.push_back(block.substr(at, end - at));
            at = block.find('\n', end);
        }
        else if (block.compare(at, 10, "   uint32 ") == 0) { values.push_back({}); at = block.find('\n', at); }
        else at = block.find('\n', at);
        if (at == std::string::npos) break;
        ++at;
    }
    if (values.size() < 5 || values[0] == "NookUI" || values[3].empty()) return;
    DesktopNotification n { values[0], strip_markup(values[3]), strip_markup(values[4]), find_icon(values[2]) };
    if (n.icon.empty())
    {
        std::string lower = values[0];
        for (char& c : lower) c = c == ' ' ? '-' : static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
        n.icon = find_icon(lower);
    }
    static std::string lastKey;
    static double lastTime = 0.0;
    const std::string key = n.app + n.title + n.body;
    if (key == lastKey && seconds() - lastTime < 1.0) return; // vu deux fois sur le bus
    lastKey = key;
    lastTime = seconds();
    std::lock_guard lock(feedMutex);
    if (notifications.size() < 8) notifications.push_back(std::move(n));
}

void notification_loop()
{
    std::string block;
    bool collecting = false;
    read_program({ "dbus-monitor", "--session", "interface='org.freedesktop.Notifications',member='Notify'" }, [&](const std::string& l) {
        if (l.rfind("method call ", 0) == 0) { collecting = l.find("member=Notify") != std::string::npos; block.clear(); return true; }
        if (!collecting) return true;
        block += l + "\n";
        if (l == "   array [") { parse_notification(block); collecting = false; }
        return true;
    });
}

// ----------------------------------------------------------- Bluetooth ---
std::string bluez_property(const std::string& path, const std::string& interface, const std::string& name)
{
    std::string out = run({ "dbus-send", "--system", "--print-reply=literal", "--dest=org.bluez", path,
        "org.freedesktop.DBus.Properties.Get", "string:" + interface, "string:" + name });
    const std::size_t at = out.find("variant");
    if (at == std::string::npos) return {};
    out = out.substr(at + 7);
    while (!out.empty() && std::isspace(static_cast<unsigned char>(out.front()))) out.erase(out.begin());
    while (!out.empty() && std::isspace(static_cast<unsigned char>(out.back()))) out.pop_back();
    return out;
}

void bluetooth_loop()
{
    std::string path;
    bool wantValue = false;
    read_program({ "dbus-monitor", "--system",
        "type='signal',interface='org.freedesktop.DBus.Properties',member='PropertiesChanged',arg0='org.bluez.Device1'" },
        [&](const std::string& l) {
            if (l.rfind("signal ", 0) == 0)
            {
                const std::size_t at = l.find("path=");
                path = at == std::string::npos ? std::string() : l.substr(at + 5, l.find(';', at) - at - 5);
                wantValue = false;
            }
            else if (l.find("string \"Connected\"") != std::string::npos) wantValue = true;
            else if (wantValue && l.find("variant") != std::string::npos)
            {
                wantValue = false;
                if (l.find("boolean true") != std::string::npos && !path.empty())
                {
                    std::thread([path] {
                        std::this_thread::sleep_for(std::chrono::milliseconds(1200)); // la batterie arrive un peu après
                        Device device;
                        device.name = bluez_property(path, "org.bluez.Device1", "Alias");
                        std::string battery = bluez_property(path, "org.bluez.Battery1", "Percentage");
                        const std::size_t digit = battery.find_last_of(' ');
                        if (digit != std::string::npos) battery = battery.substr(digit + 1);
                        if (!battery.empty() && std::isdigit(static_cast<unsigned char>(battery[0]))) device.battery = std::atoi(battery.c_str());
                        if (device.name.empty()) return;
                        std::lock_guard lock(feedMutex);
                        devices.push_back(std::move(device));
                    }).detach();
                }
            }
            return true;
        });
}

// --------------------------------------------------------- fond d'écran ---
// Sert quand le contenu réel est illisible (Wayland) ou que le bureau n'est
// pas une fenêtre (GNOME, Cinnamon).
std::mutex wallpaperMutex;
std::string wallpaperPath;
std::atomic<int> wallpaperSerial { 0 };

std::string unquote(std::string s)
{
    while (!s.empty() && (std::isspace(static_cast<unsigned char>(s.back())) || s.back() == '\'' || s.back() == '"')) s.pop_back();
    while (!s.empty() && (std::isspace(static_cast<unsigned char>(s.front())) || s.front() == '\'' || s.front() == '"')) s.erase(s.begin());
    return s;
}

std::string from_uri(std::string s)
{
    s = unquote(s);
    if (s.rfind("file://", 0) == 0) s = s.substr(7);
    std::string out;
    for (std::size_t i = 0; i < s.size(); ++i)
    {
        if (s[i] == '%' && i + 2 < s.size() && std::isxdigit(static_cast<unsigned char>(s[i + 1])) && std::isxdigit(static_cast<unsigned char>(s[i + 2])))
        {
            out += static_cast<char>(std::strtol(s.substr(i + 1, 2).c_str(), nullptr, 16));
            i += 2;
        }
        else out += s[i];
    }
    return out;
}

std::string find_wallpaper()
{
    std::error_code ec;
    const std::string desktop = env("XDG_CURRENT_DESKTOP");
    std::string path;
    if (contains(desktop, "kde"))
    {
        std::ifstream in(env("HOME") + "/.config/plasma-org.kde.plasma.desktop-appletsrc");
        for (std::string l; std::getline(in, l);) if (l.rfind("Image=", 0) == 0) path = from_uri(l.substr(6));
        if (path.empty())
            for (const char* fallback : { "/usr/share/wallpapers/Next" }) if (fs::is_directory(fallback, ec)) path = fallback;
        if (fs::is_directory(path, ec))
        {
            std::string best;
            std::uintmax_t size = 0;
            for (const auto& e : fs::directory_iterator(path + "/contents/images", ec))
                if (e.is_regular_file(ec) && e.file_size(ec) > size) { size = e.file_size(ec); best = e.path().string(); }
            path = best;
        }
    }
    else if (contains(desktop, "cinnamon")) path = from_uri(run({ "gsettings", "get", "org.cinnamon.desktop.background", "picture-uri" }));
    else if (contains(desktop, "mate")) path = from_uri(run({ "gsettings", "get", "org.mate.background", "picture-filename" }));
    else if (contains(desktop, "gnome") || contains(desktop, "unity") || contains(desktop, "budgie") || contains(desktop, "pantheon"))
    {
        const bool dark = run({ "gsettings", "get", "org.gnome.desktop.interface", "color-scheme" }).find("dark") != std::string::npos;
        if (dark) path = from_uri(run({ "gsettings", "get", "org.gnome.desktop.background", "picture-uri-dark" }));
        if (path.empty()) path = from_uri(run({ "gsettings", "get", "org.gnome.desktop.background", "picture-uri" }));
    }
    else
    {
        // swaybg (Sway, Hyprland, labwc...) : l'image est sur sa ligne de commande.
        for (const auto& e : fs::directory_iterator("/proc", ec))
        {
            std::ifstream comm(e.path() / "comm");
            std::string name;
            if (!std::getline(comm, name) || name != "swaybg") continue;
            std::ifstream in(e.path() / "cmdline", std::ios::binary);
            std::string arg, previous;
            while (std::getline(in, arg, '\0'))
            {
                if (previous == "-i" || previous == "--image") path = arg;
                previous = arg;
            }
        }
        if (path.empty())
        {
            std::ifstream in(env("HOME") + "/.config/hypr/hyprpaper.conf");
            for (std::string l; std::getline(in, l);)
            {
                const std::size_t slash = l.find('/'), comma = l.find(',');
                if (l.rfind("wallpaper", 0) == 0 && comma != std::string::npos) path = unquote(l.substr(comma + 1));
                else if (l.rfind("preload", 0) == 0 && path.empty() && slash != std::string::npos) path = unquote(l.substr(slash));
            }
            if (path.rfind("~/", 0) == 0) path = env("HOME") + path.substr(1);
        }
    }
    if (path.size() > 4 && path.compare(path.size() - 4, 4, ".xml") == 0)
    {
        // Diaporama GNOME : première image.
        std::ifstream in(path);
        std::string xml((std::istreambuf_iterator<char>(in)), {});
        const std::size_t file = xml.find("<file>");
        path = file == std::string::npos ? std::string() : xml.substr(file + 6, xml.find('<', file + 6) - file - 6);
    }
    return fs::exists(path, ec) ? path : std::string();
}

void wallpaper_loop()
{
    for (;;)
    {
        const std::string found = find_wallpaper();
        {
            std::lock_guard lock(wallpaperMutex);
            if (found != wallpaperPath) { wallpaperPath = found; ++wallpaperSerial; }
        }
        std::this_thread::sleep_for(std::chrono::seconds(20));
    }
}

// Décodage par la bibliothèque d'images du système (GTK) : elle lit les mêmes
// formats que le bureau (JPEG, PNG, WebP, JPEG XL, SVG...).
struct Pixbuf
{
    void* (*load)(const char*, int, int, int, void**) = nullptr;
    int (*width)(const void*) = nullptr;
    int (*height)(const void*) = nullptr;
    int (*stride)(const void*) = nullptr;
    int (*channels)(const void*) = nullptr;
    unsigned char* (*pixels)(const void*) = nullptr;
    void (*unref)(void*) = nullptr;
    bool ok = false;
    Pixbuf()
    {
        void* lib = dlopen("libgdk_pixbuf-2.0.so.0", RTLD_NOW);
        void* gobject = dlopen("libgobject-2.0.so.0", RTLD_NOW);
        if (!lib || !gobject) return;
        load = reinterpret_cast<decltype(load)>(dlsym(lib, "gdk_pixbuf_new_from_file_at_scale"));
        width = reinterpret_cast<decltype(width)>(dlsym(lib, "gdk_pixbuf_get_width"));
        height = reinterpret_cast<decltype(height)>(dlsym(lib, "gdk_pixbuf_get_height"));
        stride = reinterpret_cast<decltype(stride)>(dlsym(lib, "gdk_pixbuf_get_rowstride"));
        channels = reinterpret_cast<decltype(channels)>(dlsym(lib, "gdk_pixbuf_get_n_channels"));
        pixels = reinterpret_cast<decltype(pixels)>(dlsym(lib, "gdk_pixbuf_get_pixels"));
        unref = reinterpret_cast<decltype(unref)>(dlsym(gobject, "g_object_unref"));
        ok = load && width && height && stride && channels && pixels && unref;
    }
};

struct WallpaperCrop
{
    glm::ivec4 rect { 0 };
    int serial = -1;
    std::vector<std::uint32_t> pixels; // 0xFFRRGGBB, rect.z x rect.w
};
WallpaperCrop crop;

glm::ivec4 monitor_at(int x, int y)
{
    int count = 0;
    GLFWmonitor** list = glfwGetMonitors(&count);
    glm::ivec4 best { 0, 0, 1920, 1080 };
    for (int i = 0; i < count; ++i)
    {
        int mx = 0, my = 0;
        glfwGetMonitorPos(list[i], &mx, &my);
        const GLFWvidmode* mode = glfwGetVideoMode(list[i]);
        if (!mode) continue;
        if (i == 0 || (x >= mx && y >= my && x < mx + mode->width && y < my + mode->height)) best = { mx, my, mode->width, mode->height };
    }
    return best;
}

// Partie du fond d'écran (affiché « zoomé », le réglage habituel) sous rect.
const std::vector<std::uint32_t>& wallpaper_under(const glm::ivec4& rect)
{
    const int serial = wallpaperSerial;
    if (crop.serial == serial && crop.rect == rect) return crop.pixels;
    crop.serial = serial;
    crop.rect = rect;
    crop.pixels.assign(static_cast<std::size_t>(rect.z) * static_cast<std::size_t>(rect.w), 0xFF24262Bu);
    std::string path;
    {
        std::lock_guard lock(wallpaperMutex);
        path = wallpaperPath;
    }
    static Pixbuf gdk;
    if (path.empty() || !gdk.ok) return crop.pixels;
    const glm::ivec4 m = monitor_at(rect.x + rect.z / 2, rect.y + 1);
    void* image = gdk.load(path.c_str(), m.z, -1, 1, nullptr); // à la largeur de l'écran
    if (image && gdk.height(image) < m.w)
    {
        gdk.unref(image);
        image = gdk.load(path.c_str(), -1, m.w, 1, nullptr);
    }
    if (!image) return crop.pixels;
    const int w = gdk.width(image), h = gdk.height(image), stride = gdk.stride(image), n = gdk.channels(image);
    const unsigned char* px = gdk.pixels(image);
    const int dx = (w - m.z) / 2, dy = (h - m.w) / 2;
    for (int y = 0; y < rect.w; ++y)
        for (int x = 0; x < rect.z; ++x)
        {
            const int sx = std::clamp(rect.x + x - m.x + dx, 0, w - 1);
            const int sy = std::clamp(rect.y + y - m.y + dy, 0, h - 1);
            const unsigned char* p = px + sy * stride + sx * n;
            crop.pixels[static_cast<std::size_t>(y) * static_cast<std::size_t>(rect.z) + static_cast<std::size_t>(x)] =
                0xFF000000u | (static_cast<std::uint32_t>(p[0]) << 16) | (static_cast<std::uint32_t>(p[1]) << 8) | p[2];
        }
    gdk.unref(image);
    return crop.pixels;
}

// ------------------------------------------------ image sous la fenêtre ---
Pixmap canvas = 0;
Picture canvasPicture = 0;
glm::ivec2 canvasSize { 0 };

// Fenêtre directement sous la racine qui contient la nôtre (cadre du WM).
Window toplevel_of(Window window)
{
    for (;;)
    {
        Window root = 0, parent = 0, *children = nullptr;
        unsigned count = 0;
        if (!XQueryTree(dpy, window, &root, &parent, &children, &count)) return window;
        if (children) XFree(children);
        if (parent == root || parent == 0) return window;
        window = parent;
    }
}

bool render_below(const glm::ivec4& rect)
{
    const Window root = DefaultRootWindow(dpy);
    const int screen = DefaultScreen(dpy);
    XRenderPictFormat* format = XRenderFindVisualFormat(dpy, DefaultVisual(dpy, screen));
    if (!format) return false;
    if (canvasSize != glm::ivec2(rect.z, rect.w))
    {
        if (canvasPicture) XRenderFreePicture(dpy, canvasPicture);
        if (canvas) XFreePixmap(dpy, canvas);
        canvasSize = { rect.z, rect.w };
        canvas = XCreatePixmap(dpy, root, static_cast<unsigned>(rect.z), static_cast<unsigned>(rect.w), static_cast<unsigned>(DefaultDepth(dpy, screen)));
        canvasPicture = XRenderCreatePicture(dpy, canvas, format, 0, nullptr);
    }
    // 1. Le bureau : fond posé sur la racine, sinon l'image des réglages.
    std::vector<unsigned long> rootPixmap = property(root, "_XROOTPMAP_ID", XA_PIXMAP);
    if (rootPixmap.empty()) rootPixmap = property(root, "ESETROOT_PMAP_ID", XA_PIXMAP);
    GC gc = XCreateGC(dpy, canvas, 0, nullptr);
    bool haveRoot = false;
    if (!rootPixmap.empty() && rootPixmap[0])
    {
        Window r = 0;
        int gx = 0, gy = 0;
        unsigned gw = 0, gh = 0, border = 0, depth = 0;
        if (XGetGeometry(dpy, rootPixmap[0], &r, &gx, &gy, &gw, &gh, &border, &depth) && depth == static_cast<unsigned>(DefaultDepth(dpy, screen)) && gw > 1)
        {
            XSetTile(dpy, gc, rootPixmap[0]);
            XSetFillStyle(dpy, gc, FillTiled);
            XSetTSOrigin(dpy, gc, -rect.x, -rect.y);
            XFillRectangle(dpy, canvas, gc, 0, 0, static_cast<unsigned>(rect.z), static_cast<unsigned>(rect.w));
            haveRoot = true;
        }
    }
    if (!haveRoot)
    {
        std::vector<std::uint32_t> pixels = wallpaper_under(rect);
        XImage* image = XCreateImage(dpy, DefaultVisual(dpy, screen), static_cast<unsigned>(DefaultDepth(dpy, screen)), ZPixmap, 0,
            reinterpret_cast<char*>(pixels.data()), static_cast<unsigned>(rect.z), static_cast<unsigned>(rect.w), 32, 0);
        if (image)
        {
            if (image->bits_per_pixel == 32)
                XPutImage(dpy, canvas, gc, image, 0, 0, 0, 0, static_cast<unsigned>(rect.z), static_cast<unsigned>(rect.w));
            image->data = nullptr;
            XDestroyImage(image);
        }
    }
    XFreeGC(dpy, gc);
    // 2. Les fenêtres placées sous l'îlot, de la plus basse à la plus haute.
    Window r = 0, parent = 0, *children = nullptr;
    unsigned count = 0;
    if (!XQueryTree(dpy, root, &r, &parent, &children, &count)) return true;
    const Window own = toplevel_of(appXid);
    for (unsigned i = 0; i < count; ++i)
    {
        if (children[i] == own) break;
        XWindowAttributes a {};
        if (!XGetWindowAttributes(dpy, children[i], &a) || a.map_state != IsViewable || a.c_class != InputOutput) continue;
        const int x = a.x + a.border_width - rect.x, y = a.y + a.border_width - rect.y;
        if (x >= rect.z || y >= rect.w || x + a.width <= 0 || y + a.height <= 0) continue;
        XRenderPictFormat* f = XRenderFindVisualFormat(dpy, a.visual);
        if (!f) continue;
        XRenderPictureAttributes attributes {};
        attributes.subwindow_mode = IncludeInferiors;
        const Picture source = XRenderCreatePicture(dpy, children[i], f, CPSubwindowMode, &attributes);
        XRenderComposite(dpy, PictOpOver, source, None, canvasPicture, 0, 0, 0, 0, x, y,
            static_cast<unsigned>(a.width), static_cast<unsigned>(a.height));
        XRenderFreePicture(dpy, source);
    }
    if (children) XFree(children);
    return true;
}

// ------------------------------------------------------- presse-papiers ---
bool hasFixes = false;
int fixesEvent = 0;
bool clipboardReady = false;
std::string clipboardText;

void clipboard_answer(const XSelectionEvent& event)
{
    if (event.property == None) return;
    Atom type = 0;
    int format = 0;
    unsigned long count = 0, left = 0;
    unsigned char* data = nullptr;
    if (XGetWindowProperty(dpy, helper, event.property, 0, 4096, True, AnyPropertyType, &type, &format, &count, &left, &data) != Success || !data) return;
    if (event.target == atom("TARGETS") && format == 32)
    {
        const Atom* targets = reinterpret_cast<const Atom*>(data);
        const auto offers = [&](const char* name) { return std::find(targets, targets + count, atom(name)) != targets + count; };
        const char* wanted = nullptr;
        bool image = false;
        for (unsigned long i = 0; i < count; ++i)
        {
            if (char* name = XGetAtomName(dpy, targets[i])) { image = image || std::strncmp(name, "image/", 6) == 0; XFree(name); }
        }
        if (offers("x-kde-passwordManagerHint")) {} // mot de passe : jamais affiché
        else if (offers("text/uri-list")) wanted = "text/uri-list";
        else if (offers("UTF8_STRING")) wanted = "UTF8_STRING";
        else if (image) { clipboardText = "\x01image"; clipboardReady = true; }
        if (wanted) XConvertSelection(dpy, atom("CLIPBOARD"), atom(wanted), atom("NOOKUI_CLIP"), helper, CurrentTime);
    }
    else if (format == 8)
    {
        std::string text(reinterpret_cast<const char*>(data), count);
        if (event.target == atom("text/uri-list"))
        {
            std::istringstream in(text);
            std::string first;
            int files = 0;
            for (std::string l; std::getline(in, l);)
            {
                while (!l.empty() && l.back() == '\r') l.pop_back();
                if (l.empty() || l[0] == '#') continue;
                if (files++ == 0) first = l.rfind("file://", 0) == 0 ? fs::path(from_uri(l)).filename().string() : l;
            }
            text = first + (files > 1 ? " +" + std::to_string(files - 1) : "");
        }
        for (char& c : text) if (c == '\n' || c == '\r' || c == '\t') c = ' ';
        if (text.size() > 160)
        {
            std::size_t cut = 160;
            while (cut > 0 && (static_cast<unsigned char>(text[cut]) & 0xC0) == 0x80) --cut;
            text.resize(cut);
        }
        if (text.find_first_not_of(' ') != std::string::npos) { clipboardText = text; clipboardReady = true; }
    }
    XFree(data);
}

// ------------------------------------------------ glisser vers l'extérieur ---
struct Drag
{
    DragState state = DragState::eNone;
    bool text = false;
    std::string payload;
    Window target = 0, proxy = 0;
    int version = 0;
    bool accepted = false, awaitingStatus = false, moved = false, released = false, dropped = false;
    int x = 0, y = 0, startX = 0, startY = 0, windowX = 0, windowY = 0;
    bool aside = false; // fenêtre écartée pendant le glissement
    Time time = CurrentTime;
    double lastMove = 0.0, deadline = 0.0, statusSince = 0.0;
};
Drag drag;

void drag_message(const char* type, long l1, long l2 = 0, long l3 = 0, long l4 = 0)
{
    XEvent event {};
    event.xclient.type = ClientMessage;
    event.xclient.window = drag.target;
    event.xclient.message_type = atom(type);
    event.xclient.format = 32;
    event.xclient.data.l[0] = static_cast<long>(helper);
    event.xclient.data.l[1] = l1;
    event.xclient.data.l[2] = l2;
    event.xclient.data.l[3] = l3;
    event.xclient.data.l[4] = l4;
    XSendEvent(dpy, drag.proxy, False, NoEventMask, &event);
}

// Fenêtre sous le curseur qui accepte le glisser-déposer.
Window drag_target_at(int x, int y, Window& proxy, int& version)
{
    const Window root = DefaultRootWindow(dpy);
    Window window = root;
    for (int depth = 0; depth < 32; ++depth)
    {
        Window child = 0;
        int cx = 0, cy = 0;
        if (!XTranslateCoordinates(dpy, root, window, x, y, &cx, &cy, &child) || child == 0) return 0;
        window = child;
        proxy = window;
        const std::vector<unsigned long> via = property(window, "XdndProxy", XA_WINDOW);
        if (!via.empty() && via[0]) proxy = via[0];
        const std::vector<unsigned long> aware = property(proxy, "XdndAware", XA_ATOM);
        if (!aware.empty())
        {
            version = std::min(5, static_cast<int>(aware[0]));
            return window;
        }
    }
    return 0;
}

void drag_move()
{
    Window proxy = 0;
    int version = 0;
    Window target = drag_target_at(drag.x, drag.y, proxy, version);
    if (target == appXid) target = 0; // revenir sur l'îlot = annuler
    if (target != drag.target)
    {
        if (drag.target) drag_message("XdndLeave", 0);
        drag.target = target;
        drag.proxy = proxy;
        drag.version = version;
        drag.accepted = false;
        drag.awaitingStatus = false;
        if (target)
        {
            const char* types[3] = { drag.text ? "UTF8_STRING" : "text/uri-list", drag.text ? "text/plain;charset=utf-8" : nullptr, drag.text ? "text/plain" : nullptr };
            drag_message("XdndEnter", static_cast<long>(version) << 24, static_cast<long>(atom(types[0])),
                types[1] ? static_cast<long>(atom(types[1])) : 0, types[2] ? static_cast<long>(atom(types[2])) : 0);
        }
    }
    if (drag.target && !drag.awaitingStatus)
    {
        drag_message("XdndPosition", 0, (static_cast<long>(drag.x) << 16) | drag.y, static_cast<long>(drag.time), static_cast<long>(atom("XdndActionCopy")));
        drag.awaitingStatus = true;
        drag.statusSince = seconds();
        drag.moved = false;
    }
}

void drag_finish(DragState state)
{
    XUngrabPointer(dpy, CurrentTime);
    if (drag.aside) XMoveWindow(dpy, appXid, drag.windowX, drag.windowY);
    drag.state = state;
}

void answer_selection(const XSelectionRequestEvent& request)
{
    XEvent reply {};
    reply.xselection.type = SelectionNotify;
    reply.xselection.requestor = request.requestor;
    reply.xselection.selection = request.selection;
    reply.xselection.target = request.target;
    reply.xselection.time = request.time;
    reply.xselection.property = None;
    const Atom where = request.property ? request.property : request.target;
    const std::vector<Atom> offered = drag.text ?
        std::vector<Atom> { atom("UTF8_STRING"), atom("text/plain;charset=utf-8"), atom("text/plain"), XA_STRING } :
        std::vector<Atom> { atom("text/uri-list") };
    if (request.target == atom("TARGETS"))
    {
        std::vector<Atom> all = offered;
        all.push_back(atom("TARGETS"));
        XChangeProperty(dpy, request.requestor, where, XA_ATOM, 32, PropModeReplace, reinterpret_cast<const unsigned char*>(all.data()), static_cast<int>(all.size()));
        reply.xselection.property = where;
    }
    else if (std::find(offered.begin(), offered.end(), request.target) != offered.end())
    {
        const std::size_t limit = static_cast<std::size_t>(XMaxRequestSize(dpy)) * 4u - 256u;
        XChangeProperty(dpy, request.requestor, where, request.target, 8, PropModeReplace,
            reinterpret_cast<const unsigned char*>(drag.payload.data()), static_cast<int>(std::min(drag.payload.size(), limit)));
        reply.xselection.property = where;
    }
    XSendEvent(dpy, request.requestor, False, NoEventMask, &reply);
}

void pump_events()
{
    while (dpy && XPending(dpy))
    {
        XEvent event;
        XNextEvent(dpy, &event);
        if (hasFixes && event.type == fixesEvent + XFixesSelectionNotify)
        {
            const auto& change = reinterpret_cast<const XFixesSelectionNotifyEvent&>(event);
            if (change.owner && change.selection == atom("CLIPBOARD"))
                XConvertSelection(dpy, atom("CLIPBOARD"), atom("TARGETS"), atom("NOOKUI_CLIP"), helper, CurrentTime);
            continue;
        }
        switch (event.type)
        {
        case SelectionNotify: clipboard_answer(event.xselection); break;
        case SelectionRequest: answer_selection(event.xselectionrequest); break;
        case MotionNotify:
            drag.x = event.xmotion.x_root;
            drag.y = event.xmotion.y_root;
            drag.time = event.xmotion.time;
            drag.moved = true;
            break;
        case ButtonRelease:
            if (event.xbutton.button == Button1 && drag.state == DragState::eRunning && !drag.released)
            {
                drag.x = event.xbutton.x_root;
                drag.y = event.xbutton.y_root;
                drag.time = event.xbutton.time;
                drag.moved = drag.released = true;
                drag.deadline = seconds() + 0.6;
                XUngrabPointer(dpy, CurrentTime);
            }
            break;
        case ClientMessage:
            if (drag.state != DragState::eRunning || static_cast<Window>(event.xclient.data.l[0]) != drag.target) break;
            if (event.xclient.message_type == atom("XdndStatus"))
            {
                drag.accepted = (event.xclient.data.l[1] & 1) != 0;
                drag.awaitingStatus = false;
            }
            else if (event.xclient.message_type == atom("XdndFinished") && drag.dropped)
                drag_finish(drag.version < 5 || (event.xclient.data.l[1] & 1) ? DragState::eDropped : DragState::eCancelled);
            break;
        default: break;
        }
    }
}

// Bureaux sans vraies fenêtres flottantes par défaut (mosaïque) : l'îlot se
// place lui-même, comme une infobulle.
bool tiling_desktop()
{
    if (!env("NOOKUI_OVERRIDE").empty()) return true;
    std::string name = env("XDG_CURRENT_DESKTOP") + " " + env("DESKTOP_SESSION");
    const std::vector<unsigned long> check = property(DefaultRootWindow(dpy), "_NET_SUPPORTING_WM_CHECK", XA_WINDOW);
    if (!check.empty())
    {
        Atom type = 0;
        int format = 0;
        unsigned long count = 0, left = 0;
        unsigned char* data = nullptr;
        if (XGetWindowProperty(dpy, check[0], atom("_NET_WM_NAME"), 0, 64, False, AnyPropertyType, &type, &format, &count, &left, &data) == Success && data)
        {
            name += " " + std::string(reinterpret_cast<const char*>(data));
            XFree(data);
        }
    }
    for (const char* wm : { "sway", "hyprland", "i3", "bspwm", "awesome", "dwm", "xmonad", "qtile", "river", "niri", "wlroots", "herbstluft", "leftwm", "spectrwm" })
        if (contains(name, wm)) return true;
    return false;
}
} // namespace

bool desktop_wayland()
{
    static const bool value = !env("WAYLAND_DISPLAY").empty() || env("XDG_SESSION_TYPE") == "wayland";
    return value;
}

bool desktop_kwin()
{
    static const bool value = contains(env("XDG_CURRENT_DESKTOP"), "kde");
    return value;
}

fs::path desktop_cache_dir()
{
    const std::string base = env("XDG_CACHE_HOME");
    const fs::path path = (base.empty() ? fs::path(env("HOME")) / ".cache" : fs::path(base)) / "NookUI";
    std::error_code ec;
    fs::create_directories(path / "logs", ec);
    return path;
}

void desktop_prepare()
{
    signal(SIGPIPE, SIG_IGN);
    // Une seule île à la fois : la nouvelle remplace l'ancienne.
    const std::string runtime = env("XDG_RUNTIME_DIR");
    const std::string lockPath = (runtime.empty() ? desktop_cache_dir().string() : runtime) + "/nookui.lock";
    const int lock = open(lockPath.c_str(), O_RDWR | O_CREAT | O_CLOEXEC, 0600);
    if (lock >= 0)
    {
        for (int i = 0; i < 50 && flock(lock, LOCK_EX | LOCK_NB) != 0; ++i)
        {
            char buffer[32] {};
            if (pread(lock, buffer, sizeof(buffer) - 1, 0) > 0)
            {
                const pid_t other = std::atoi(buffer);
                std::ifstream comm("/proc/" + std::to_string(other) + "/comm");
                std::string name;
                if (other > 1 && other != getpid() && std::getline(comm, name) && name.rfind("NookUI", 0) == 0) kill(other, i < 30 ? SIGTERM : SIGKILL);
            }
            std::this_thread::sleep_for(std::chrono::milliseconds(100));
        }
        const std::string pid = std::to_string(getpid()) + "\n";
        if (ftruncate(lock, 0) != 0 || pwrite(lock, pid.data(), pid.size(), 0) < 0) {}
    }

    if (env("DISPLAY").empty() || !env("NOOKUI_WAYLAND").empty()) return; // Wayland pur
    dpy = XOpenDisplay(nullptr);
    if (!dpy) return;
    previousHandler = XSetErrorHandler(on_x_error);
    glfwInitHint(GLFW_PLATFORM, GLFW_PLATFORM_X11);
    XSetWindowAttributes attributes {};
    attributes.override_redirect = True;
    helper = XCreateWindow(dpy, DefaultRootWindow(dpy), -10, -10, 1, 1, 0, 0, InputOnly, CopyFromParent, CWOverrideRedirect, &attributes);
    XMapWindow(dpy, helper);
    int error = 0;
    hasFixes = XFixesQueryExtension(dpy, &fixesEvent, &error);
    if (hasFixes) XFixesSelectSelectionInput(dpy, helper, atom("CLIPBOARD"), XFixesSetSelectionOwnerNotifyMask);
    // Wayland : hors du gestionnaire de fenêtres, l'îlot reste au-dessus de tout,
    // sur tous les espaces de travail, et peut s'écarter pendant un glissement.
    overrideRedirect = desktop_wayland() || tiling_desktop();
    XFlush(dpy);
}

void desktop_attach(GLFWwindow* window)
{
    appWindow = window;
    if (dpy && glfwGetPlatform() == GLFW_PLATFORM_X11)
    {
        appXid = glfwGetX11Window(window);
        if (overrideRedirect)
        {
            XSetWindowAttributes attributes {};
            attributes.override_redirect = True;
            XUnmapWindow(dpy, appXid);
            XChangeWindowAttributes(dpy, appXid, CWOverrideRedirect, &attributes);
            XMapRaised(dpy, appXid);
            XSync(dpy, False);
        }
        else
        {
            // Présent sur tous les espaces de travail.
            const auto ask = [](const char* type, long l0, long l1, long l3) {
                XEvent event {};
                event.xclient.type = ClientMessage;
                event.xclient.window = appXid;
                event.xclient.message_type = atom(type);
                event.xclient.format = 32;
                event.xclient.data.l[0] = l0;
                event.xclient.data.l[1] = l1;
                event.xclient.data.l[3] = l3;
                XSendEvent(dpy, DefaultRootWindow(dpy), False, SubstructureRedirectMask | SubstructureNotifyMask, &event);
            };
            ask("_NET_WM_STATE", 1, static_cast<long>(atom("_NET_WM_STATE_STICKY")), 2);
            ask("_NET_WM_DESKTOP", static_cast<long>(0xFFFFFFFFu), 2, 0);
            XFlush(dpy);
        }
    }
    std::thread(volume_loop).detach();
    std::thread(bluetooth_loop).detach();
    // Sans bus de session, ces programmes en lanceraient un pour rien.
    std::error_code ec;
    if (!env("DBUS_SESSION_BUS_ADDRESS").empty() || fs::exists(env("XDG_RUNTIME_DIR") + "/bus", ec))
    {
        std::thread(notification_loop).detach();
        std::thread(wallpaper_loop).detach();
    }
}

bool desktop_dragging() { return drag.state == DragState::eRunning; }

bool desktop_attached() { return dpy && appXid; }

void desktop_update() { pump_events(); }

bool desktop_input_region(const std::vector<glm::ivec4>& rects)
{
    if (!dpy || !appXid) return false;
    if (drag.state == DragState::eRunning) return true; // ne pas perturber le glissement
    static std::vector<glm::ivec4> last;
    static double lastTime = 0.0;
    // Réappliquée de temps en temps : le moteur peut la remettre à zéro.
    if (rects == last && seconds() - lastTime < 1.0) return true;
    last = rects;
    lastTime = seconds();
    if (rects.empty())
    {
        XShapeCombineMask(dpy, appXid, ShapeInput, 0, 0, None, ShapeSet);
        XFlush(dpy);
        return true;
    }
    std::vector<XRectangle> list;
    for (const glm::ivec4& r : rects)
        if (r.z > 0 && r.w > 0)
            list.push_back({ static_cast<short>(r.x), static_cast<short>(r.y), static_cast<unsigned short>(r.z), static_cast<unsigned short>(r.w) });
    XShapeCombineRectangles(dpy, appXid, ShapeInput, 0, 0, list.data(), static_cast<int>(list.size()), ShapeSet, Unsorted);
    XFlush(dpy);
    return true;
}

void desktop_raise()
{
    if (!dpy || !appXid) return;
    XRaiseWindow(dpy, appXid);
    XFlush(dpy);
}

bool desktop_pointer_known()
{
    // Sous Wayland, le serveur X ne voit la souris que sur ses fenêtres.
    if (!appXid || !desktop_wayland()) return true;
    return glfwGetWindowAttrib(appWindow, GLFW_HOVERED) == GLFW_TRUE;
}

bool desktop_capture_below(const glm::ivec4& rect, int outW, int outH, std::vector<unsigned char>& rgba, bool& changed)
{
    if (rect.z <= 0 || rect.w <= 0 || outW <= 0 || outH <= 0) return false;
    std::vector<std::uint32_t> pixels;
    if (!dpy || !appXid || desktop_wayland()) pixels = wallpaper_under(rect);
    else
    {
        if (!render_below(rect)) return false;
        XImage* image = XGetImage(dpy, canvas, 0, 0, static_cast<unsigned>(rect.z), static_cast<unsigned>(rect.w), AllPlanes, ZPixmap);
        if (!image) return false;
        pixels.resize(static_cast<std::size_t>(rect.z) * static_cast<std::size_t>(rect.w));
        for (int y = 0; y < rect.w; ++y)
        {
            std::uint32_t* out = pixels.data() + static_cast<std::size_t>(y) * static_cast<std::size_t>(rect.z);
            if (image->bits_per_pixel == 32) std::memcpy(out, image->data + y * image->bytes_per_line, static_cast<std::size_t>(rect.z) * 4u);
            else for (int x = 0; x < rect.z; ++x) out[x] = static_cast<std::uint32_t>(XGetPixel(image, x, y));
        }
        XDestroyImage(image);
    }
    static std::vector<std::uint32_t> previous;
    static glm::ivec2 previousSize { 0 };
    changed = pixels != previous || previousSize != glm::ivec2(outW, outH);
    if (!changed) return true;
    rgba.resize(static_cast<std::size_t>(outW) * static_cast<std::size_t>(outH) * 4u);
    for (int y = 0; y < outH; ++y)
    {
        const std::uint32_t* row = pixels.data() + static_cast<std::size_t>(y * rect.w / outH) * static_cast<std::size_t>(rect.z);
        unsigned char* out = rgba.data() + static_cast<std::size_t>(y) * static_cast<std::size_t>(outW) * 4u;
        for (int x = 0; x < outW; ++x)
        {
            const std::uint32_t p = row[outW == rect.z ? x : x * rect.z / outW];
            out[x * 4 + 0] = static_cast<unsigned char>(p >> 16);
            out[x * 4 + 1] = static_cast<unsigned char>(p >> 8);
            out[x * 4 + 2] = static_cast<unsigned char>(p);
            out[x * 4 + 3] = 255u;
        }
    }
    previous = std::move(pixels);
    previousSize = { outW, outH };
    return true;
}

bool desktop_fullscreen(const glm::ivec4& monitor)
{
    if (!dpy) return false;
    const std::vector<unsigned long> active = property(DefaultRootWindow(dpy), "_NET_ACTIVE_WINDOW", XA_WINDOW);
    if (active.empty() || !active[0] || active[0] == appXid) return false;
    const std::vector<unsigned long> states = property(active[0], "_NET_WM_STATE", XA_ATOM);
    if (std::find(states.begin(), states.end(), atom("_NET_WM_STATE_FULLSCREEN")) == states.end()) return false;
    int x = 0, y = 0;
    Window child = 0;
    if (!XTranslateCoordinates(dpy, active[0], DefaultRootWindow(dpy), 0, 0, &x, &y, &child)) return false;
    return x >= monitor.x - 2 && y >= monitor.y - 2 && x < monitor.z - 2 && y < monitor.w - 2;
}

bool desktop_drag_begin(bool text, const std::string& value)
{
    if (!dpy || !appXid || drag.state == DragState::eRunning) return false;
    drag = {};
    drag.text = text;
    if (text) drag.payload = value;
    else
    {
        drag.payload = "file://";
        for (unsigned char c : value)
        {
            if (std::isalnum(c) || std::strchr("/-_.~", c)) drag.payload += static_cast<char>(c);
            else { char hex[4]; std::snprintf(hex, sizeof(hex), "%%%02X", c); drag.payload += hex; }
        }
        drag.payload += "\r\n";
    }
    // Sous Wayland, le bureau suit le glissement tout seul et perdrait le
    // relâchement si on changeait de main : la fenêtre garde la souris.
    if (!desktop_wayland())
    {
        // La souris appartient encore à la fenêtre de l'îlot (bouton enfoncé) :
        // elle la rend, et reçoit un relâchement pour ne pas rester « appuyée ».
        Display* window = glfwGetX11Display();
        XEvent release {};
        release.xbutton.type = ButtonRelease;
        release.xbutton.display = window;
        release.xbutton.window = appXid;
        release.xbutton.root = DefaultRootWindow(window);
        release.xbutton.button = Button1;
        release.xbutton.state = Button1Mask;
        release.xbutton.x = release.xbutton.y = -100;
        release.xbutton.same_screen = True;
        XSendEvent(window, appXid, False, NoEventMask, &release);
        XUngrabPointer(window, CurrentTime);
        XSync(window, False);
        static Cursor cursor = XCreateFontCursor(dpy, XC_fleur);
        int result = GrabNotViewable;
        for (int i = 0; i < 20 && result != GrabSuccess; ++i)
        {
            result = XGrabPointer(dpy, helper, False, ButtonReleaseMask | PointerMotionMask, GrabModeAsync, GrabModeAsync, None, cursor, CurrentTime);
            if (result != GrabSuccess) std::this_thread::sleep_for(std::chrono::milliseconds(5));
        }
        if (result != GrabSuccess) return false;
    }
    XSetSelectionOwner(dpy, atom("XdndSelection"), helper, CurrentTime);
    Window root = 0, child = 0;
    int wx = 0, wy = 0;
    unsigned mask = 0;
    XQueryPointer(dpy, DefaultRootWindow(dpy), &root, &child, &drag.x, &drag.y, &wx, &wy, &mask);
    drag.startX = drag.x;
    drag.startY = drag.y;
    drag.state = DragState::eRunning;
    drag.moved = true;
    if (!(mask & Button1Mask)) { drag_finish(DragState::eCancelled); } // déjà relâché
    XFlush(dpy);
    return true;
}

DragState desktop_drag_update()
{
    if (drag.state == DragState::eNone) return DragState::eNone;
    pump_events();
    if (drag.state == DragState::eRunning)
    {
        const double now = seconds();
        // Position et bouton relus aussi directement : sous Wayland, le bureau
        // ne transmet pas toujours les mouvements pendant un glissement.
        if (!drag.released)
        {
            Window root = 0, child = 0;
            int x = 0, y = 0, wx = 0, wy = 0;
            unsigned mask = 0;
            XQueryPointer(dpy, DefaultRootWindow(dpy), &root, &child, &x, &y, &wx, &wy, &mask);
            if (x != drag.x || y != drag.y) { drag.x = x; drag.y = y; drag.moved = true; }
            // La fenêtre (transparente) dépasse largement l'îlot et cacherait la
            // cible au bureau Wayland : elle s'écarte dès que la souris en sort.
            if (desktop_wayland() && !drag.aside && std::hypot(x - drag.startX, y - drag.startY) > 90.0)
            {
                drag.aside = true;
                glfwGetWindowPos(appWindow, &drag.windowX, &drag.windowY);
                XMoveWindow(dpy, appXid, drag.windowX, -3000);
            }
            if (!(mask & Button1Mask))
            {
                drag.moved = drag.released = true;
                drag.deadline = now + 0.6;
                XUngrabPointer(dpy, CurrentTime);
            }
        }
        // Relâchement jamais reçu (cible sous une autre fenêtre) : on abandonne.
        if (drag.moved) drag.lastMove = now;
        else if (!drag.dropped && !drag.released && now - drag.lastMove > 15.0) drag_finish(DragState::eCancelled);
        if (drag.awaitingStatus && now - drag.statusSince > 0.4) drag.awaitingStatus = false; // cible muette
        if (!drag.dropped && (drag.moved || (drag.target && now - drag.statusSince > 0.25))) drag_move();
        if (drag.released && !drag.dropped && !drag.moved)
        {
            if (!drag.target) drag_finish(DragState::eCancelled);
            else if (!drag.awaitingStatus && drag.accepted)
            {
                drag_message("XdndDrop", 0, static_cast<long>(drag.time));
                drag.dropped = true;
                drag.deadline = now + 3.0;
            }
            else if (now > drag.deadline || !drag.awaitingStatus)
            {
                drag_message("XdndLeave", 0);
                drag_finish(DragState::eCancelled);
            }
        }
        // Certaines applications oublient de confirmer : on garde l'élément.
        if (drag.dropped && drag.state == DragState::eRunning && now > drag.deadline) drag_finish(DragState::eCancelled);
        XFlush(dpy);
    }
    const DragState state = drag.state;
    if (state != DragState::eRunning) drag.state = DragState::eNone;
    return state;
}

float desktop_volume() { return volume; }

int desktop_brightness()
{
    static fs::path folder;
    static bool searched = false;
    std::error_code ec;
    if (!searched)
    {
        searched = true;
        for (const auto& e : fs::directory_iterator("/sys/class/backlight", ec)) { folder = e.path(); break; }
    }
    if (folder.empty()) return -1;
    double value = 0.0, maximum = 0.0;
    std::ifstream(folder / "brightness") >> value;
    std::ifstream(folder / "max_brightness") >> maximum;
    return maximum > 0.0 ? static_cast<int>(std::lround(value * 100.0 / maximum)) : -1;
}

double desktop_idle_seconds()
{
    if (!desktop_wayland())
    {
        struct Info { Window window; int state, kind; unsigned long tilOrSince, idle, eventMask; };
        static int (*query)(Display*, Drawable, Info*) = nullptr;
        static Info* info = nullptr;
        static bool tried = false;
        if (!tried && dpy)
        {
            tried = true;
            if (void* lib = dlopen("libXss.so.1", RTLD_NOW))
            {
                query = reinterpret_cast<decltype(query)>(dlsym(lib, "XScreenSaverQueryInfo"));
                if (auto allocate = reinterpret_cast<Info* (*)()>(dlsym(lib, "XScreenSaverAllocInfo"))) info = allocate();
            }
        }
        if (query && info && query(dpy, DefaultRootWindow(dpy), info)) return static_cast<double>(info->idle) / 1000.0;
        return -1.0;
    }
    // GNOME sous Wayland : son propre compteur, relu en arrière-plan.
    if (!contains(env("XDG_CURRENT_DESKTOP"), "gnome")) return -1.0;
    static std::atomic<double> lastInput { -1.0 };
    static bool started = false;
    if (!started)
    {
        started = true;
        std::thread([] {
            for (;;)
            {
                const std::string out = run({ "gdbus", "call", "--session", "--dest", "org.gnome.Mutter.IdleMonitor", "--object-path",
                    "/org/gnome/Mutter/IdleMonitor/Core", "--method", "org.gnome.Mutter.IdleMonitor.GetIdletime" });
                const std::size_t at = out.find("uint64 ");
                if (at == std::string::npos) { lastInput = -1.0; return; }
                lastInput = seconds() - std::atof(out.c_str() + at + 7) / 1000.0;
                std::this_thread::sleep_for(std::chrono::seconds(seconds() - lastInput > 50.0 ? 1 : 10));
            }
        }).detach();
    }
    const double last = lastInput;
    return last < 0.0 ? -1.0 : seconds() - last;
}

bool desktop_take_clipboard(std::string& preview)
{
    if (!clipboardReady) return false;
    clipboardReady = false;
    preview = clipboardText;
    return true;
}

bool desktop_take_notification(DesktopNotification& out)
{
    std::lock_guard lock(feedMutex);
    if (notifications.empty()) return false;
    out = std::move(notifications.front());
    notifications.pop_front();
    return true;
}

bool desktop_take_device(std::string& name, int& battery)
{
    std::lock_guard lock(feedMutex);
    if (devices.empty()) return false;
    name = devices.front().name;
    battery = devices.front().battery;
    devices.pop_front();
    return true;
}

void desktop_play_sound(const fs::path& file)
{
    // PulseAudio / PipeWire, puis PipeWire seul, puis ALSA.
    desktop_spawn_detached({ "sh", "-c", "paplay --volume=42600 \"$1\" || pw-play --volume=0.65 \"$1\" || aplay -q \"$1\"", "sh", file.string() });
}

bool desktop_spawn_detached(const std::vector<std::string>& arguments)
{
    std::vector<char*> argv;
    for (const std::string& a : arguments) argv.push_back(const_cast<char*>(a.c_str()));
    argv.push_back(nullptr);
    const pid_t pid = fork();
    if (pid < 0) return false;
    if (pid == 0)
    {
        setsid();
        if (fork() != 0) _exit(0); // orphelin : adopté par le système
        const int null = open("/dev/null", O_RDWR);
        dup2(null, 0);
        dup2(null, 1);
        dup2(null, 2);
        execvp(argv[0], argv.data());
        _exit(127);
    }
    int status = 0;
    waitpid(pid, &status, 0);
    return true;
}

std::string desktop_appimage()
{
    std::error_code ec;
    const std::string path = env("APPIMAGE");
    return !path.empty() && fs::is_regular_file(path, ec) ? path : std::string();
}

namespace
{
fs::path autostart_file()
{
    const std::string base = env("XDG_CONFIG_HOME");
    return (base.empty() ? fs::path(env("HOME")) / ".config" : fs::path(base)) / "autostart" / "nookui.desktop";
}
} // namespace

bool desktop_autostart_enabled()
{
    std::error_code ec;
    return fs::exists(autostart_file(), ec);
}

bool desktop_autostart_set(bool enabled)
{
    std::error_code ec;
    if (!enabled) { fs::remove(autostart_file(), ec); return !fs::exists(autostart_file(), ec); }
    const std::string appimage = desktop_appimage();
    const std::string exe = appimage.empty() ? fs::read_symlink("/proc/self/exe", ec).string() : appimage;
    fs::create_directories(autostart_file().parent_path(), ec);
    std::ofstream out(autostart_file(), std::ios::trunc);
    out << "[Desktop Entry]\nType=Application\nName=NookUI\nComment=A Dynamic Island for your desktop\nExec=\"" << exe
        << "\"\nTerminal=false\nCategories=Utility;\nX-GNOME-Autostart-enabled=true\n";
    return out.good();
}
#endif
