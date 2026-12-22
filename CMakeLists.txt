cmake_minimum_required(VERSION 3.28)
project(NookUI VERSION 0.2.0 LANGUAGES CXX)
if(WIN32)
    enable_language(RC)
endif()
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
    src/intro.cpp)
if(WIN32)
    list(APPEND ISLAND_SOURCES src/app.rc)
endif()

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
if(APPLE)
    enable_language(OBJCXX)
    find_package(CURL REQUIRED)
    foreach(target NookUI NookUI-diagnostic)
        target_sources(${target} PRIVATE src/mac_compat.mm)
        target_link_libraries(${target} PRIVATE CURL::libcurl "-framework AppKit" "-framework ApplicationServices" "-framework CoreAudio" "-framework AudioToolbox" "-framework IOKit" "-framework CoreFoundation")
        set_target_properties(${target} PROPERTIES BUILD_RPATH "@loader_path" INSTALL_RPATH "@loader_path")
    endforeach()
endif()
if(UNIX AND NOT APPLE)
    find_package(CURL REQUIRED)
    find_package(X11 REQUIRED)
    target_sources(NookUI PRIVATE src/linux_compat.cpp src/linux_desktop.cpp)
    target_sources(NookUI-diagnostic PRIVATE src/linux_compat.cpp src/linux_desktop.cpp)
    target_link_libraries(NookUI PRIVATE X11::X11 X11::Xext X11::Xrender X11::Xfixes ${CMAKE_DL_LIBS})
    target_link_libraries(NookUI-diagnostic PRIVATE X11::X11 X11::Xext X11::Xrender X11::Xfixes ${CMAKE_DL_LIBS})
    target_link_libraries(NookUI PRIVATE CURL::libcurl)
    target_link_libraries(NookUI-diagnostic PRIVATE CURL::libcurl)
endif()
