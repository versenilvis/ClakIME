cmake_minimum_required(VERSION 3.16)
project(clak VERSION 0.11.1 LANGUAGES C CXX)

if(NOT CMAKE_BUILD_TYPE AND NOT CMAKE_CONFIGURATION_TYPES)
    set(CMAKE_BUILD_TYPE "Release" CACHE STRING "Choose the type of build." FORCE)
endif()

include(CheckIPOSupported)
check_ipo_supported(RESULT ipo_supported OUTPUT ipo_error)
if(ipo_supported)
    set(CMAKE_INTERPROCEDURAL_OPTIMIZATION_RELEASE TRUE)
endif()

set(CMAKE_EXPORT_COMPILE_COMMANDS ON)
set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)

find_package(ECM 1.0.0 REQUIRED)
set(CMAKE_MODULE_PATH ${ECM_MODULE_PATH} "${CMAKE_CURRENT_SOURCE_DIR}/cmake" ${CMAKE_MODULE_PATH})

include(FeatureSummary)
include(KDEInstallDirs)
include(KDECMakeSettings)
include(KDECompilerSettings NO_POLICY_SCOPE)

string(REPLACE "-fno-operator-names" "" CMAKE_CXX_FLAGS "${CMAKE_CXX_FLAGS}")
string(REPLACE "-fno-exceptions" "" CMAKE_CXX_FLAGS "${CMAKE_CXX_FLAGS}")

find_package(Fcitx5Core 5.0.14 REQUIRED)
include("${FCITX_INSTALL_CMAKECONFIG_DIR}/Fcitx5Utils/Fcitx5CompilerSettings.cmake")

find_package(PkgConfig QUIET)
if(PKG_CONFIG_FOUND)
    pkg_check_modules(Fcitx5Module IMPORTED_TARGET Fcitx5Module)
endif()

find_package(Fcitx5Module COMPONENTS Clipboard QUIET)

include(CheckCXXSourceCompiles)
set(CMAKE_REQUIRED_LIBRARIES Fcitx5::Core)
check_cxx_source_compiles("
#include <fcitx/instance.h>
int main() {
    fcitx::Instance *inst = nullptr;
    inst->showCustomInputMethodInformation(nullptr, \"\");
    return 0;
}
" FCITX5_HAVE_SHOW_CUSTOM_IM_INFO)

find_program(CCACHE_PROGRAM ccache)
if(CCACHE_PROGRAM)
    set(CMAKE_C_COMPILER_LAUNCHER "${CCACHE_PROGRAM}")
    set(CMAKE_CXX_COMPILER_LAUNCHER "${CCACHE_PROGRAM}")
endif()

find_program(MOLD_LINKER mold)
if(MOLD_LINKER)
    message(STATUS "Found mold linker: ${MOLD_LINKER}")
    add_link_options("-fuse-ld=mold")
endif()

if(FCITX5_HAVE_SHOW_CUSTOM_IM_INFO)
    add_compile_definitions(FCITX5_HAVE_SHOW_CUSTOM_IM_INFO=1)
endif()

option(RELEASE_DIST "Build with full fat LTO for release distribution" OFF)

if(RELEASE_DIST)
    set(CARGO_PROFILE "release-dist")
else()
    set(CARGO_PROFILE "release")
endif()

if(NOT DEFINED CARGO_TARGET_DIR)
    set(CARGO_TARGET_DIR "${CMAKE_CURRENT_SOURCE_DIR}/target")
endif()
set(CLAK_ENGINE_DIR "${CMAKE_CURRENT_SOURCE_DIR}/engine")
set(CLAK_ENGINE_LIB "${CARGO_TARGET_DIR}/${CARGO_PROFILE}/libclak_engine.a")

file(GLOB_RECURSE CLAK_ENGINE_SOURCES CONFIGURE_DEPENDS
    "${CLAK_ENGINE_DIR}/src/*.rs"
    "${CLAK_ENGINE_DIR}/data/*"
    "${CLAK_ENGINE_DIR}/Cargo.toml"
    "${CMAKE_CURRENT_SOURCE_DIR}/Cargo.toml"
)

add_custom_command(
    OUTPUT ${CLAK_ENGINE_LIB}
    COMMAND cargo build --profile ${CARGO_PROFILE}
        --manifest-path "${CMAKE_CURRENT_SOURCE_DIR}/Cargo.toml"
        --package clak-engine
        --target-dir "${CARGO_TARGET_DIR}"
    WORKING_DIRECTORY ${CMAKE_CURRENT_SOURCE_DIR}
    DEPENDS ${CLAK_ENGINE_SOURCES}
    VERBATIM
)
add_custom_target(clak_engine_build DEPENDS ${CLAK_ENGINE_LIB})

option(ENABLE_GUI "Build GUI configuration app" ON)

if(ENABLE_GUI AND EXISTS "${CMAKE_CURRENT_SOURCE_DIR}/ui/Cargo.toml")
    set(CLAK_UI_DIR "${CMAKE_CURRENT_SOURCE_DIR}/ui")
    set(CLAK_UI_BIN "${CARGO_TARGET_DIR}/${CARGO_PROFILE}/clak-gui")

    file(GLOB_RECURSE CLAK_UI_SOURCES CONFIGURE_DEPENDS
        "${CLAK_UI_DIR}/src/*"
        "${CLAK_UI_DIR}/Cargo.toml"
        "${CLAK_UI_DIR}/build.rs"
    )

    add_custom_command(
        OUTPUT ${CLAK_UI_BIN}
        COMMAND cargo build --profile ${CARGO_PROFILE}
            --manifest-path "${CMAKE_CURRENT_SOURCE_DIR}/Cargo.toml"
            --package clak-gui
            --target-dir "${CARGO_TARGET_DIR}"
        WORKING_DIRECTORY ${CMAKE_CURRENT_SOURCE_DIR}
        DEPENDS ${CLAK_UI_SOURCES} ${CLAK_ENGINE_SOURCES}
        VERBATIM
    )
    add_custom_target(clak_gui_build ALL DEPENDS ${CLAK_UI_BIN})
endif()

option(ENABLE_CLI "Build CLI utility app" ON)

if(ENABLE_CLI AND EXISTS "${CMAKE_CURRENT_SOURCE_DIR}/cli/Cargo.toml")
    set(CLAK_CLI_DIR "${CMAKE_CURRENT_SOURCE_DIR}/cli")
    set(CLAK_CLI_BIN "${CARGO_TARGET_DIR}/${CARGO_PROFILE}/clak")

    file(GLOB_RECURSE CLAK_CLI_SOURCES CONFIGURE_DEPENDS
        "${CLAK_CLI_DIR}/src/*"
        "${CLAK_CLI_DIR}/Cargo.toml"
    )

    file(GLOB_RECURSE CLAK_DIAG_SOURCES CONFIGURE_DEPENDS
        "${CMAKE_CURRENT_SOURCE_DIR}/diagnostics/src/*"
        "${CMAKE_CURRENT_SOURCE_DIR}/diagnostics/Cargo.toml"
    )

    add_custom_command(
        OUTPUT ${CLAK_CLI_BIN}
        COMMAND cargo build --profile ${CARGO_PROFILE}
            --manifest-path "${CMAKE_CURRENT_SOURCE_DIR}/Cargo.toml"
            --package clak
            --target-dir "${CARGO_TARGET_DIR}"
        WORKING_DIRECTORY ${CMAKE_CURRENT_SOURCE_DIR}
        DEPENDS ${CLAK_CLI_SOURCES} ${CLAK_DIAG_SOURCES}
        VERBATIM
    )
    add_custom_target(clak_cli_build ALL DEPENDS ${CLAK_CLI_BIN})
endif()

add_library(clak_rust_engine INTERFACE)
target_link_libraries(clak_rust_engine INTERFACE "${CLAK_ENGINE_LIB}")
add_dependencies(clak_rust_engine clak_engine_build)

set(CLAK_PLATFORM_SOURCES
    src/core/de/hyprland.cpp
    src/core/de/sway_niri.cpp
    src/core/de/gnome.cpp
    src/core/de/kde.cpp
    src/core/de/keyboard_settings.cpp
    src/core/apps/steam.cpp
    src/core/apps/wps.cpp
    src/core/apps/ide.cpp
    src/core/apps/terminal.cpp
    src/core/apps/browser.cpp
    src/core/apps/sites.cpp
    src/core/apps/modal_editor.cpp
    src/core/platform/window_tracker.cpp
    src/core/platform/x11_tracker.cpp
    src/core/platform/mouse_tracker.cpp
    src/core/platform/uinput.cpp
    src/core/platform/log.cpp
    src/core/platform/text_utils.cpp
    src/core/apps/app_profile.cpp
    src/core/ime/repeat_handler.cpp
    src/core/ime/modal_handler.cpp
    src/core/ime/surrounding_verifier.cpp
    src/core/ime/key_buffer.cpp
    src/core/ime/adaptive_pacing.cpp
    src/core/ime/caret_tracker.cpp
    src/core/ime/editor_context.cpp
)

add_library(clak_platform STATIC ${CLAK_PLATFORM_SOURCES})
set_target_properties(clak_platform PROPERTIES
    POSITION_INDEPENDENT_CODE ON
)
target_include_directories(clak_platform PUBLIC
    ${CMAKE_CURRENT_SOURCE_DIR}/src/core
    ${CMAKE_CURRENT_SOURCE_DIR}/engine
)
target_link_libraries(clak_platform PUBLIC
    clak_rust_engine
    input
    udev
    pthread
    dl
    m
    xcb
)

set(CLAK_SOURCES
    src/frontends/fcitx5/hotkey_handler.cpp
    src/frontends/fcitx5/state.cpp
    src/frontends/fcitx5/state_commands.cpp
    src/frontends/fcitx5/state_keys.cpp
    src/frontends/fcitx5/edit_scheduler.cpp
    src/frontends/fcitx5/uinput_timing.cpp
    src/frontends/fcitx5/engine.cpp
)

option(CLAK_WAYLAND_VK "Build experimental Fcitx5 Wayland virtual keyboard" ON)
if(CLAK_WAYLAND_VK AND PKG_CONFIG_FOUND)
    pkg_check_modules(CLAK_VK QUIET IMPORTED_TARGET wayland-client xkbcommon)
    find_program(CLAK_SCANNER wayland-scanner)
    find_path(CLAK_WL_MODULE fcitx-module/wayland/wayland_public.h PATH_SUFFIXES Fcitx5/Module)
    if(CLAK_VK_FOUND AND CLAK_SCANNER AND CLAK_WL_MODULE)
        set(VK_XML "${CMAKE_CURRENT_SOURCE_DIR}/src/frontends/fcitx5/protocols/virtual-keyboard-unstable-v1.xml")
        add_custom_command(OUTPUT clak-vk.h clak-vk.c
            COMMAND ${CLAK_SCANNER} client-header ${VK_XML} clak-vk.h
            COMMAND ${CLAK_SCANNER} private-code ${VK_XML} clak-vk.c
            DEPENDS ${VK_XML} VERBATIM)
        list(APPEND CLAK_SOURCES src/frontends/fcitx5/wayland_keyboard.cpp
            clak-vk.c clak-vk.h)
        set(CLAK_VK_LIB PkgConfig::CLAK_VK)
        add_compile_definitions(CLAK_HAVE_WAYLAND_VK)
    endif()
endif()

add_library(clak_core OBJECT ${CLAK_SOURCES})
set_target_properties(clak_core PROPERTIES
    POSITION_INDEPENDENT_CODE ON
)
set(FCITX5_MODULE_INCLUDE_DIRS "")
if(TARGET PkgConfig::Fcitx5Module)
    list(APPEND FCITX5_MODULE_INCLUDE_DIRS "$<TARGET_PROPERTY:PkgConfig::Fcitx5Module,INTERFACE_INCLUDE_DIRECTORIES>")
endif()
if(TARGET Fcitx5::Module::Clipboard)
    list(APPEND FCITX5_MODULE_INCLUDE_DIRS "$<TARGET_PROPERTY:Fcitx5::Module::Clipboard,INTERFACE_INCLUDE_DIRECTORIES>/..")
endif()
if(DEFINED FCITX_INSTALL_MODULE_HEADER_DIR)
    list(APPEND FCITX5_MODULE_INCLUDE_DIRS "${FCITX_INSTALL_MODULE_HEADER_DIR}/..")
endif()
if(DEFINED FCITX_INSTALL_INCLUDEDIR)
    list(APPEND FCITX5_MODULE_INCLUDE_DIRS "${FCITX_INSTALL_INCLUDEDIR}/Fcitx5/Module")
endif()
get_target_property(_fcitx5_core_incs Fcitx5::Core INTERFACE_INCLUDE_DIRECTORIES)
if(_fcitx5_core_incs)
    foreach(_inc ${_fcitx5_core_incs})
        list(APPEND FCITX5_MODULE_INCLUDE_DIRS "${_inc}/../Module")
    endforeach()
endif()

target_include_directories(clak_core PUBLIC
    ${CMAKE_CURRENT_BINARY_DIR}
    ${CMAKE_CURRENT_SOURCE_DIR}/src/frontends/fcitx5
    ${CMAKE_CURRENT_SOURCE_DIR}/src/core
    ${CMAKE_CURRENT_SOURCE_DIR}/engine
    ${FCITX5_MODULE_INCLUDE_DIRS}
    /usr/include/Fcitx5/Module
)
target_link_libraries(clak_core PUBLIC
    clak_platform
    ${CLAK_VK_LIB}
    Fcitx5::Core
)
if(TARGET PkgConfig::Fcitx5Module)
    target_link_libraries(clak_core PUBLIC PkgConfig::Fcitx5Module)
endif()

add_library(clak MODULE $<TARGET_OBJECTS:clak_core>)
set_target_properties(clak PROPERTIES
    OUTPUT_NAME "clak"
    PREFIX "lib"
    POSITION_INDEPENDENT_CODE ON
)
target_link_options(clak PRIVATE "-Wl,-exclude-libs,ALL")

target_include_directories(clak PRIVATE
    ${CMAKE_CURRENT_SOURCE_DIR}/src/frontends/fcitx5
    ${CMAKE_CURRENT_SOURCE_DIR}/src/core
    ${CMAKE_CURRENT_SOURCE_DIR}/engine
)

target_link_libraries(clak PRIVATE
    clak_platform
    ${CLAK_VK_LIB}
    Fcitx5::Core
)

option(ENABLE_IBUS "Build IBus frontend (ibus-engine-clak)" ON)
if(ENABLE_IBUS AND PKG_CONFIG_FOUND)
    pkg_check_modules(IBUS IMPORTED_TARGET ibus-1.0 glib-2.0 gio-2.0)
    if(IBUS_FOUND)
        add_executable(ibus-engine-clak
            src/frontends/ibus/ibus_runtime.cpp
            src/frontends/ibus/ibus_session.cpp
            src/frontends/ibus/ibus_engine.cpp
            src/frontends/ibus/main.cpp
        )
        target_include_directories(ibus-engine-clak PRIVATE
            ${CMAKE_CURRENT_SOURCE_DIR}/src/frontends/ibus
            ${CMAKE_CURRENT_SOURCE_DIR}/src/core
            ${CMAKE_CURRENT_SOURCE_DIR}/engine
        )
        target_link_libraries(ibus-engine-clak PRIVATE
            clak_platform
            PkgConfig::IBUS
        )
        set(CLAK_IBUS_EXEC "${CMAKE_INSTALL_FULL_BINDIR}/ibus-engine-clak --ibus")
        set(CLAK_GUI_EXEC "${CMAKE_INSTALL_FULL_BINDIR}/clak-gui")
        configure_file(
            "${CMAKE_CURRENT_SOURCE_DIR}/data/ibus/clak.xml.in"
            "${CMAKE_CURRENT_BINARY_DIR}/clak-ibus.xml"
            @ONLY
        )
        set(CLAK_IBUS_EXEC "$ENV{HOME}/.local/bin/ibus-engine-clak --ibus")
        set(CLAK_GUI_EXEC "$ENV{HOME}/.local/bin/clak-gui")
        configure_file(
            "${CMAKE_CURRENT_SOURCE_DIR}/data/ibus/clak.xml.in"
            "${CMAKE_CURRENT_BINARY_DIR}/clak-ibus-local.xml.in"
            @ONLY
        )
        file(GENERATE
            OUTPUT "${CMAKE_CURRENT_BINARY_DIR}/clak-ibus-local.xml"
            INPUT "${CMAKE_CURRENT_BINARY_DIR}/clak-ibus-local.xml.in"
        )
        install(TARGETS ibus-engine-clak DESTINATION "${CMAKE_INSTALL_BINDIR}")
        install(FILES "${CMAKE_CURRENT_BINARY_DIR}/clak-ibus.xml"
            DESTINATION "${CMAKE_INSTALL_DATADIR}/ibus/component"
            RENAME "clak.xml"
        )
    else()
        message(STATUS "ibus-1.0 / glib-2.0 not found; skipping ibus-engine-clak")
    endif()
endif()

configure_file(
    "${CMAKE_CURRENT_SOURCE_DIR}/data/clak-addon.conf.in"
    "${CMAKE_CURRENT_BINARY_DIR}/clak.conf"
    COPYONLY
)

file(GENERATE
    OUTPUT "${CMAKE_CURRENT_BINARY_DIR}/clak-local.conf"
    CONTENT "[Addon]\nName=Clak\nName[vi]=Bộ gõ tiếng Việt Clak\nComment=Fast and stable Vietnamese input method for Fcitx5\nCategory=InputMethod\nVersion=${PROJECT_VERSION}\nEnabled=True\nIcon=org.fcitx.Fcitx5.clak\nLibrary=$ENV{HOME}/.local/lib/fcitx5/libclak\nType=SharedLibrary\nOnDemand=True\nConfigurable=True\n[Dependencies]\n0=core:5.0.14\n"
)

install(TARGETS clak DESTINATION "${FCITX_INSTALL_ADDONDIR}")
if(TARGET clak_gui_build)
    install(PROGRAMS "${CLAK_UI_BIN}" DESTINATION "${CMAKE_INSTALL_BINDIR}")
    install(FILES "${CMAKE_CURRENT_SOURCE_DIR}/data/clak-gui.desktop" DESTINATION "${CMAKE_INSTALL_DATADIR}/applications")
endif()
if(TARGET clak_cli_build)
    install(PROGRAMS "${CLAK_CLI_BIN}" DESTINATION "${CMAKE_INSTALL_BINDIR}")
endif()
install(FILES "${CMAKE_CURRENT_BINARY_DIR}/clak.conf" DESTINATION "${FCITX_INSTALL_PKGDATADIR}/addon")
install(FILES "${CMAKE_CURRENT_SOURCE_DIR}/data/clak.conf" DESTINATION "${FCITX_INSTALL_PKGDATADIR}/inputmethod")
install(DIRECTORY "${CMAKE_CURRENT_SOURCE_DIR}/data/icons/" DESTINATION "${CMAKE_INSTALL_DATADIR}/icons")
install(FILES "${CMAKE_CURRENT_SOURCE_DIR}/data/99-uinput-clak.rules" DESTINATION "lib/udev/rules.d")
install(FILES "${CMAKE_CURRENT_SOURCE_DIR}/data/uinput-clak.conf" DESTINATION "lib/modules-load.d")

add_custom_target(install-user
    COMMAND ${CMAKE_COMMAND} -E make_directory "$ENV{HOME}/.local/lib/fcitx5"
    COMMAND ${CMAKE_COMMAND} -E make_directory "$ENV{HOME}/.local/share/fcitx5/addon"
    COMMAND ${CMAKE_COMMAND} -E make_directory "$ENV{HOME}/.local/share/fcitx5/inputmethod"
    COMMAND ${CMAKE_COMMAND} -E copy "$<TARGET_FILE:clak>" "$ENV{HOME}/.local/lib/fcitx5/libclak.so.tmp"
    COMMAND ${CMAKE_COMMAND} -E rename "$ENV{HOME}/.local/lib/fcitx5/libclak.so.tmp" "$ENV{HOME}/.local/lib/fcitx5/libclak.so"
    COMMAND ${CMAKE_COMMAND} -E copy "${CMAKE_CURRENT_BINARY_DIR}/clak-local.conf" "$ENV{HOME}/.local/share/fcitx5/addon/clak.conf.tmp"
    COMMAND ${CMAKE_COMMAND} -E rename "$ENV{HOME}/.local/share/fcitx5/addon/clak.conf.tmp" "$ENV{HOME}/.local/share/fcitx5/addon/clak.conf"
    COMMAND ${CMAKE_COMMAND} -E copy "${CMAKE_CURRENT_SOURCE_DIR}/data/clak.conf" "$ENV{HOME}/.local/share/fcitx5/inputmethod/clak.conf.tmp"
    COMMAND ${CMAKE_COMMAND} -E rename "$ENV{HOME}/.local/share/fcitx5/inputmethod/clak.conf.tmp" "$ENV{HOME}/.local/share/fcitx5/inputmethod/clak.conf"
    COMMAND ${CMAKE_COMMAND} -E copy_directory "${CMAKE_CURRENT_SOURCE_DIR}/data/icons/hicolor" "$ENV{HOME}/.local/share/icons/hicolor"
    COMMAND sh -c "gtk-update-icon-cache -f -t \"$ENV{HOME}/.local/share/icons/hicolor\" || true"
    DEPENDS clak
    VERBATIM
)
if(TARGET clak_gui_build)
    add_custom_command(TARGET install-user POST_BUILD
        COMMAND ${CMAKE_COMMAND} -E make_directory "$ENV{HOME}/.local/bin"
        COMMAND ${CMAKE_COMMAND} -E make_directory "$ENV{HOME}/.local/share/applications"
        COMMAND ${CMAKE_COMMAND} -E copy "${CLAK_UI_BIN}" "$ENV{HOME}/.local/bin/clak-gui"
        COMMAND ${CMAKE_COMMAND} -E copy "${CMAKE_CURRENT_SOURCE_DIR}/data/clak-gui.desktop" "$ENV{HOME}/.local/share/applications/clak-gui.desktop"
        COMMAND sed -i "s#^Exec=.*#Exec=$ENV{HOME}/.local/bin/clak-gui#" "$ENV{HOME}/.local/share/applications/clak-gui.desktop"
        COMMAND update-desktop-database "$ENV{HOME}/.local/share/applications"
        VERBATIM
    )
    add_dependencies(install-user clak_gui_build)
endif()
if(TARGET clak_cli_build)
    add_custom_command(TARGET install-user POST_BUILD
        COMMAND ${CMAKE_COMMAND} -E make_directory "$ENV{HOME}/.local/bin"
        COMMAND ${CMAKE_COMMAND} -E copy "${CLAK_CLI_BIN}" "$ENV{HOME}/.local/bin/clak"
        VERBATIM
    )
    add_dependencies(install-user clak_cli_build)
endif()
if(TARGET ibus-engine-clak)
    add_custom_command(TARGET install-user POST_BUILD
        COMMAND ${CMAKE_COMMAND} -E make_directory "$ENV{HOME}/.local/bin"
        COMMAND ${CMAKE_COMMAND} -E make_directory "$ENV{HOME}/.local/share/ibus/component"
        COMMAND ${CMAKE_COMMAND} -E copy "$<TARGET_FILE:ibus-engine-clak>" "$ENV{HOME}/.local/bin/ibus-engine-clak"
        COMMAND ${CMAKE_COMMAND} -E copy "${CMAKE_CURRENT_BINARY_DIR}/clak-ibus-local.xml" "$ENV{HOME}/.local/share/ibus/component/clak.xml"
        VERBATIM
    )
    add_dependencies(install-user ibus-engine-clak)
endif()

include(CTest)
if(BUILD_TESTING)
    find_package(GTest QUIET)
    if(GTest_FOUND)
        add_subdirectory(src/tests)
    else()
        message(STATUS "GTest not found; C++ unit tests will not be built")
    endif()
endif()
