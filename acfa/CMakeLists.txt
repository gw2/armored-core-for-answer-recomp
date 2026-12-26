# acfa - ReXGlue Recompiled Project
#
# SDK boilerplate lives in generated/rexglue.cmake.

cmake_minimum_required(VERSION 3.25)

# The port's version lives in the VERSION file at the repository root.
file(STRINGS "${CMAKE_CURRENT_LIST_DIR}/VERSION" ACFA_RECOMP_VERSION LIMIT_COUNT 1)
set_property(DIRECTORY APPEND PROPERTY CMAKE_CONFIGURE_DEPENDS
             "${CMAKE_CURRENT_LIST_DIR}/VERSION")

# CMake wants digits only; a letter suffix (0.4.98a) stays in the version string the game shows.
string(REGEX MATCH "^[0-9]+[.][0-9]+[.][0-9]+" ACFA_CMAKE_VERSION "${ACFA_RECOMP_VERSION}")
project(acfa VERSION ${ACFA_CMAKE_VERSION} LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 23)
set(CMAKE_CXX_STANDARD_REQUIRED ON)

include(generated/rexglue.cmake)

# Sources
set(ACFA_SOURCES
    src/main.cpp
    src/acfa_ac4_saves.cpp
    src/acfa_controllers.cpp
    src/acfa_crashlog.cpp
    src/acfa_hooks.cpp
    src/acfa_input_menu.cpp
    src/acfa_intro.cpp
    src/acfa_keyboard.cpp
    src/acfa_match_server.cpp
    src/acfa_menu_patch.cpp
    src/acfa_mouse_look.cpp
    src/acfa_mouse_menu.cpp
    src/acfa_test_input.cpp
    src/acfa_test_pad.cpp
    src/acfa_match_watch.cpp
    src/acfa_mission_log.cpp
    src/acfa_net_checks.cpp
    src/acfa_netlog.cpp
    src/acfa_perf_overlay.cpp
    src/acfa_port_menu.cpp
    src/acfa_ranking.cpp
    src/acfa_regulations.cpp
    src/acfa_relaunch.cpp
    src/acfa_scripts.cpp
    src/acfa_userdata.cpp
    src/acfa_video_menu.cpp
    src/acfa_voice.cpp
    src/acfa_online.cpp
    src/acfa_texts.cpp
    src/server_http.cpp
    src/tunnel.cpp
    src/tunnel_core.cpp
    src/match_crypto.cpp
    src/match_watch.cpp
    src/relay_core.cpp
    src/acfa_frameprof.cpp
    src/acfa_players.cpp
)

if(WIN32)
    add_executable(acfa WIN32 ${ACFA_SOURCES})
else()
    add_executable(acfa ${ACFA_SOURCES})
endif()

rexglue_setup_target(acfa GPU_PLUGINS xenos)

target_compile_definitions(acfa PRIVATE ACFA_RECOMP_VERSION="${ACFA_RECOMP_VERSION}")

# Testing: a copy that damages what other players send it (src/acfa_net_fuzz.cpp), or cheats (src/acfa_cheat_test.cpp). Not for playing.
option(ACFA_NET_FUZZ "Build the test of the game's network code in" OFF)
if(ACFA_NET_FUZZ)
    target_sources(acfa PRIVATE src/acfa_net_fuzz.cpp src/acfa_cheat_test.cpp)
    set_property(SOURCE src/acfa_net_checks.cpp src/acfa_match_watch.cpp src/acfa_online.cpp APPEND PROPERTY COMPILE_DEFINITIONS ACFA_NET_FUZZ)
endif()

if(WIN32)
    # Regulation bootstrap: WinINet download and the CNG MD5 provider.
    # Player data folder: the Saved Games known folder.
    target_link_libraries(acfa PRIVATE wininet winhttp ws2_32 crypt32 bcrypt shell32 ole32)
endif()
