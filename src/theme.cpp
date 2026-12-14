// Couleurs du thème (sombre/clair) et de l'accent choisi.
#include "app.h"

#include <algorithm>
#include <cmath>
#include <cstdio>

namespace
{
// Palette d'accents proposée dans les réglages (couleurs système d'Apple).
constexpr glm::vec3 kAccents[] = {
    { 1.0f, 0.624f, 0.039f },  // orange (Vibrance)
    { 0.039f, 0.518f, 1.0f },  // bleu
    { 0.188f, 0.820f, 0.345f },// vert
    { 1.0f, 0.216f, 0.373f },  // rose
    { 0.749f, 0.353f, 0.949f },// violet
    { 1.0f, 0.839f, 0.039f },  // jaune
};

std::string hex(glm::vec3 rgb, float alpha)
{
    const auto byte = [](float v) {
        return static_cast<unsigned>(std::lround(std::clamp(v, 0.0f, 1.0f) * 255.0f));
    };
    char buffer[16];
    std::snprintf(buffer, sizeof(buffer), "#%02X%02X%02X%02X", byte(rgb.r), byte(rgb.g), byte(rgb.b), byte(alpha));
    return buffer;
}

bool light()
{
    return app.settings.lightTheme;
}
} // namespace

namespace colours
{
glm::vec3 island_rgb() { return light() ? glm::vec3(0.965f, 0.965f, 0.975f) : glm::vec3(0.0f); }
glm::vec3 accent_rgb()
{
    return kAccents[std::clamp(app.settings.accent, 0, accent_count() - 1)];
}
int accent_count() { return static_cast<int>(sizeof(kAccents) / sizeof(kAccents[0])); }

std::string island() { return hex(island_rgb(), 1.0f); }
std::string text() { return light() ? "#000000FF" : "#FFFFFFFF"; }
std::string fg(unsigned alpha)
{
    char buffer[16];
    std::snprintf(buffer, sizeof(buffer), light() ? "#000000%02X" : "#FFFFFF%02X", std::min(alpha, 255u));
    return buffer;
}
std::string muted() { return fg(light() ? 0x80u : 0x8Cu); }
std::string secondary() { return light() ? "#6E6E73FF" : "#8E8E93FF"; }
std::string progress() { return light() ? "#3A3A3CFF" : "#C7CBD3FF"; }
std::string accent(float alpha)
{
    glm::vec3 rgb = accent_rgb();
    // Le jaune et le vert sont peu lisibles sur fond clair : un peu plus foncés.
    if (light()) rgb *= 0.86f;
    return hex(rgb, alpha);
}
std::string accent_soft() { return accent(0.20f); }
std::string accent_soft_hover() { return accent(0.30f); }
std::string accent_dark()
{
    // Sur fond noir : l'accent assombri (comme le « Démarrer » de Vibrance) ;
    // sur fond clair : l'accent très éclairci.
    const glm::vec3 a = accent_rgb();
    return light() ? hex(glm::mix(glm::vec3(1.0f), a, 0.22f), 1.0f) : hex(a * 0.35f, 1.0f);
}
std::string accent_dark_hover()
{
    const glm::vec3 a = accent_rgb();
    return light() ? hex(glm::mix(glm::vec3(1.0f), a, 0.32f), 1.0f) : hex(a * 0.42f, 1.0f);
}
std::string red() { return "#FF453AFF"; }
}
