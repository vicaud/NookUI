#include "weather.h"

#include <atomic>
#if !defined(_WIN32)
#include <curl/curl.h>
#include <unistd.h>
#include <utility>
#endif
#include <chrono>
#include <condition_variable>
#include <cstdio>
#include <cstdlib>
#include <mutex>
#include <string>
#include <thread>

#if defined(_WIN32)
#include <windows.h>
#include <winhttp.h>
#endif

namespace
{
std::mutex mutex;
std::condition_variable wake;
WeatherInfo info;
std::thread worker;
std::atomic<bool> started { false };
std::atomic<bool> stopping { false };
std::atomic<bool> changed { false };

#if defined(_WIN32)
std::wstring widen(const std::string& text)
{
    if (text.empty()) return {};
    const int n = MultiByteToWideChar(CP_UTF8, 0, text.data(), static_cast<int>(text.size()), nullptr, 0);
    std::wstring out(static_cast<std::size_t>(n), L'\0');
    MultiByteToWideChar(CP_UTF8, 0, text.data(), static_cast<int>(text.size()), out.data(), n);
    return out;
}

// GET https://host/path ; renvoie le corps ou une chaîne vide.
std::string https_get_raw(const std::string& host, const std::string& path, std::size_t maxBytes)
{
    std::string body;
    HINTERNET session = WinHttpOpen(L"NookUI/1.0", WINHTTP_ACCESS_TYPE_AUTOMATIC_PROXY,
        WINHTTP_NO_PROXY_NAME, WINHTTP_NO_PROXY_BYPASS, 0);
    if (!session) return body;
    const int wait = maxBytes > 1024 * 1024 ? 60000 : 8000;
    WinHttpSetTimeouts(session, wait, wait, wait, wait);
    HINTERNET connection = WinHttpConnect(session, widen(host).c_str(), INTERNET_DEFAULT_HTTPS_PORT, 0);
    HINTERNET request = connection ? WinHttpOpenRequest(connection, L"GET", widen(path).c_str(), nullptr,
        WINHTTP_NO_REFERER, WINHTTP_DEFAULT_ACCEPT_TYPES, WINHTTP_FLAG_SECURE) : nullptr;
    if (request && WinHttpSendRequest(request, WINHTTP_NO_ADDITIONAL_HEADERS, 0, WINHTTP_NO_REQUEST_DATA, 0, 0, 0) &&
        WinHttpReceiveResponse(request, nullptr))
    {
        DWORD status = 0;
        DWORD size = sizeof(status);
        WinHttpQueryHeaders(request, WINHTTP_QUERY_STATUS_CODE | WINHTTP_QUERY_FLAG_NUMBER,
            WINHTTP_HEADER_NAME_BY_INDEX, &status, &size, WINHTTP_NO_HEADER_INDEX);
        for (;;)
        {
            DWORD available = 0;
            if (!WinHttpQueryDataAvailable(request, &available) || available == 0) break;
            std::string chunk(available, '\0');
            DWORD read = 0;
            if (!WinHttpReadData(request, chunk.data(), available, &read) || read == 0) break;
            body.append(chunk.data(), read);
            if (body.size() > maxBytes) break;
        }
        if (status != 200) body.clear();
    }
    if (request) WinHttpCloseHandle(request);
    if (connection) WinHttpCloseHandle(connection);
    WinHttpCloseHandle(session);
    return body;
}
#else
// Linux : libcurl.
std::size_t curl_append(char* data, std::size_t size, std::size_t count, void* user)
{
    auto* body = static_cast<std::pair<std::string*, std::size_t>*>(user);
    body->first->append(data, size * count);
    return body->first->size() > body->second ? 0 : size * count;
}

std::string https_get_raw(const std::string& host, const std::string& path, std::size_t maxBytes)
{
    std::string body;
    CURL* curl = curl_easy_init();
    if (!curl) return body;
    const std::string url = "https://" + host + path;
    std::pair<std::string*, std::size_t> sink { &body, maxBytes };
    curl_easy_setopt(curl, CURLOPT_URL, url.c_str());
    curl_easy_setopt(curl, CURLOPT_FOLLOWLOCATION, 1L);
#if defined(__linux__)
    // Chaque distribution range ses certificats à sa façon.
    for (const char* bundle : { "/etc/ssl/certs/ca-certificates.crt", "/etc/pki/tls/certs/ca-bundle.crt", "/etc/ssl/ca-bundle.pem",
             "/etc/pki/ca-trust/extracted/pem/tls-ca-bundle.pem", "/etc/ssl/cert.pem" })
        if (::access(bundle, R_OK) == 0) { curl_easy_setopt(curl, CURLOPT_CAINFO, bundle); break; }
#endif
    curl_easy_setopt(curl, CURLOPT_USERAGENT, "NookUI/1.0");
    curl_easy_setopt(curl, CURLOPT_TIMEOUT, maxBytes > 1024 * 1024 ? 120L : 10L);
    curl_easy_setopt(curl, CURLOPT_WRITEFUNCTION, curl_append);
    curl_easy_setopt(curl, CURLOPT_WRITEDATA, &sink);
    long status = 0;
    if (curl_easy_perform(curl) != CURLE_OK) body.clear();
    curl_easy_getinfo(curl, CURLINFO_RESPONSE_CODE, &status);
    if (status != 200) body.clear();
    curl_easy_cleanup(curl);
    return body;
}
#endif

// Lecture JSON minimale : valeur qui suit "key": à partir de from.
std::string json_raw(const std::string& json, const std::string& key, std::size_t from = 0)
{
    const std::string needle = "\"" + key + "\"";
    std::size_t at = json.find(needle, from);
    if (at == std::string::npos) return {};
    at = json.find(':', at + needle.size());
    if (at == std::string::npos) return {};
    ++at;
    while (at < json.size() && (json[at] == ' ' || json[at] == '[')) ++at;
    if (at >= json.size()) return {};
    if (json[at] == '"')
    {
        std::string out;
        for (std::size_t i = at + 1; i < json.size() && json[i] != '"'; ++i)
        {
            if (json[i] == '\\' && i + 1 < json.size())
            {
                ++i;
                if (json[i] == 'u' && i + 4 < json.size())
                {
                    // \uXXXX -> UTF-8 (lettres accentuées des noms de villes)
                    const unsigned code = static_cast<unsigned>(std::strtoul(json.substr(i + 1, 4).c_str(), nullptr, 16));
                    i += 4;
                    if (code < 0x80) out += static_cast<char>(code);
                    else if (code < 0x800)
                    {
                        out += static_cast<char>(0xC0 | (code >> 6));
                        out += static_cast<char>(0x80 | (code & 0x3F));
                    }
                    else
                    {
                        out += static_cast<char>(0xE0 | (code >> 12));
                        out += static_cast<char>(0x80 | ((code >> 6) & 0x3F));
                        out += static_cast<char>(0x80 | (code & 0x3F));
                    }
                    continue;
                }
            }
            out += json[i];
        }
        return out;
    }
    std::size_t end = at;
    while (end < json.size() && json[end] != ',' && json[end] != '}' && json[end] != ']') ++end;
    return json.substr(at, end - at);
}

bool json_number(const std::string& json, const std::string& key, double& out, std::size_t from = 0)
{
    const std::string raw = json_raw(json, key, from);
    if (raw.empty()) return false;
    char* end = nullptr;
    out = std::strtod(raw.c_str(), &end);
    return end != raw.c_str();
}

bool fetch_once(WeatherInfo& result)
{
    if (std::getenv("VIBRANCE_FAKE_WEATHER"))
    {
        // Données d'exemple pour tester l'affichage sans connexion.
        result = { WeatherInfo::State::eReady, "Nantes", 23.0f, 33.0f, 15.0f, 2, true, 53, 3.0f, 34, 4 };
        return true;
    }
    // 1. Position approximative.
    double lat = 0.0;
    double lon = 0.0;
    std::string city;
    std::string geo = https_get("get.geojs.io", "/v1/ip/geo.json");
    if (!geo.empty() && json_number(geo, "latitude", lat) && json_number(geo, "longitude", lon))
    {
        city = json_raw(geo, "city");
    }
    else
    {
        geo = https_get("ipwho.is", "/?fields=city,latitude,longitude");
        if (geo.empty() || !json_number(geo, "latitude", lat) || !json_number(geo, "longitude", lon)) return false;
        city = json_raw(geo, "city");
    }

    // 2. Prévisions.
    char path[320];
    std::snprintf(path, sizeof(path),
        "/v1/forecast?latitude=%.3f&longitude=%.3f&current=temperature_2m,weather_code,is_day,"
        "relative_humidity_2m,wind_speed_10m&daily=temperature_2m_max,temperature_2m_min,weather_code"
        "&timezone=auto&forecast_days=7", lat, lon);
    const std::string json = https_get("api.open-meteo.com", path);
    if (json.empty()) return false;
    const std::size_t current = json.find("\"current\":{");
    const std::size_t daily = json.find("\"daily\":{");
    if (current == std::string::npos || daily == std::string::npos) return false;
    double temp = 0.0, code = 0.0, isDay = 1.0, high = 0.0, low = 0.0;
    if (!json_number(json, "temperature_2m", temp, current) || !json_number(json, "weather_code", code, current)) return false;
    json_number(json, "is_day", isDay, current);
    json_number(json, "temperature_2m_max", high, daily);
    json_number(json, "temperature_2m_min", low, daily);
    double humidity = -1.0, wind = -1.0;
    json_number(json, "relative_humidity_2m", humidity, current);
    json_number(json, "wind_speed_10m", wind, current);
    // Prochain jour de pluie : codes météo quotidiens.
    result.rainInDays = -1;
    const std::size_t codes = json.find("\"weather_code\":[", daily);
    if (codes != std::string::npos)
    {
        std::size_t at = codes + 16;
        for (int day = 0; day < 7 && at < json.size(); ++day)
        {
            char* end = nullptr;
            const long c = std::strtol(json.c_str() + at, &end, 10);
            if (end == json.c_str() + at) break;
            if ((c >= 51 && c <= 67) || (c >= 80 && c <= 82) || c >= 95) { result.rainInDays = day; break; }
            at = static_cast<std::size_t>(end - json.c_str());
            while (at < json.size() && (json[at] == ',' || json[at] == ' ')) ++at;
            if (at < json.size() && json[at] == ']') break;
        }
    }
    // Qualité de l'air (facultatif).
    char aqiPath[200];
    std::snprintf(aqiPath, sizeof(aqiPath), "/v1/air-quality?latitude=%.3f&longitude=%.3f&current=european_aqi", lat, lon);
    const std::string air = https_get("air-quality-api.open-meteo.com", aqiPath);
    double aqi = -1.0;
    const std::size_t airCurrent = air.find("\"current\":{");
    if (airCurrent != std::string::npos) json_number(air, "european_aqi", aqi, airCurrent);
    result.humidity = humidity >= 0.0 ? static_cast<int>(humidity + 0.5) : -1;
    result.wind = static_cast<float>(wind);
    result.aqi = aqi >= 0.0 ? static_cast<int>(aqi + 0.5) : -1;
    result.state = WeatherInfo::State::eReady;
    result.city = city;
    result.temperature = static_cast<float>(temp);
    result.high = static_cast<float>(high);
    result.low = static_cast<float>(low);
    result.code = static_cast<int>(code);
    result.day = isDay > 0.5;
    return true;
}

void run()
{
    int failures = 0;
    while (!stopping)
    {
        WeatherInfo fresh;
        const bool ok = fetch_once(fresh);
        {
            std::lock_guard<std::mutex> lock(mutex);
            if (ok) { info = fresh; failures = 0; }
            else if (info.state != WeatherInfo::State::eReady) { info.state = WeatherInfo::State::eFailed; ++failures; }
            else ++failures;
        }
        changed = true;
        // 30 min si tout va bien ; réessai plus rapide après un échec.
        const auto wait = ok ? std::chrono::minutes(30) : std::chrono::minutes(failures < 3 ? 1 : 10);
        std::unique_lock<std::mutex> lock(mutex);
        wake.wait_for(lock, wait, [] { return stopping.load(); });
    }
}
} // namespace

std::string https_get(const std::string& host, const std::string& path, std::size_t maxBytes)
{
    return https_get_raw(host, path, maxBytes);
}

void weather_wanted()
{
    if (started.exchange(true)) return;
    worker = std::thread(run);
}

WeatherInfo weather_info()
{
    std::lock_guard<std::mutex> lock(mutex);
    return info;
}

bool weather_changed()
{
    return changed.exchange(false);
}

void weather_shutdown()
{
    if (!started) return;
    stopping = true;
    wake.notify_all();
    if (worker.joinable()) worker.detach(); // une requête peut durer 8 s : on ne bloque pas la fermeture
}
