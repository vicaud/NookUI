// Vibrance Island : une Dynamic Island pour Windows, construite sur le moteur
// vibranceUI (project-vibrance/engine). Ce fichier contient le démarrage et la
// boucle principale.
#include "app.h"
#include "widgets.h"
#include "weather.h"

#include <cstdio>
#include <exception>
#include <filesystem>
#include <string>
#include <utility>

#if defined(__linux__)
#include "linux_compat.h"
#include "linux_desktop.h"
#endif
#if defined(_WIN32)
#include <windows.h>
#include <ole2.h>
#endif

namespace
{
constexpr std::uint32_t kTrayOpen = 1;
constexpr std::uint32_t kTrayQuit = 2;
constexpr std::uint32_t kTrayIntro = 3;

#if defined(_WIN32)
void show_message_box(const std::string& utf8)
{
    const int length = MultiByteToWideChar(CP_UTF8, 0, utf8.c_str(), -1, nullptr, 0);
    std::wstring wide(static_cast<std::size_t>(length > 0 ? length : 1), L'\0');
    MultiByteToWideChar(CP_UTF8, 0, utf8.c_str(), -1, wide.data(), length);
    MessageBoxW(nullptr, wide.c_str(), L"Vibrance Island", MB_OK | MB_ICONERROR);
}

std::string describe_address(DWORD64 address)
{
    HMODULE module = nullptr;
    char path[MAX_PATH] = "?";
    GetModuleHandleExA(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS |
        GET_MODULE_HANDLE_EX_FLAG_UNCHANGED_REFCOUNT,
        reinterpret_cast<LPCSTR>(address), &module);
    if (module) GetModuleFileNameA(module, path, MAX_PATH);
    const char* name = path;
    for (const char* c = path; *c; ++c)
    {
        if (*c == '\\' || *c == '/') name = c + 1;
    }
    char line[MAX_PATH + 64];
    std::snprintf(line, sizeof(line), "%s+0x%llX", name,
        module ? static_cast<unsigned long long>(address - reinterpret_cast<DWORD64>(module)) : 0ull);
    return line;
}

LONG WINAPI on_crash(EXCEPTION_POINTERS* info)
{
    // Rapport de plantage : l'endroit exact et le chemin qui y mène.
    std::string report = "Vibrance Island s'est arr\xC3\xAAt\xC3\xA9.\n\n";
    char code[64];
    std::snprintf(code, sizeof(code), "Code : 0x%08lX\n",
        static_cast<unsigned long>(info->ExceptionRecord->ExceptionCode));
    report += code;
    CONTEXT context = *info->ContextRecord;
    for (int frame = 0; frame < 14 && context.Rip; ++frame)
    {
        report += std::to_string(frame) + " " + describe_address(context.Rip) + "\n";
        DWORD64 imageBase = 0;
        PRUNTIME_FUNCTION function = RtlLookupFunctionEntry(context.Rip, &imageBase, nullptr);
        if (!function)
        {
            context.Rip = *reinterpret_cast<DWORD64*>(context.Rsp);
            context.Rsp += 8;
            continue;
        }
        void* handlerData = nullptr;
        DWORD64 establisher = 0;
        RtlVirtualUnwind(UNW_FLAG_NHANDLER, imageBase, context.Rip, function,
            &context, &handlerData, &establisher, nullptr);
    }
    report += "\nFais une capture de ce message pour Claude.";
    if (app.composition)
    {
        report += "\n\nAu prochain lancement, l'application utilisera l'affichage classique.";
    }
    try
    {
        if (app.composition)
        {
            const auto marker = current_executable_path().parent_path() / "logs" / "composition_desactivee";
            if (FILE* file = _wfopen(marker.c_str(), L"w")) std::fclose(file);
        }
        const auto path = current_executable_path().parent_path() / "logs" / "plantage.txt";
        if (FILE* file = _wfopen(path.c_str(), L"w"))
        {
            std::fputs(report.c_str(), file);
            std::fclose(file);
        }
    }
    catch (...) {}
    show_message_box(report);
    return EXCEPTION_EXECUTE_HANDLER;
}
#endif

void show_error(const std::string& message)
{
#if defined(_WIN32)
    show_message_box(message);
#endif
    std::fprintf(stderr, "%s\n", message.c_str());
}

// Met à jour le temps affiché sans reconstruire toute l'interface.
void refresh_live_text()
{
    if (app.timer.active())
    {
        app.timer.update(now_seconds());
        if (app.timer.status() != app.lastTimerStatus)
        {
            const bool justFinished = app.timer.status() == CountdownTimerStatus::eFinished;
            app.lastTimerStatus = app.timer.status();
            app.rebuildRequested = true;
            if (justFinished)
            {
                // Fin du minuteur : son + ouverture de l'îlot sur le minuteur.
#if defined(_WIN32)
                timer_sound_play(app.settings.timerSound);
#elif defined(__linux__)
                desktop_play_sound(current_executable_path().parent_path() / "assets" / "sounds" / "notification.wav");
#endif
                if (app.settings.openOnTimerEnd)
                {
                    app.tab = Tab::eTimer;
                    app.expandRequested = true;
                }
            }
        }
    }

    if (!app.scene || !app.font || app.liveText == entt::null)
    {
        return;
    }
    std::string value;
    if (app.mode == IslandMode::eCompact) value = compact_activity_text();
    else if (app.tab == Tab::eTimer) value = timer_display_text();
    else if (app.tab == Tab::eStopwatch) value = format_stopwatch(app.stopwatch.elapsed_ms());
    if (!value.empty() && value != app.shownLiveText)
    {
        set_text_entity(*app.scene, *app.font, app.liveText, value);
        app.shownLiveText = std::move(value);
    }
}

int run_app()
{
#if defined(__linux__)
    desktop_prepare();
#endif
    settings_load();
    liquid_glass_diagnostic(); // journal écrit dès le démarrage
    update_start(); // vérifie s'il existe une version plus récente sur GitHub
    // Raccourci sur le bureau : créé au premier lancement, puis tenu à jour
    // (si le dossier de l'application a été déplacé). S'il a été supprimé
    // volontairement, on ne le recrée pas.
    if (!app.settings.shortcutOffered || desktop_shortcut_exists()) create_desktop_shortcut();
#if defined(_WIN32)
    SetUnhandledExceptionFilter(on_crash);
#endif
    {
        LoggerOutputOptions logOptions {};
#if defined(__linux__)
        logOptions.directory = desktop_cache_dir() / "logs"; // le dossier de l'app peut être en lecture seule (AppImage)
#else
        logOptions.directory = current_executable_path().parent_path() / "logs";
#endif
        logOptions.filePrefix = "island_log";
        Logger::configure_output(std::move(logOptions));
    }

    // Avec le module d'affichage de Vibrance à côté de l'application, les bords
    // sont lissés et la fenêtre peut être transparente. Sinon, mode classique.
    {
        std::error_code ignored;
        const auto folder = current_executable_path().parent_path();
        // Si l'application a planté avec ce module, on ne le réutilise plus
        // (supprimer logs/composition_desactivee pour réessayer).
#if defined(_WIN32)
        app.composition =
            std::filesystem::exists(folder / "vibrance_win32_composition.dll", ignored) &&
            !std::filesystem::exists(folder / "logs" / "composition_desactivee", ignored);
#else
        // Linux : transparence par pixel (X11 / XWayland / Wayland) gérée par le moteur.
        app.composition = !std::filesystem::exists(folder / "logs" / "composition_desactivee", ignored);
#endif
    }

    UiWindowOptions options {};
    options.title = "NookUI";
    options.size = { sizes::kWindowWidth, sizes::kWindowHeight };
    options.minSize = { 60, 24 };
    options.contentMargin = { 0.0f, 0.0f, 0.0f, 0.0f };
    options.transparentFramebuffer = app.composition;
    options.msaaSamples = 4;
    options.showTitle = false;
    options.showWindowControls = false;
    options.resizable = false;
    options.draggable = false;
    options.alwaysOnTop = true;
    options.focusOnShow = false;
    options.showInTaskbar = false;
    options.showInAltTab = false;
    options.closeOnEscape = false;
    options.targetFrameRate = 60;
    if (!app.composition)
    {
        options.presentationBackend = PresentationBackend::eNative;
    }
#if defined(_WIN32)
    options.fontPath = "C:/Windows/Fonts/segoeui.ttf";
    options.fallbackFontPaths = {
        // Chiffres et textes « façon Apple » des widgets (zone privée d'Unicode).
        current_executable_path().parent_path() / "assets" / "fonts" / "VibranceDigits.ttf",
        "C:/Windows/Fonts/seguisym.ttf",
        "C:/Windows/Fonts/arial.ttf" };
#else
    // Linux : Inter (fournie avec l'app), puis les polices du système pour les symboles.
    const std::filesystem::path fonts = current_executable_path().parent_path() / "assets" / "fonts";
    options.fontPath = fonts / "inter" / "Inter-Regular.otf";
    options.fallbackFontPaths = {
        fonts / "inter" / "Inter-Medium.otf",
        fonts / "inter" / "Inter-SemiBold.otf",
        fonts / "inter" / "Inter-Bold.otf",
        fonts / "VibranceDigits.ttf",
        "/usr/share/fonts/truetype/dejavu/DejaVuSans.ttf",
        "/usr/share/fonts/truetype/noto/NotoSans-Regular.ttf",
        "/usr/share/fonts/noto/NotoSans-Regular.ttf",
        "/System/Library/Fonts/SFNS.ttf",
        "/System/Library/Fonts/Apple Symbols.ttf" };
#endif
    options.configurePanel = [](GlfwPanelWindowTemplateOptions& panel) {
        panel.panelStyle = make_solid_style("#00000000");
        panel.panelShadow = std::nullopt;
        panel.cornerRadius = 0.0f;
        panel.panelInset = glm::vec4(0.0f); // pas de marge intérieure (20 px par défaut)
        panel.showTitleText = false;
        panel.trafficLights.visible = false;
        panel.minSize = { 60, 24 };
        panel.maxSize = { 4000, 4000 };
        panel.topDragHeight = 0.0f;
        panel.resizable = false;
        panel.draggable = false;
    };
    options.build = build_scene;

    UiWindow window(std::move(options));
    app.window = &window;
    if (!window.open())
    {
        show_error(std::string(tr("La fen\xC3\xAAtre n'a pas pu s'ouvrir.\n")) +
            "Le journal se trouve dans le dossier \"logs\" \xC3\xA0 c\xC3\xB4t\xC3\xA9 de l'application.");
        return 1;
    }
    island_initialise();
    shelf_initialise();
    // Premier lancement ou nouvelle version : animation d'accueil.
    if (intro_needed()) intro_start(island_intro_enter());

    // Musique en cours dans Windows (Spotify, navigateur, etc.)
    GlobalMediaSession mediaSession;
    app.media = &mediaSession;
    audio_visualiser_start();

    // Icône dans la zone de notification : c'est par là qu'on quitte.
    NativeTrayOptions trayOptions {};
    trayOptions.tooltip = "NookUI";
    trayOptions.fallbackText = "N";
    trayOptions.iconPath = current_executable_path().parent_path() / "assets" / "app.ico";
    trayOptions.menu = { { kTrayOpen, tr("Ouvrir l'\xC3\xAElot") }, { kTrayIntro, tr("Rejouer l'animation d'accueil") },
        { kTrayQuit, tr("Quitter") } };
    NativeTray tray(std::move(trayOptions));
    tray.initialise();

    double lastFrame = now_seconds();
    while (window.is_open() && !app.quitRequested)
    {
#if defined(_WIN32)
        // Une nouvelle version vient d'être lancée : on lui laisse la place.
        if (app.quitEvent && WaitForSingleObject(static_cast<HANDLE>(app.quitEvent), 0) == WAIT_OBJECT_0) break;
#endif
        const double frameTime = now_seconds();
        const double dt = frameTime - lastFrame;
        lastFrame = frameTime;

        for (NativeTrayEvent event = tray.take_event();
             event.kind != NativeTrayEventKind::eNone;
             event = tray.take_event())
        {
            if (event.kind == NativeTrayEventKind::eOpenNativeMenu) tray.show_native_menu();
            else if (event.kind == NativeTrayEventKind::eCommand && event.command == kTrayQuit) app.quitRequested = true;
            else if (event.kind == NativeTrayEventKind::eCommand && event.command == kTrayOpen) app.expandRequested = true;
            else if (event.kind == NativeTrayEventKind::eCommand && event.command == kTrayIntro && !intro_active())
            {
                app.mode = IslandMode::eCompact;
                intro_start(island_intro_enter());
            }
            else if (event.kind == NativeTrayEventKind::eToggleCustomMenu) tray.show_native_menu();
        }

        if (intro_active())
        {
            intro_update();
            window.tick();
            if (app.rebuildRequested)
            {
                app.rebuildRequested = false;
                window.rebuild();
                if (app.scene) app.scene->mark_dirty();
            }
            continue;
        }
        media_update(frameTime);
        island_update(dt);
        timer_dial_update(dt);
        media_seek_update();
        settings_scroll_update();
        update_poll();
        refresh_live_text();
        modes_update();
        devices_update();
        banners_update();
        shelf_update();
        media_refresh_progress();
        media_marquee_update();
        timer_bubble_update();
        audio_visualiser_update(dt);
        // Les événements (clics) sont traités d'abord ; on ne reconstruit
        // l'interface qu'ensuite, et jamais pendant qu'un bouton est enfoncé :
        // sinon le bouton serait recréé entre l'appui et le relâchement, et le
        // clic serait perdu.
        window.tick();

        bool mouseDown = false;
#if defined(_WIN32) || defined(__linux__)
        mouseDown = (GetAsyncKeyState(VK_LBUTTON) & 0x8000) != 0;
#endif
        const GlfwPanelWindow* panel = window.panel();
        const bool pressing = mouseDown || (panel && panel->has_pointer_capture());
        if (app.rebuildAt > 0.0 && now_seconds() >= app.rebuildAt)
        {
            app.rebuildAt = -1.0;
            app.rebuildRequested = true;
        }
        const bool rebuildDuringPress = app.dialDragging || app.seekDragging || app.animating;
        if (app.rebuildRequested && (!pressing || rebuildDuringPress))
        {
            app.rebuildRequested = false;
            window.rebuild();
            // Le nouveau moteur ne redessine que les zones qu'il croit modifiées ;
            // après une reconstruction il perd la trace de l'ancienne image (îlot
            // « fantôme » derrière les réglages) : on redessine tout.
            if (app.scene) app.scene->mark_dirty();
        }
    }

    audio_visualiser_stop();
    weather_shutdown();
    devices_shutdown();
    banners_shutdown();
    shelf_shutdown();
    app.media = nullptr;
    tray.shutdown();
    window.close();
    terminate_glfw();
    return 0;
}
} // namespace

int main()
{
#if defined(_WIN32)
    // OLE en premier (glisser-déposer de l'étagère : fil « STA »).
    OleInitialize(nullptr);
    // Une seule île à la fois : un second lancement s'arrête tout de suite
    // (sinon deux îles se superposent).
    // Une seule île à la fois. Si une autre tourne déjà (souvent une ancienne
    // version), on lui demande de se fermer et on prend sa place.
    HANDLE quitEvent = CreateEventW(nullptr, TRUE, FALSE, L"Local\\VibranceIsland.Quit");
    HANDLE single = CreateMutexW(nullptr, TRUE, L"Local\\VibranceIsland.Unique");
    if (single && GetLastError() == ERROR_ALREADY_EXISTS)
    {
        if (quitEvent) SetEvent(quitEvent);
        const DWORD wait = WaitForSingleObject(single, 5000);
        if (wait != WAIT_OBJECT_0 && wait != WAIT_ABANDONED)
        {
            CloseHandle(single);
            return 0;
        }
        if (quitEvent) ResetEvent(quitEvent);
    }
    app.quitEvent = quitEvent;
#endif
    int result = 1;
    try
    {
        result = run_app();
    }
    catch (const std::exception& error)
    {
        show_error(std::string("Erreur : ") + error.what());
    }
    catch (...)
    {
        show_error("Erreur inconnue au d\xC3\xA9marrage.");
    }
#if defined(ISLAND_CONSOLE)
    std::printf("\nCode de sortie : %d\nAppuie sur Entree pour fermer cette fenetre...\n", result);
    std::getchar();
#endif
    return result;
}
