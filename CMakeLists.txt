cmake_minimum_required(VERSION 3.28)
project(NookUI VERSION 0.2.0 LANGUAGES CXX RC)
find_package(vibrance_engine 0.1 CONFIG REQUIRED)

set(ISLAND_SOURCES
    src/main.cpp
    src/island.cpp
    src/pages.cpp
    src/settings.cpp
    src/theme.cpp
    src/i18n.cpp
    src/system_volume.cpp
    src/settings_page.cpp
    src/timer_page.cpp
    src/media_page.cpp
    src/modes.cpp
    src/weather.cpp
    src/bluetooth.cpp
    src/banners.cpp
    src/shelf.cpp
    src/update.cpp
    src/intro.cpp
    src/app.rc)

vibrance_add_application(NookUI SOURCES ${ISLAND_SOURCES} ASSETS assets)
vibrance_add_application(NookUI-diagnostic SOURCES ${ISLAND_SOURCES} ASSETS assets)
target_compile_definitions(NookUI-diagnostic PRIVATE ISLAND_CONSOLE=1)
if(WIN32)
    target_link_options(NookUI PRIVATE -mwindows)
endif()
if(WIN32)
    target_link_libraries(NookUI PRIVATE gdi32 winmm ole32 winhttp setupapi wbemuuid oleaut32 shell32 uuid)
    target_link_libraries(NookUI-diagnostic PRIVATE gdi32 winmm ole32 winhttp setupapi wbemuuid oleaut32 shell32 uuid)
endif()
