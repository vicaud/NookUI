// Météo du widget « Veille » : position approximative (adresse IP), puis
// prévisions Open-Meteo (gratuit, sans clé). Récupérées en arrière-plan,
// toutes les 30 minutes, seulement quand un widget météo est affiché.
#pragma once

#include <string>

struct WeatherInfo
{
    enum class State { eLoading, eReady, eFailed } state = State::eLoading;
    std::string city;
    float temperature = 0.0f;
    float high = 0.0f;
    float low = 0.0f;
    int code = 0;      // code météo WMO
    bool day = true;
    int humidity = -1;     // %
    float wind = -1.0f;    // km/h
    int aqi = -1;          // indice européen de qualité de l'air
    int rainInDays = -1;   // prochain jour de pluie (0 aujourd'hui), -1 aucun sur 7 jours
};

void weather_wanted();       // à appeler quand un widget météo est construit
WeatherInfo weather_info();  // dernière valeur connue
bool weather_changed();      // vrai une fois après chaque nouvelle mesure
void weather_shutdown();

// GET https://host/path (corps renvoyé, vide si erreur) ; suit les redirections.
#include <cstddef>
#include <string>
std::string https_get(const std::string& host, const std::string& path, std::size_t maxBytes = 256 * 1024);
