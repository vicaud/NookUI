// Mise à jour : au démarrage, NookUI regarde la dernière version publiée sur
// GitHub. Si elle est plus récente, une annonce le signale ; un clic télécharge
// l'installeur (NookUI-Setup.exe), le lance et ferme NookUI.
#include "app.h"
#include "weather.h"
#include "widgets.h"
#include "i18n.h"

#include <chrono>

#include <atomic>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <mutex>
#include <string>
#include <thread>

#if defined(_WIN32)
#include <windows.h>
#include <shellapi.h>
#elif defined(__linux__)
#include "linux_desktop.h"
#endif

namespace
{
constexpr const char* kApiHost = "api.github.com";
constexpr const char* kLatestPath = "/repos/vicaud/NookUI/releases/latest";
constexpr const char* kReleasesUrl = "https://github.com/vicaud/NookUI/releases/latest";

std::mutex mutex;
std::string latestTag;     // ex. « v69 »
std::string installerUrl;  // lien de NookUI-Setup.exe
std::atomic<bool> ready { false };
std::atomic<bool> downloading { false };
bool announced = false;

int version_number(const std::string& tag)
{
    std::size_t i = 0;
    while (i < tag.size() && (tag[i] < '0' || tag[i] > '9')) ++i;
    return i < tag.size() ? std::atoi(tag.c_str() + i) : 0;
}

// Valeur texte d'une clé JSON simple (« "clé":"valeur" »), à partir de « from ».
std::string json_string(const std::string& json, const std::string& key, std::size_t from = 0)
{
    const std::string needle = "\"" + key + "\"";
    std::size_t at = json.find(needle, from);
    if (at == std::string::npos) return {};
    at = json.find('"', json.find(':', at + needle.size()) + 1);
    if (at == std::string::npos) return {};
    const std::size_t end = json.find('"', at + 1);
    return end == std::string::npos ? std::string() : json.substr(at + 1, end - at - 1);
}

// Le fichier de la version qui convient à cette installation.
bool is_installer(const std::string& url)
{
    const auto ends_with = [&](const std::string& tail) {
        return url.size() > tail.size() && url.compare(url.size() - tail.size(), tail.size(), tail) == 0;
    };
#if defined(__linux__)
#if defined(__aarch64__)
    const std::string arch = "aarch64";
#else
    const std::string arch = "x86_64";
#endif
    return ends_with(desktop_appimage().empty() ? "linux-" + arch + ".tar.gz" : arch + ".AppImage");
#else
    return url.find("Setup") != std::string::npos && ends_with(".exe");
#endif
}

void check()
{
    std::this_thread::sleep_for(std::chrono::seconds(6));
    const std::string json = https_get(kApiHost, kLatestPath);
    if (json.empty()) return;
    const std::string tag = json_string(json, "tag_name");
    if (version_number(tag) <= version_number(kAppVersion)) return;
    std::string url;
    for (std::size_t at = json.find("\"browser_download_url\""); at != std::string::npos;
         at = json.find("\"browser_download_url\"", at + 1))
    {
        const std::string candidate = json_string(json, "browser_download_url", at);
        if (is_installer(candidate))
        {
            url = candidate;
            break;
        }
    }
    std::lock_guard lock(mutex);
    latestTag = tag;
    installerUrl = url;
    ready = true;
}

void open_url(const std::string& url)
{
#if defined(_WIN32)
    ShellExecuteA(nullptr, "open", url.c_str(), nullptr, nullptr, SW_SHOWNORMAL);
#else
#if defined(__APPLE__)
    const std::string command = "open '" + url + "' >/dev/null 2>&1 &";
#else
    const std::string command = "xdg-open '" + url + "' >/dev/null 2>&1 &";
#endif
    if (std::system(command.c_str()) != 0) {}
#endif
}

void download_and_install(std::string url)
{
#if defined(_WIN32)
    const std::string prefix = "https://";
    if (url.rfind(prefix, 0) != 0) { open_url(kReleasesUrl); downloading = false; return; }
    const std::size_t slash = url.find('/', prefix.size());
    const std::string host = url.substr(prefix.size(), slash - prefix.size());
    const std::string path = url.substr(slash);
    const std::string data = https_get(host, path, 200u * 1024u * 1024u);
    if (data.size() < 100 * 1024)
    {
        open_url(kReleasesUrl); // échec : page de la version
        downloading = false;
        return;
    }
    wchar_t temp[MAX_PATH] {};
    GetTempPathW(MAX_PATH, temp);
    const std::filesystem::path file = std::filesystem::path(temp) / L"NookUI-Setup.exe";
    {
        std::ofstream out(file, std::ios::binary);
        out.write(data.data(), static_cast<std::streamsize>(data.size()));
    }
    // L'installeur ferme NookUI lui-même avant de remplacer les fichiers.
    ShellExecuteW(nullptr, L"open", file.c_str(), nullptr, nullptr, SW_SHOWNORMAL);
#elif defined(__linux__)
    // AppImage : le fichier est remplacé puis relancé. Archive : le script
    // d'installation qu'elle contient ferme NookUI et le relance.
    const std::string prefix = "https://";
    const std::size_t slash = url.find('/', prefix.size());
    std::string data;
    if (url.rfind(prefix, 0) == 0 && slash != std::string::npos)
        data = https_get(url.substr(prefix.size(), slash - prefix.size()), url.substr(slash), 200u * 1024u * 1024u);
    const std::string appimage = desktop_appimage();
    const std::filesystem::path file = appimage.empty() ? desktop_cache_dir() / "update.tar.gz" : std::filesystem::path(appimage + ".new");
    bool ok = data.size() > 1024 * 1024;
    if (ok)
    {
        std::ofstream out(file, std::ios::binary | std::ios::trunc);
        out.write(data.data(), static_cast<std::streamsize>(data.size()));
        out.close();
        ok = !out.fail();
    }
    if (ok && !appimage.empty())
    {
        std::error_code ec;
        std::filesystem::permissions(file, std::filesystem::perms::owner_exec | std::filesystem::perms::group_exec | std::filesystem::perms::others_exec,
            std::filesystem::perm_options::add, ec);
        std::filesystem::rename(file, appimage, ec);
        ok = !ec && desktop_spawn_detached({ appimage }); // la nouvelle ferme l'ancienne
    }
    else if (ok)
    {
        ok = desktop_spawn_detached({ "sh", "-c",
            "d=$(mktemp -d) && tar xzf \"$1\" -C \"$d\" && bash \"$d/NookUI-linux/install.sh\"; rm -rf \"$d\" \"$1\"", "sh", file.string() });
    }
    if (!ok) open_url(kReleasesUrl);
#else
    (void)url;
#endif
    downloading = false;
}
} // namespace

void update_start()
{
    std::thread(check).detach();
}

void update_poll()
{
    if (!ready || announced) return;
    if (app.banner.kind != App::Banner::eNone) return; // attendre une place libre
    announced = true;
    std::string tag;
    {
        std::lock_guard lock(mutex);
        tag = latestTag;
    }
    App::Banner b;
    b.kind = App::Banner::eNotification;
    b.title = "NookUI";
    b.text = std::string(tr("Mise \xC3\xA0 jour ")) + tag + tr(" disponible \xE2\x80\x94 cliquer pour l'installer");
    b.iconPath = (current_executable_path().parent_path() / "assets" / "app.png").string();
    b.activationKind = kUpdateActivation;
    b.until = now_seconds() + 12.0;
    banner_show(b);
}

bool update_activate()
{
    if (downloading) return true;
    std::string url;
    {
        std::lock_guard lock(mutex);
        url = installerUrl;
    }
#if defined(__APPLE__)
    // macOS : le script d'installation télécharge la nouvelle version, la
    // met à la place de l'ancienne et relance NookUI.
    if (std::system("curl -fsSL https://raw.githubusercontent.com/vicaud/NookUI/main/mac/install.sh | bash >/dev/null 2>&1 &") != 0) {}
    return true;
#endif
    if (url.empty())
    {
        open_url(kReleasesUrl);
        return true;
    }
    downloading = true;
    std::thread(download_and_install, url).detach();
    return true;
}
