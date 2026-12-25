cmake_minimum_required(VERSION 3.20)
set(TARGET xmouse)
if(NOT CMAKE_TOOLCHAIN_FILE AND NOT DEFINED CMAKE_CXX_COMPILER)
    set(CMAKE_CXX_COMPILER clang++) # A toolchain (ex: cmake/toolchain/mingw-w64.cmake) or -DCMAKE_CXX_COMPILER wins
endif()
project(${TARGET} VERSION 1.0.21 LANGUAGES CXX)

# =========================
# Options
# =========================
# Project kind: defaults of the package content options below (each one can still be forced with -D...=ON/OFF)
#   binary      -> XMOUSE_PACKAGE_BIN=ON  XMOUSE_PACKAGE_LIB=OFF XMOUSE_PACKAGE_DEV=OFF (executable only)
#   library     -> XMOUSE_PACKAGE_BIN=OFF XMOUSE_PACKAGE_LIB=ON  XMOUSE_PACKAGE_DEV=ON  (.a / .so + headers + CMake config)
#   header-only -> XMOUSE_PACKAGE_BIN=OFF XMOUSE_PACKAGE_LIB=OFF XMOUSE_PACKAGE_DEV=ON  (headers + CMake config only)
# A binary can also ship its library and its headers: -DXMOUSE_PACKAGE_LIB=ON -DXMOUSE_PACKAGE_DEV=ON
set(XMOUSE_KIND "binary" CACHE STRING "Project kind: binary, library, header-only")
set_property(CACHE XMOUSE_KIND PROPERTY STRINGS binary library header-only)
if(XMOUSE_KIND STREQUAL "binary")
    set(KIND_BIN ON)
    set(KIND_LIB OFF)
    set(KIND_DEV OFF)
elseif(XMOUSE_KIND STREQUAL "library")
    set(KIND_BIN OFF)
    set(KIND_LIB ON)
    set(KIND_DEV ON)
elseif(XMOUSE_KIND STREQUAL "header-only")
    set(KIND_BIN OFF)
    set(KIND_LIB OFF)
    set(KIND_DEV ON)
else()
    message(FATAL_ERROR "Unknown XMOUSE_KIND '${XMOUSE_KIND}' (binary, library, header-only)")
endif()

# Package content (what is built, installed and packaged)
option(XMOUSE_PACKAGE_BIN "Build and package the executable (xmouse-op / -db / -as)" ${KIND_BIN})
option(XMOUSE_PACKAGE_LIB "Build and package the library (lib<name>-op / -db / -as)" ${KIND_LIB})
option(XMOUSE_PACKAGE_DEV "Package the public headers and the CMake config (lib<name>-dev)" ${KIND_DEV})
option(XMOUSE_SHARED_LIB "Shared library (.so / .dll) instead of a static one (.a)" OFF)

# Package building (set by the package_release target)
option(XMOUSE_DEV_PACKAGE "Build development package only" OFF)
option(XMOUSE_PACKAGE "Build global package" OFF)
option(XMOUSE_STABLE_RELEASE "Channel as stable release" OFF)
option(BUILD_TESTS "Build unit tests" OFF)

if(NOT XMOUSE_PACKAGE_BIN AND NOT XMOUSE_PACKAGE_LIB AND NOT XMOUSE_PACKAGE_DEV)
    message(FATAL_ERROR "Nothing to build: enable XMOUSE_PACKAGE_BIN, XMOUSE_PACKAGE_LIB or XMOUSE_PACKAGE_DEV")
endif()

# Target names: the executable keeps the project name, the library gets '_lib' only when both exist
if(XMOUSE_PACKAGE_BIN)
    set(TARGET_LIB ${TARGET}_lib)
else()
    set(TARGET_LIB ${TARGET})
endif()
string(REGEX REPLACE "^lib" "" LIB_NAME ${TARGET}) # lib<name>.a, never liblib<name>.a

# Package names: lower case and '-' instead of '_' (Debian / Arch naming), ex: My_Lib -> my-lib, libmy-lib
string(TOLOWER "${TARGET}" PACKAGE_TARGET)
string(REPLACE "_" "-" PACKAGE_TARGET "${PACKAGE_TARGET}")
string(REGEX REPLACE "^lib" "" PACKAGE_LIB_TARGET "${PACKAGE_TARGET}")

# =========================
# Compilateur & Standard
# =========================
set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)
set(CMAKE_RUNTIME_OUTPUT_DIRECTORY ${CMAKE_SOURCE_DIR}) # TARGET destination
set(CMAKE_POSITION_INDEPENDENT_CODE ON) # Moderne compilation -fPIE

# =========================
# Requirement
# =========================
set(LIBUTILS_VERSION 5.0.0) # Minimal libutils (its own major only: 5.x, Windows packages mingw64-libutils*)
find_package(utils ${LIBUTILS_VERSION} CONFIG REQUIRED) # Check utils dependencies existance
find_package(PkgConfig REQUIRED)
find_package(Python3 REQUIRED) # Used for the special dependencie
find_package(Qt6 6.4 REQUIRED COMPONENTS Core Gui Widgets Network) # QSslServer since 6.4
find_package(OpenSSL 3.2 REQUIRED) # Argon2id, ML-KEM hybrid TLS 1.3 groups
find_package(Threads REQUIRED)
set(CMAKE_AUTOMOC ON) # Q_OBJECT classes (headers added to the targets below)
set(CMAKE_AUTORCC ON) # web client + android app embedded in the binary

# Optional backends (detected, never required)
set(XMOUSE_HAS_DBUS OFF)
set(XMOUSE_HAS_XTEST OFF)
if(UNIX AND NOT APPLE)
    find_package(Qt6 QUIET COMPONENTS DBus) # xdg-desktop-portal InputCapture (Wayland edges), libei loaded at run time
    if(Qt6DBus_FOUND)
        set(XMOUSE_HAS_DBUS ON)
    endif()
    pkg_check_modules(XTEST QUIET IMPORTED_TARGET xtst x11) # X11 input injection (uinput otherwise)
    if(XTEST_FOUND)
        set(XMOUSE_HAS_XTEST ON)
    endif()
endif()
message(STATUS "xmouse backends: dbus=${XMOUSE_HAS_DBUS} xtest=${XMOUSE_HAS_XTEST}")
find_program(CCACHE_PROGRAM ccache) # Used for cache during compilation
if (CCACHE_PROGRAM)
    set(CMAKE_CXX_COMPILER_LAUNCHER ${CCACHE_PROGRAM})
endif()

# =========================
# Warnings
# =========================
add_compile_options(
    -W
    -Wall
    -Wextra
    -Wpedantic
    -Wunused-parameter
    -Wshadow
    -Wuninitialized
)

# =========================
# Sources
# =========================
# Executable only (never in the library)
set(SRC
    # Entry
    src/xmouse/app/main.cpp
)

# Windows: the icon and the version of xmouse.exe (resource compiled by windres)
if(WIN32)
    enable_language(RC)
    configure_file(${CMAKE_SOURCE_DIR}/packaging/windows/xmouse.rc.in ${CMAKE_BINARY_DIR}/xmouse.rc @ONLY)
    list(APPEND SRC ${CMAKE_BINARY_DIR}/xmouse.rc)
endif()

# Shared by the executable and the library (the <name>_lib target when both exist)
set(SRC_SHARED
    # Entry
    src/xmouse/app/Node-init.cpp

    # Main
    src/xmouse/app/Node.cpp

    ## Core (sub-part: core)
    src/xmouse/core/Config.cpp
    src/xmouse/core/AuditLog.cpp
    src/xmouse/core/State.cpp
    src/xmouse/core/layout/Layout.cpp
    src/xmouse/core/layout/Routing.cpp
    src/xmouse/core/hub/Hub.cpp
    src/xmouse/core/hub/sync.cpp
    src/xmouse/core/hub/network.cpp
    src/xmouse/core/hub/layout.cpp
    src/xmouse/core/hub/links.cpp
    src/xmouse/core/hub/cursor.cpp
    src/xmouse/core/hub/keys.cpp
    src/xmouse/core/hub/presence.cpp
    src/xmouse/core/hub/pad_cursor.cpp
    src/xmouse/core/hub/foreign.cpp
    src/xmouse/core/hub/route.cpp
    src/xmouse/core/hub/files.cpp
    src/xmouse/core/hub/pads.cpp
    src/xmouse/core/hub/windows.cpp

    ## Security (sub-part: security)
    src/xmouse/security/Crypto.cpp
    src/xmouse/security/Certificate.cpp
    src/xmouse/security/PairingCode.cpp
    src/xmouse/security/Group.cpp

    ## Network (sub-part: net)
    src/xmouse/net/link/Protocol.cpp
    src/xmouse/net/web/WebSocket.cpp
    src/xmouse/net/link/Datagrams.cpp
    src/xmouse/net/web/Server.cpp
    src/xmouse/net/web/Exposure.cpp
    src/xmouse/net/link/Peer.cpp
    src/xmouse/net/link/Mesh.cpp

    ## Platform (sub-part: platform)
    src/xmouse/desktop/input/InputInjector.cpp
    src/xmouse/desktop/input/Keymap.cpp
    src/xmouse/desktop/Clipboard.cpp
    src/xmouse/desktop/input/InputCapture.cpp
    src/xmouse/desktop/input/GrabCapture.cpp
    src/xmouse/desktop/window/WindowSharing.cpp

    ## Interface (sub-part: ui)
    src/xmouse/ui/Ui.cpp
    src/xmouse/ui/gui/theme/Theme.cpp
    src/xmouse/ui/gui/theme/style.cpp
    src/xmouse/ui/gui/theme/keyboard.cpp
    src/xmouse/ui/gui/theme/icons.cpp
    src/xmouse/ui/gui/Overlay.cpp
    src/xmouse/ui/gui/LayoutView.cpp
    src/xmouse/ui/gui/WindowViewer.cpp
    src/xmouse/ui/gui/DropShelf.cpp
    src/xmouse/ui/gui/window/MainWindow.cpp
    src/xmouse/ui/gui/window/widgets.cpp
    src/xmouse/ui/gui/window/network.cpp
    src/xmouse/ui/gui/window/layout.cpp
    src/xmouse/ui/gui/window/activity.cpp
    src/xmouse/ui/gui/window/settings.cpp
    src/xmouse/ui/gui/window/tray.cpp
    src/xmouse/ui/gui/window/pairing.cpp
    src/xmouse/ui/tty/Tui.cpp
    src/xmouse/ui/tty/LineReader.cpp

    ## Third party (sub-part: third_party)
    third_party/qrcodegen/qrcodegen.cpp
)

# One platform only (selected here, never wrapped in an #ifdef)
set(SRC_LINUX
    src/xmouse/platform/linux/UInputInjector.cpp
    src/xmouse/platform/linux/XkbLayout.cpp
)
set(SRC_DBUS
    src/xmouse/platform/linux/PortalCapture.cpp
    src/xmouse/platform/linux/ShellCapture.cpp
    src/xmouse/platform/linux/ShellWindows.cpp
    ${CMAKE_SOURCE_DIR}/include/xmouse/platform/linux/PortalCapture.hpp # Q_OBJECT (moc)
    ${CMAKE_SOURCE_DIR}/include/xmouse/platform/linux/ShellCapture.hpp # Q_OBJECT (moc)
)
set(SRC_XTEST
    src/xmouse/platform/linux/XTestInjector.cpp
    src/xmouse/platform/linux/X11Windows.cpp
)
set(SRC_WINDOWS
    src/xmouse/platform/windows/SendInputInjector.cpp
    src/xmouse/platform/windows/HookCapture.cpp
    src/xmouse/platform/windows/WinWindows.cpp
    ${CMAKE_SOURCE_DIR}/include/xmouse/platform/windows/HookCapture.hpp # Q_OBJECT (moc)
)
set(SRC_MACOS
    src/xmouse/platform/macos/MacCapture.cpp
    src/xmouse/platform/macos/MacInjector.cpp
    src/xmouse/platform/macos/MacKeymap.cpp
    ${CMAKE_SOURCE_DIR}/include/xmouse/platform/macos/MacCapture.hpp # Q_OBJECT (moc)
)
if(WIN32)
    list(APPEND SRC_SHARED ${SRC_WINDOWS})
elseif(APPLE)
    list(APPEND SRC_SHARED ${SRC_MACOS})
else()
    list(APPEND SRC_SHARED ${SRC_LINUX})
    if(XMOUSE_HAS_DBUS)
        list(APPEND SRC_SHARED ${SRC_DBUS})
    endif()
    if(XMOUSE_HAS_XTEST)
        list(APPEND SRC_SHARED ${SRC_XTEST})
    endif()
endif()

# Headers of the Q_OBJECT classes: given to the targets so that AUTOMOC finds them (include/ and src/ are split)
set(HDR_MOC
    ${CMAKE_SOURCE_DIR}/include/xmouse/core/AuditLog.hpp
    ${CMAKE_SOURCE_DIR}/include/xmouse/core/hub/Hub.hpp
    ${CMAKE_SOURCE_DIR}/include/xmouse/net/link/Peer.hpp
    ${CMAKE_SOURCE_DIR}/include/xmouse/net/link/Mesh.hpp
    ${CMAKE_SOURCE_DIR}/include/xmouse/desktop/input/IInputCapture.hpp
    ${CMAKE_SOURCE_DIR}/include/xmouse/desktop/input/GrabCapture.hpp
    ${CMAKE_SOURCE_DIR}/include/xmouse/net/web/Exposure.hpp
    ${CMAKE_SOURCE_DIR}/include/xmouse/net/web/Server.hpp
    ${CMAKE_SOURCE_DIR}/include/xmouse/net/web/WebSocket.hpp
    ${CMAKE_SOURCE_DIR}/include/xmouse/net/link/Datagrams.hpp
    ${CMAKE_SOURCE_DIR}/include/xmouse/desktop/Clipboard.hpp
    ${CMAKE_SOURCE_DIR}/include/xmouse/security/PairingCode.hpp
    ${CMAKE_SOURCE_DIR}/include/xmouse/ui/gui/Overlay.hpp
    ${CMAKE_SOURCE_DIR}/include/xmouse/ui/gui/LayoutView.hpp
    ${CMAKE_SOURCE_DIR}/include/xmouse/ui/gui/WindowViewer.hpp
    ${CMAKE_SOURCE_DIR}/include/xmouse/ui/gui/DropShelf.hpp
    ${CMAKE_SOURCE_DIR}/include/xmouse/ui/gui/window/MainWindow.hpp
    ${CMAKE_SOURCE_DIR}/include/xmouse/ui/tty/Tui.hpp
)
list(APPEND SRC_SHARED ${HDR_MOC})

# Embedded resources: web client (web/) + android application (android/build/xmouse.apk when built) + icon
file(GLOB_RECURSE WEB_FILES CONFIGURE_DEPENDS RELATIVE ${CMAKE_SOURCE_DIR} ${CMAKE_SOURCE_DIR}/web/*)
set(QRC_CONTENT "<RCC>\n    <qresource prefix=\"/\">\n")
foreach(web_file ${WEB_FILES})
    string(APPEND QRC_CONTENT "        <file alias=\"${web_file}\">${CMAKE_SOURCE_DIR}/${web_file}</file>\n")
endforeach()
if(EXISTS ${CMAKE_SOURCE_DIR}/android/build/xmouse.apk)
    string(APPEND QRC_CONTENT "        <file alias=\"android/xmouse.apk\">${CMAKE_SOURCE_DIR}/android/build/xmouse.apk</file>\n")
    string(APPEND QRC_CONTENT "        <file alias=\"android/version.txt\">${CMAKE_SOURCE_DIR}/android/build/version.txt</file>\n")
endif()
string(APPEND QRC_CONTENT "        <file alias=\"icons/xmouse.svg\">${CMAKE_SOURCE_DIR}/docs/logo.svg</file>\n")
string(APPEND QRC_CONTENT "    </qresource>\n</RCC>\n")
file(CONFIGURE OUTPUT ${CMAKE_BINARY_DIR}/xmouse.qrc CONTENT "${QRC_CONTENT}")
list(APPEND SRC_SHARED ${CMAKE_BINARY_DIR}/xmouse.qrc)

# Library: compiled (.a / .so), or INTERFACE when only the headers are shipped (header-only)
if(XMOUSE_PACKAGE_LIB)
    if(XMOUSE_SHARED_LIB)
        add_library(${TARGET_LIB} SHARED ${SRC_SHARED})
    else()
        add_library(${TARGET_LIB} STATIC ${SRC_SHARED})
    endif()
elseif(NOT XMOUSE_PACKAGE_BIN)
    add_library(${TARGET_LIB} INTERFACE)
endif()

# Executable: linked on the library when it exists, else built from the same sources
if(XMOUSE_PACKAGE_BIN)
    if(XMOUSE_PACKAGE_LIB)
        add_executable(${TARGET} ${SRC})
    else()
        add_executable(${TARGET} ${SRC} ${SRC_SHARED})
    endif()
endif()

# Compiled targets (modes, includes, exception header)
set(COMPILED_TARGETS "")
if(XMOUSE_PACKAGE_BIN)
    list(APPEND COMPILED_TARGETS ${TARGET})
endif()
if(XMOUSE_PACKAGE_LIB)
    list(APPEND COMPILED_TARGETS ${TARGET_LIB})
endif()

# =========================
# Special Targets
# =========================
file(GLOB_RECURSE EXCEPTION_CONFIG_FILES
    CONFIGURE_DEPENDS
    "${CMAKE_SOURCE_DIR}/cmake/config/exceptions/*.json"
)
# In include/<name>/exception: a path of its own once installed (several projects can be installed side by side)
set(GENERATED_EXCEPTION_DIR "${CMAKE_SOURCE_DIR}/include/${TARGET}/exception")
set(GENERATED_EXCEPTION_HEADER
    "${GENERATED_EXCEPTION_DIR}/generated_external_exception_header.hpp"
)
add_custom_command(
    OUTPUT ${GENERATED_EXCEPTION_HEADER}
    COMMAND ${Python3_EXECUTABLE} ${CMAKE_SOURCE_DIR}/cmake/scripts/generate_exception_header.py
    WORKING_DIRECTORY ${CMAKE_SOURCE_DIR}
    DEPENDS ${EXCEPTION_CONFIG_FILES} ${CMAKE_SOURCE_DIR}/cmake/scripts/generate_exception_header.py
    COMMENT "Generating exception header (config changed)"
    VERBATIM
)
add_custom_target(generated_external_exception_header ALL # ALL: also generated for a header-only project
    DEPENDS ${GENERATED_EXCEPTION_HEADER}
)

# =========================
# Release (build Debug, Asan & Optimized)
# =========================
# One job per core: a bare --parallel is an unlimited 'make -j' (every file compiled at once, out of memory)
cmake_host_system_information(RESULT JOBS QUERY NUMBER_OF_LOGICAL_CORES)
# Asan: not with MinGW (Windows packages mingw64-*, built with the MinGW toolchain)
set(RELEASE_ASAN_COMMANDS "")
set(INSTALL_ASAN_COMMANDS "")
set(PACKAGE_ASAN_COMMANDS "")
if(NOT WIN32)
    list(APPEND RELEASE_ASAN_COMMANDS
        COMMAND ${CMAKE_COMMAND} -S ${CMAKE_SOURCE_DIR} -B ${CMAKE_BINARY_DIR} -DCMAKE_BUILD_TYPE=Asan
        COMMAND ${CMAKE_COMMAND} --build ${CMAKE_BINARY_DIR} --parallel ${JOBS}
    )
    list(APPEND INSTALL_ASAN_COMMANDS
        COMMAND ${CMAKE_COMMAND} -S ${CMAKE_SOURCE_DIR} -B ${CMAKE_BINARY_DIR} -DCMAKE_BUILD_TYPE=Asan
        COMMAND ${CMAKE_COMMAND} --build ${CMAKE_BINARY_DIR} --target install --parallel ${JOBS}
    )
    list(APPEND PACKAGE_ASAN_COMMANDS
        COMMAND ${CMAKE_COMMAND} -S ${CMAKE_SOURCE_DIR} -B ${CMAKE_BINARY_DIR} -DCMAKE_BUILD_TYPE=Asan -DXMOUSE_DEV_PACKAGE=OFF -DXMOUSE_PACKAGE=OFF
        COMMAND ${CMAKE_COMMAND} --build ${CMAKE_BINARY_DIR} --target package --parallel ${JOBS}
    )
endif()

add_custom_target(release
    COMMAND ${CMAKE_COMMAND} -S ${CMAKE_SOURCE_DIR} -B ${CMAKE_BINARY_DIR} -DCMAKE_BUILD_TYPE=Debug
    COMMAND ${CMAKE_COMMAND} --build ${CMAKE_BINARY_DIR} --parallel ${JOBS}
    ${RELEASE_ASAN_COMMANDS}
    COMMAND ${CMAKE_COMMAND} -S ${CMAKE_SOURCE_DIR} -B ${CMAKE_BINARY_DIR} -DCMAKE_BUILD_TYPE=Optimized
    COMMAND ${CMAKE_COMMAND} --build ${CMAKE_BINARY_DIR} --parallel ${JOBS}
    COMMENT "Building the debug versions Debug & Asan (lib${LIB_NAME}_debug.a, lib${LIB_NAME}_asan.a) and the Optimized one (lib${LIB_NAME}.a; the executable at the root is the last one built), no Asan with MinGW"
    VERBATIM
)
add_custom_target(install_release
    COMMAND ${CMAKE_COMMAND} -S ${CMAKE_SOURCE_DIR} -B ${CMAKE_BINARY_DIR} -DCMAKE_BUILD_TYPE=Debug
    COMMAND ${CMAKE_COMMAND} --build ${CMAKE_BINARY_DIR} --target install --parallel ${JOBS}
    ${INSTALL_ASAN_COMMANDS}
    COMMAND ${CMAKE_COMMAND} -S ${CMAKE_SOURCE_DIR} -B ${CMAKE_BINARY_DIR} -DCMAKE_BUILD_TYPE=Optimized
    COMMAND ${CMAKE_COMMAND} --build ${CMAKE_BINARY_DIR} --target install --parallel ${JOBS}
    COMMENT "Installing the debug versions Debug & Asan and the Optimized one (the executable: Optimized only, same path), no Asan with MinGW"
    VERBATIM
)

# Packages: one build per variant (-db, -as, -op: executable and/or library), then the headers (-dev*) and the global one
set(PACKAGE_VARIANT_COMMANDS "")
set(PACKAGE_DEV_COMMANDS "")
if(COMPILED_TARGETS)
    list(APPEND PACKAGE_VARIANT_COMMANDS
        COMMAND ${CMAKE_COMMAND} -S ${CMAKE_SOURCE_DIR} -B ${CMAKE_BINARY_DIR} -DCMAKE_BUILD_TYPE=Debug -DXMOUSE_DEV_PACKAGE=OFF -DXMOUSE_PACKAGE=OFF
        COMMAND ${CMAKE_COMMAND} --build ${CMAKE_BINARY_DIR} --target package --parallel ${JOBS}
        ${PACKAGE_ASAN_COMMANDS}
        COMMAND ${CMAKE_COMMAND} -S ${CMAKE_SOURCE_DIR} -B ${CMAKE_BINARY_DIR} -DCMAKE_BUILD_TYPE=Optimized -DXMOUSE_DEV_PACKAGE=OFF -DXMOUSE_PACKAGE=OFF
        COMMAND ${CMAKE_COMMAND} --build ${CMAKE_BINARY_DIR} --target package --parallel ${JOBS}
    )
endif()
if(XMOUSE_PACKAGE_DEV)
    list(APPEND PACKAGE_DEV_COMMANDS
        COMMAND ${CMAKE_COMMAND} -S ${CMAKE_SOURCE_DIR} -B ${CMAKE_BINARY_DIR} -DCMAKE_BUILD_TYPE=Optimized -DXMOUSE_DEV_PACKAGE=ON -DXMOUSE_PACKAGE=OFF
        COMMAND ${CMAKE_COMMAND} --build ${CMAKE_BINARY_DIR} --target package --parallel ${JOBS}
    )
endif()

add_custom_target(package_release
    ${PACKAGE_VARIANT_COMMANDS}
    ${PACKAGE_DEV_COMMANDS}
    COMMAND ${CMAKE_COMMAND} -S ${CMAKE_SOURCE_DIR} -B ${CMAKE_BINARY_DIR} -DCMAKE_BUILD_TYPE=Optimized -DXMOUSE_DEV_PACKAGE=OFF -DXMOUSE_PACKAGE=ON
    COMMAND ${CMAKE_COMMAND} --build ${CMAKE_BINARY_DIR} --target package --parallel ${JOBS}
    COMMENT "Building the packages: the variants -db, -as, -op (executable and/or library), the headers -dev* and the global one, mingw64-* without Asan with the MinGW toolchain"
    VERBATIM
)

# =========================
# Dependencies
# =========================
foreach(target ${COMPILED_TARGETS})
    target_include_directories(${target} PRIVATE ${GENERATED_EXCEPTION_DIR} third_party)
    target_include_directories(${target} SYSTEM PRIVATE third_party/libei) # <libei.h>: libei is loaded at run time
    add_dependencies(${target} generated_external_exception_header)
endforeach()
set(XMOUSE_LIBS
    utils::utils
    Qt6::Core
    Qt6::Gui
    Qt6::Widgets
    Qt6::Network
    OpenSSL::SSL
    OpenSSL::Crypto
    Threads::Threads
)
if(XMOUSE_HAS_DBUS)
    list(APPEND XMOUSE_LIBS Qt6::DBus ${CMAKE_DL_LIBS}) # dlopen of libei.so.1
endif()
if(XMOUSE_HAS_XTEST)
    list(APPEND XMOUSE_LIBS PkgConfig::XTEST)
endif()
if(WIN32)
    list(APPEND XMOUSE_LIBS user32 gdi32 advapi32 ws2_32 iphlpapi)
elseif(APPLE)
    list(APPEND XMOUSE_LIBS "-framework ApplicationServices" "-framework CoreFoundation" "-framework Carbon") # event tap, CGEvent, Accessibility, the keyboard layout
endif()
set(XMOUSE_DEFINITIONS
    $<$<BOOL:${XMOUSE_HAS_DBUS}>:XMOUSE_HAS_DBUS>
    $<$<BOOL:${XMOUSE_HAS_XTEST}>:XMOUSE_HAS_XTEST>
    XMOUSE_VERSION="${PROJECT_VERSION}"
    $<$<BOOL:${WIN32}>:WIN32_LEAN_AND_MEAN> # no winioctl.h (its _unused member clashes with libutils)
    $<$<BOOL:${WIN32}>:NOMINMAX> # std::min / std::max
)
if(XMOUSE_PACKAGE_LIB)
    target_link_libraries(${TARGET_LIB} PUBLIC ${XMOUSE_LIBS}) # The users of the library need libutils too
    target_compile_definitions(${TARGET_LIB} PUBLIC ${XMOUSE_DEFINITIONS})
endif()
if(XMOUSE_PACKAGE_BIN)
    if(XMOUSE_PACKAGE_LIB)
        target_link_libraries(${TARGET} PRIVATE ${TARGET_LIB})
    else()
        target_link_libraries(${TARGET} PRIVATE ${XMOUSE_LIBS})
    endif()
    target_compile_definitions(${TARGET} PRIVATE ${XMOUSE_DEFINITIONS})
    if(WIN32)
        target_link_options(${TARGET} PRIVATE -static-libgcc -static-libstdc++) # Qt stays in its dll (shipped next to the .exe)
        set_target_properties(${TARGET} PROPERTIES WIN32_EXECUTABLE OFF) # console kept: tty mode, --help
    endif()
endif()
if(TARGET ${TARGET_LIB} AND NOT XMOUSE_PACKAGE_LIB)
    target_link_libraries(${TARGET_LIB} INTERFACE utils::utils) # header-only
endif()

# Unit tests (after the libraries and definitions: they link the same ones)
if(BUILD_TESTS)
    enable_testing()
    add_subdirectory(tests)
endif()

# =========================
# Includes
# =========================
if(XMOUSE_PACKAGE_BIN)
    target_include_directories(${TARGET} PRIVATE include)
endif()
if(TARGET ${TARGET_LIB})
    if(XMOUSE_PACKAGE_LIB)
        set(INCLUDE_SCOPE PUBLIC)
    else()
        set(INCLUDE_SCOPE INTERFACE)
    endif()
    target_include_directories(${TARGET_LIB} ${INCLUDE_SCOPE}
        $<BUILD_INTERFACE:${CMAKE_CURRENT_SOURCE_DIR}/include>
        $<INSTALL_INTERFACE:${CMAKE_INSTALL_INCLUDEDIR}>
    )
endif()

# =========================
# Modes
# =========================
if(XMOUSE_PACKAGE_LIB)
    set_target_properties(${TARGET_LIB} PROPERTIES
        OUTPUT_NAME "${LIB_NAME}$<$<CONFIG:Debug>:_debug>$<$<CONFIG:Asan>:_asan>"
        EXPORT_NAME ${TARGET} # find_package(xmouse): xmouse::xmouse
    )
endif()

foreach(target ${COMPILED_TARGETS})
    if(WIN32)
        # MinGW: no AddressSanitizer (Asan = Debug), no PLT (not ELF)
        target_compile_options(${target} PRIVATE
            $<$<CONFIG:Debug,Asan>:-g -ggdb3>
            $<$<CONFIG:Optimized>:-O3 -ffast-math -funroll-loops -pipe -DNDEBUG>
        )
    else()
        # No -march=native: the executable and the library are distributed (packages)
        target_compile_options(${target} PRIVATE
            $<$<CONFIG:Debug>:-g -ggdb3>
            $<$<CONFIG:Asan>:-fsanitize=address -fno-omit-frame-pointer -g -ggdb3>
            $<$<CONFIG:Optimized>:-O3 -ffast-math -funroll-loops -fno-plt -pipe -DNDEBUG>
        )
        target_link_options(${target} PRIVATE
            $<$<CONFIG:Asan>:-fsanitize=address>
        )
    endif()
endforeach()

# =========================
# Installation
# =========================
if(NOT XMOUSE_PACKAGE)
include(GNUInstallDirs) # load variable used for installation
include(CMakePackageConfigHelpers)

# Executable (component bin): Optimized only, same path for every variant (packages in conflict)
if(XMOUSE_PACKAGE_BIN)
    install(TARGETS ${TARGET}
        RUNTIME DESTINATION ${CMAKE_INSTALL_BINDIR} COMPONENT bin
    )

    # GNOME Shell extension (Wayland edges without the portal dialog), enabled by the user: gnome-extensions enable xmouse@tsukini22.github.io
    if(UNIX AND NOT APPLE)
        install(DIRECTORY ${CMAKE_SOURCE_DIR}/gnome-extension/xmouse@tsukini22.github.io
            DESTINATION ${CMAKE_INSTALL_DATADIR}/gnome-shell/extensions
            COMPONENT bin
        )
    endif()
endif()

# Library (component lib) and its export (component headers: find_package(xmouse CONFIG REQUIRED))
if(TARGET ${TARGET_LIB})
    install(TARGETS ${TARGET_LIB}
        EXPORT ${TARGET}Targets
        ARCHIVE DESTINATION ${CMAKE_INSTALL_LIBDIR} COMPONENT lib
        LIBRARY DESTINATION ${CMAKE_INSTALL_LIBDIR} COMPONENT lib
        RUNTIME DESTINATION ${CMAKE_INSTALL_BINDIR} COMPONENT lib
        INCLUDES DESTINATION ${CMAKE_INSTALL_INCLUDEDIR}
    )
endif()

if(XMOUSE_PACKAGE_DEV)
    # license
    install(
        FILES ${CMAKE_SOURCE_DIR}/LICENSE
        DESTINATION ${CMAKE_INSTALL_DATADIR}/licenses/${TARGET}
        COMPONENT headers
    )

    # header
    install(DIRECTORY include/
        DESTINATION ${CMAKE_INSTALL_INCLUDEDIR}
        COMPONENT headers
        PATTERN "*.in" EXCLUDE
    )

    # CMake setup for find_package(xmouse CONFIG REQUIRED): only with a library target to export
    if(TARGET ${TARGET_LIB})
        set(CONFIG_INSTALL_DIR
            ${CMAKE_INSTALL_LIBDIR}/cmake/${TARGET}
        )

        install(EXPORT ${TARGET}Targets
            FILE ${TARGET}Targets.cmake
            NAMESPACE ${TARGET}::
            DESTINATION ${CONFIG_INSTALL_DIR}
        )

        # Not SECURE!!!!!!!!!! Depends on the 'CMakeFiles/Export' path (one config file per variant: -dev-db, -dev-as, -dev-op)
        # Fuck EXPORT, Fuck Export/<hash>/, Fuck!!!!!!
        set(EXPORT_PATH "CMakeFiles/Export")
        if(XMOUSE_DEV_PACKAGE)
            # main-headers
            file(GLOB_RECURSE XMOUSE_EXPORT_FILES "${CMAKE_BINARY_DIR}/${EXPORT_PATH}/*/${TARGET}Targets.cmake")
            install(
                FILES ${XMOUSE_EXPORT_FILES}
                DESTINATION ${CONFIG_INSTALL_DIR}
                COMPONENT headers
            )

            # sub-headers (compiled library only: an INTERFACE library has no per-config file)
            if(XMOUSE_PACKAGE_LIB)
                file(GLOB_RECURSE XMOUSE_EXPORT_FILES "${CMAKE_BINARY_DIR}/${EXPORT_PATH}/*/${TARGET}Targets-debug.cmake")
                install(
                    FILES ${XMOUSE_EXPORT_FILES}
                    DESTINATION ${CONFIG_INSTALL_DIR}
                    COMPONENT headers-db
                )
                file(GLOB_RECURSE XMOUSE_EXPORT_FILES "${CMAKE_BINARY_DIR}/${EXPORT_PATH}/*/${TARGET}Targets-asan.cmake")
                install(
                    FILES ${XMOUSE_EXPORT_FILES}
                    DESTINATION ${CONFIG_INSTALL_DIR}
                    COMPONENT headers-as
                )
                file(GLOB_RECURSE XMOUSE_EXPORT_FILES
                    "${CMAKE_BINARY_DIR}/${EXPORT_PATH}/*/${TARGET}Targets-optimized.cmake"
                    "${CMAKE_BINARY_DIR}/${EXPORT_PATH}/*/${TARGET}Targets-noconfig.cmake" # No config select optimized by default
                )
                install(
                    FILES ${XMOUSE_EXPORT_FILES}
                    DESTINATION ${CONFIG_INSTALL_DIR}
                    COMPONENT headers-op
                )
            endif()
        endif()

        configure_package_config_file(
            ${CMAKE_SOURCE_DIR}/cmake/package/Config.cmake.in
            ${CMAKE_CURRENT_BINARY_DIR}/${TARGET}Config.cmake
            INSTALL_DESTINATION ${CONFIG_INSTALL_DIR}
        )

        write_basic_package_version_file(
            ${CMAKE_CURRENT_BINARY_DIR}/${TARGET}ConfigVersion.cmake
            VERSION ${PROJECT_VERSION}
            COMPATIBILITY SameMajorVersion
        )

        install(
            FILES
                ${CMAKE_CURRENT_BINARY_DIR}/${TARGET}Config.cmake
                ${CMAKE_CURRENT_BINARY_DIR}/${TARGET}ConfigVersion.cmake
            DESTINATION ${CONFIG_INSTALL_DIR}
            COMPONENT headers
        )
    endif()
endif()

endif()
# =========================
# Utils
# =========================
add_custom_target(get_unregistered_files
    COMMAND bash ${CMAKE_SOURCE_DIR}/cmake/scripts/check_files.sh unregistered ${SRC} ${SRC_SHARED}
    WORKING_DIRECTORY ${CMAKE_SOURCE_DIR}
)

# =========================
# Package Building
# =========================
set(CPACK_PACKAGE_VENDOR "TsukiNi22")
set(CPACK_PACKAGE_CONTACT "contact@tsukini.studio")
set(CPACK_PACKAGE_VERSION ${PROJECT_VERSION})
set(CPACK_RESOURCE_FILE_LICENSE "${CMAKE_SOURCE_DIR}/LICENSE")

set(CPACK_GENERATOR "RPM;DEB")
set(CPACK_PROJECT_CONFIG_FILE "${CMAKE_SOURCE_DIR}/cmake/package/CPackProjectConfig.cmake") # install prefix per generator

# Arch Linux (pacman): CPack External generator, one .pkg.tar.zst per component written by cmake/package/CPackArch.cmake
find_program(BSDTAR_PROGRAM bsdtar)
if(NOT WIN32 AND BSDTAR_PROGRAM)
    list(APPEND CPACK_GENERATOR "External")
    set(CPACK_EXTERNAL_ENABLE_STAGING ON)
    set(CPACK_EXTERNAL_PACKAGE_SCRIPT "${CMAKE_SOURCE_DIR}/cmake/package/CPackArch.cmake")
elseif(NOT WIN32)
    message(STATUS "Arch packages skipped: bsdtar (libarchive) not found")
endif()

# Windows (cross compiled): mingw64-*, installed in the MinGW sysroot (found by the MinGW toolchain)
if(WIN32)
    set(PACKAGE_PREFIX "mingw64-")
    set(CPACK_XMOUSE_RPM_PREFIX "/usr/x86_64-w64-mingw32/sys-root/mingw") # Fedora (mingw64-filesystem)
    set(CPACK_XMOUSE_DEB_PREFIX "/usr/x86_64-w64-mingw32") # Debian / Ubuntu (mingw-w64)
    set(CPACK_RPM_PACKAGE_ARCHITECTURE "noarch") # Windows binaries: no host architecture
    set(CPACK_DEBIAN_PACKAGE_ARCHITECTURE "all")
    set(CPACK_RPM_PACKAGE_AUTOREQPROV OFF)
    set(CPACK_RPM_SPEC_MORE_DEFINE "%define __os_install_post %{nil}\n%define debug_package %{nil}") # no host strip / debuginfo
    set(CPACK_RPM_EXCLUDE_FROM_AUTO_FILELIST_ADDITION
        /usr/x86_64-w64-mingw32
        /usr/x86_64-w64-mingw32/sys-root
        /usr/x86_64-w64-mingw32/sys-root/mingw
        /usr/x86_64-w64-mingw32/sys-root/mingw/bin
        /usr/x86_64-w64-mingw32/sys-root/mingw/include
        /usr/x86_64-w64-mingw32/sys-root/mingw/lib
        /usr/x86_64-w64-mingw32/sys-root/mingw/lib/cmake
        /usr/x86_64-w64-mingw32/sys-root/mingw/share
        /usr/x86_64-w64-mingw32/sys-root/mingw/share/licenses
    )
    set(LIBUTILS_PACKAGE "mingw64-libutils")
    set(SYSTEM_DEPENDS "") # no Debian package of the MinGW OpenSSL
    set(DEB_RUNTIME_DEPENDS "")
    set(RPM_SYSTEM_REQUIRES ", mingw64-openssl") # dll of the sysroot needed by libutils
else()
    set(PACKAGE_PREFIX "")
    set(LIBUTILS_PACKAGE "libutils")
    set(SYSTEM_DEPENDS "")
    # Shared libraries of a linked binary (executable, .so): found by the RPM auto requires, listed by hand for
    # Debian (no dpkg-shlibdeps on the build image). Update it with the libraries linked (readelf -d <binary>)
    set(DEB_RUNTIME_DEPENDS "libc6, libgcc-s1, libstdc++6, libssl3")
    set(RPM_SYSTEM_REQUIRES "") # found by the RPM auto requires (openssl-libs)
endif()

# Package bases: the executable <name>, the library lib<name>, the headers with the library (else with the executable)
set(PACKAGE_BIN "${PACKAGE_PREFIX}${PACKAGE_TARGET}")
set(PACKAGE_LIB "${PACKAGE_PREFIX}lib${PACKAGE_LIB_TARGET}")
if(XMOUSE_PACKAGE_BIN)
    set(PACKAGE_BASE "${PACKAGE_BIN}")
else()
    set(PACKAGE_BASE "${PACKAGE_LIB}")
endif()
if(XMOUSE_PACKAGE_LIB)
    set(PACKAGE_DEV "${PACKAGE_LIB}-dev")
else()
    set(PACKAGE_DEV "${PACKAGE_BASE}-dev")
endif()

# Setup the channel name
if(XMOUSE_STABLE_RELEASE)
    set(CHANNEL "")
    set(MIRROR_CHANNEL "-pre")
else()
    set(CHANNEL "-pre")
    set(MIRROR_CHANNEL "")
endif()

# Edit release value (run count)
if(XMOUSE_STABLE_RELEASE)
    # A stable version should never have to be rebuild and should always be removed or marked as depreacted
    set(CPACK_RPM_PACKAGE_RELEASE "1")
    set(CPACK_DEBIAN_PACKAGE_RELEASE "1")
    set(CPACK_ARCH_PACKAGE_RELEASE "1")
elseif(DEFINED PACKAGE_RELEASE)
    set(CPACK_RPM_PACKAGE_RELEASE "${PACKAGE_RELEASE}")
    set(CPACK_DEBIAN_PACKAGE_RELEASE "${PACKAGE_RELEASE}")
    set(CPACK_ARCH_PACKAGE_RELEASE "${PACKAGE_RELEASE}")
else() # 0 is impossible for github.run_number
    set(CPACK_RPM_PACKAGE_RELEASE "0")
    set(CPACK_DEBIAN_PACKAGE_RELEASE "0")
    set(CPACK_ARCH_PACKAGE_RELEASE "0")
endif()

# Arch: libutils is packaged for Arch since v4.2.0
if(LIBUTILS_VERSION VERSION_LESS 4.2.0)
    set(ARCH_LIBUTILS_VERSION 4.2.0)
else()
    set(ARCH_LIBUTILS_VERSION ${LIBUTILS_VERSION})
endif()

# Version constraint of the packages of the same build: exact for a pre-release, minimal for a stable one
if(XMOUSE_STABLE_RELEASE)
    set(RPM_SAME_VERSION ">= ${PROJECT_VERSION}")
    set(DEB_SAME_VERSION "(>= ${PROJECT_VERSION})")
    set(ARCH_SAME_VERSION ">=${PROJECT_VERSION}")
else()
    set(RPM_SAME_VERSION "= ${PROJECT_VERSION}-${CPACK_RPM_PACKAGE_RELEASE}")
    set(DEB_SAME_VERSION "(= ${PROJECT_VERSION}-${CPACK_DEBIAN_PACKAGE_RELEASE})")
    set(ARCH_SAME_VERSION "=${PROJECT_VERSION}-${CPACK_ARCH_PACKAGE_RELEASE}")
endif()

# Conflict between the stable & unstable channels of a package (the stable one obsoletes the -pre one)
macro(package_channel_conflict COMPONENT NAME)
    # COMPONENT: "" for the main package, else the component in upper case (LIB, HEADERS-DB...)
    if("${COMPONENT}" STREQUAL "")
        set(RPM_KEY "CPACK_RPM_PACKAGE")
        set(DEB_KEY "CPACK_DEBIAN_PACKAGE")
        set(ARCH_KEY "CPACK_ARCH_PACKAGE")
    else()
        set(RPM_KEY "CPACK_RPM_${COMPONENT}_PACKAGE")
        set(DEB_KEY "CPACK_DEBIAN_${COMPONENT}_PACKAGE")
        set(ARCH_KEY "CPACK_ARCH_${COMPONENT}_PACKAGE")
    endif()
    if(XMOUSE_STABLE_RELEASE)
        # If a recent stable version exist the <package>-pre installation will result in the stable version
        set(${RPM_KEY}_OBSOLETES "${NAME}${MIRROR_CHANNEL} <= ${PROJECT_VERSION}")
        set(${DEB_KEY}_REPLACES "${NAME}${MIRROR_CHANNEL} (<= ${PROJECT_VERSION})")
        set(${ARCH_KEY}_REPLACES "${NAME}${MIRROR_CHANNEL}<=${PROJECT_VERSION}")
    endif()
    set(${RPM_KEY}_CONFLICTS "${NAME}${MIRROR_CHANNEL}")
    set(${DEB_KEY}_BREAKS "${NAME}${MIRROR_CHANNEL}")
    set(${DEB_KEY}_CONFLICTS "${NAME}${MIRROR_CHANNEL}")
    set(${ARCH_KEY}_CONFLICTS "${NAME}${MIRROR_CHANNEL}")
endmacro()

# Separate the executable, the library & the headers
set(CPACK_RPM_COMPONENT_INSTALL ON)
set(CPACK_DEB_COMPONENT_INSTALL ON)
if(XMOUSE_PACKAGE)
    # Global package: installs the default packages (Optimized variants and headers)
    set(CPACK_PACKAGE_NAME "${PACKAGE_BASE}${CHANNEL}")
    set(CPACK_PACKAGE_DESCRIPTION_SUMMARY "Project xmouse (global)")
    set(CPACK_COMPONENTS_ALL "")
    set(CPACK_COMPONENT_INCLUDE_TOPLEVEL_DIRECTORY OFF) # In case~
    package_channel_conflict("" "${PACKAGE_BASE}")

    set(RPM_REQUIRES "")
    set(DEB_DEPENDS "")
    set(CPACK_ARCH_PACKAGE_DEPENDS "")
    if(XMOUSE_PACKAGE_BIN)
        list(APPEND RPM_REQUIRES "${PACKAGE_BIN}-op${CHANNEL} ${RPM_SAME_VERSION}")
        list(APPEND DEB_DEPENDS "${PACKAGE_BIN}-op${CHANNEL} ${DEB_SAME_VERSION}")
        list(APPEND CPACK_ARCH_PACKAGE_DEPENDS "${PACKAGE_BIN}-op${CHANNEL}${ARCH_SAME_VERSION}")
    endif()
    if(XMOUSE_PACKAGE_LIB)
        list(APPEND RPM_REQUIRES "${PACKAGE_LIB}-op${CHANNEL} ${RPM_SAME_VERSION}")
        list(APPEND DEB_DEPENDS "${PACKAGE_LIB}-op${CHANNEL} ${DEB_SAME_VERSION}")
        list(APPEND CPACK_ARCH_PACKAGE_DEPENDS "${PACKAGE_LIB}-op${CHANNEL}${ARCH_SAME_VERSION}")
    elseif(XMOUSE_PACKAGE_DEV)
        list(APPEND RPM_REQUIRES "${PACKAGE_DEV}${CHANNEL} ${RPM_SAME_VERSION}")
        list(APPEND DEB_DEPENDS "${PACKAGE_DEV}${CHANNEL} ${DEB_SAME_VERSION}")
        list(APPEND CPACK_ARCH_PACKAGE_DEPENDS "${PACKAGE_DEV}${CHANNEL}${ARCH_SAME_VERSION}")
    endif()
    list(JOIN RPM_REQUIRES ", " CPACK_RPM_PACKAGE_REQUIRES)
    list(JOIN DEB_DEPENDS ", " CPACK_DEBIAN_PACKAGE_DEPENDS)
elseif(XMOUSE_DEV_PACKAGE)
    # Headers + CMake config (-dev), and the CMake config of each variant (-dev-db, -dev-as, -dev-op)
    set(CPACK_PACKAGE_NAME "${PACKAGE_DEV}${CHANNEL}")
    set(CPACK_PACKAGE_DESCRIPTION_SUMMARY "Project xmouse (headers/cmake)")
    set(CPACK_COMPONENTS_ALL headers)
    set(CPACK_RPM_HEADERS_PACKAGE_NAME "${CPACK_PACKAGE_NAME}")
    set(CPACK_DEBIAN_HEADERS_PACKAGE_NAME "${CPACK_PACKAGE_NAME}")
    package_channel_conflict("" "${PACKAGE_DEV}")
    set(CPACK_RPM_PACKAGE_REQUIRES "${LIBUTILS_PACKAGE}-dev >= ${LIBUTILS_VERSION}") # public headers include <utils/utils.hpp>
    set(CPACK_DEBIAN_PACKAGE_DEPENDS "${LIBUTILS_PACKAGE}-dev (>= ${LIBUTILS_VERSION})")
    set(CPACK_ARCH_PACKAGE_DEPENDS "${LIBUTILS_PACKAGE}-dev>=${ARCH_LIBUTILS_VERSION}")

    if(XMOUSE_PACKAGE_LIB)
        if(WIN32)
            set(DEV_VARIANTS db op) # no Asan with MinGW
        else()
            set(DEV_VARIANTS db as op)
        endif()
        foreach(variant ${DEV_VARIANTS})
            string(TOUPPER "${variant}" VARIANT_UPPER)
            list(APPEND CPACK_COMPONENTS_ALL headers-${variant})
            set(CPACK_RPM_HEADERS-${VARIANT_UPPER}_PACKAGE_NAME "${PACKAGE_DEV}-${variant}${CHANNEL}")
            set(CPACK_DEBIAN_HEADERS-${VARIANT_UPPER}_PACKAGE_NAME "${PACKAGE_DEV}-${variant}${CHANNEL}")
            set(CPACK_RPM_HEADERS-${VARIANT_UPPER}_PACKAGE_REQUIRES "${LIBUTILS_PACKAGE}-${variant} >= ${LIBUTILS_VERSION}") # the variant links libutils of the same variant
            set(CPACK_DEBIAN_HEADERS-${VARIANT_UPPER}_PACKAGE_DEPENDS "${LIBUTILS_PACKAGE}-${variant} (>= ${LIBUTILS_VERSION})")
            set(CPACK_ARCH_HEADERS-${VARIANT_UPPER}_PACKAGE_NAME "${PACKAGE_DEV}-${variant}${CHANNEL}")
            set(CPACK_ARCH_HEADERS-${VARIANT_UPPER}_PACKAGE_DEPENDS "${LIBUTILS_PACKAGE}-${variant}>=${ARCH_LIBUTILS_VERSION}")
            package_channel_conflict("HEADERS-${VARIANT_UPPER}" "${PACKAGE_DEV}-${variant}")
        endforeach()
    endif()
else()
    # One variant of the executable and/or the library: -db (Debug), -as (Asan), -op (Optimized, default)
    if(CMAKE_BUILD_TYPE STREQUAL "Debug")
        set(VARIANT "db")
        set(VARIANT_SUMMARY "debug")
    elseif(CMAKE_BUILD_TYPE STREQUAL "Asan")
        set(VARIANT "as")
        set(VARIANT_SUMMARY "asan")
    else()
        set(VARIANT "op")
        set(VARIANT_SUMMARY "optimized")
    endif()
    set(CPACK_PACKAGE_NAME "${PACKAGE_BASE}-${VARIANT}${CHANNEL}") # file name base: <base>-<variant>-<version>-<system>-<component>
    set(CPACK_PACKAGE_DESCRIPTION_SUMMARY "Project xmouse (${VARIANT_SUMMARY})")
    set(CPACK_COMPONENTS_ALL "")

    # Executable: a single /usr/bin/xmouse -> the variants conflict with each other (one installed at a time)
    if(XMOUSE_PACKAGE_BIN)
        list(APPEND CPACK_COMPONENTS_ALL bin)
        set(CPACK_RPM_BIN_PACKAGE_NAME "${PACKAGE_BIN}-${VARIANT}${CHANNEL}")
        set(CPACK_DEBIAN_BIN_PACKAGE_NAME "${PACKAGE_BIN}-${VARIANT}${CHANNEL}")
        set(CPACK_ARCH_BIN_PACKAGE_NAME "${PACKAGE_BIN}-${VARIANT}${CHANNEL}")
        set(BIN_CONFLICTS "")
        foreach(other db as op)
            foreach(other_channel "" "-pre")
                if(NOT "${other}${other_channel}" STREQUAL "${VARIANT}${CHANNEL}")
                    list(APPEND BIN_CONFLICTS "${PACKAGE_BIN}-${other}${other_channel}")
                endif()
            endforeach()
        endforeach()
        set(CPACK_ARCH_BIN_PACKAGE_CONFLICTS ${BIN_CONFLICTS}) # list
        set(CPACK_ARCH_BIN_PACKAGE_DEPENDS "openssl") # shared libraries of OpenSSL used by libutils
        list(JOIN BIN_CONFLICTS ", " BIN_CONFLICTS)
        if(XMOUSE_STABLE_RELEASE)
            set(CPACK_RPM_BIN_PACKAGE_OBSOLETES "${PACKAGE_BIN}-${VARIANT}${MIRROR_CHANNEL} <= ${PROJECT_VERSION}")
            set(CPACK_DEBIAN_BIN_PACKAGE_REPLACES "${PACKAGE_BIN}-${VARIANT}${MIRROR_CHANNEL} (<= ${PROJECT_VERSION})")
            set(CPACK_ARCH_BIN_PACKAGE_REPLACES "${PACKAGE_BIN}-${VARIANT}${MIRROR_CHANNEL}<=${PROJECT_VERSION}")
        endif()
        set(CPACK_RPM_BIN_PACKAGE_CONFLICTS "${BIN_CONFLICTS}")
        set(CPACK_DEBIAN_BIN_PACKAGE_BREAKS "${BIN_CONFLICTS}")
        set(CPACK_DEBIAN_BIN_PACKAGE_CONFLICTS "${BIN_CONFLICTS}")
        if(DEB_RUNTIME_DEPENDS)
            set(CPACK_DEBIAN_BIN_PACKAGE_DEPENDS "${DEB_RUNTIME_DEPENDS}")
        endif()
        if(WIN32)
            set(CPACK_RPM_BIN_PACKAGE_REQUIRES "mingw64-openssl") # dll of the sysroot needed by libutils
        endif()
        if(VARIANT STREQUAL "db" AND NOT WIN32)
            set(CPACK_RPM_BIN_PACKAGE_SUGGESTS "gdb") # Suggests the installation of gdb along side the debug version
            set(CPACK_DEBIAN_BIN_PACKAGE_SUGGESTS "gdb")
            set(CPACK_ARCH_BIN_PACKAGE_OPTDEPENDS "gdb: debugging")
        endif()
    endif()

    # Library: lib<name>.a, lib<name>_debug.a, lib<name>_asan.a (installed side by side)
    if(XMOUSE_PACKAGE_LIB)
        list(APPEND CPACK_COMPONENTS_ALL lib)
        set(CPACK_RPM_LIB_PACKAGE_NAME "${PACKAGE_LIB}-${VARIANT}${CHANNEL}")
        set(CPACK_DEBIAN_LIB_PACKAGE_NAME "${PACKAGE_LIB}-${VARIANT}${CHANNEL}")
        set(CPACK_ARCH_LIB_PACKAGE_NAME "${PACKAGE_LIB}-${VARIANT}${CHANNEL}")
        package_channel_conflict("LIB" "${PACKAGE_LIB}-${VARIANT}")
        if(XMOUSE_PACKAGE_DEV)
            set(CPACK_RPM_LIB_PACKAGE_REQUIRES "${PACKAGE_DEV}${CHANNEL} ${RPM_SAME_VERSION}, ${PACKAGE_DEV}-${VARIANT}${CHANNEL} ${RPM_SAME_VERSION}, ${LIBUTILS_PACKAGE}-${VARIANT} >= ${LIBUTILS_VERSION}${RPM_SYSTEM_REQUIRES}")
            set(CPACK_DEBIAN_LIB_PACKAGE_DEPENDS "${PACKAGE_DEV}${CHANNEL} ${DEB_SAME_VERSION}, ${PACKAGE_DEV}-${VARIANT}${CHANNEL} ${DEB_SAME_VERSION}, ${LIBUTILS_PACKAGE}-${VARIANT} (>= ${LIBUTILS_VERSION})${SYSTEM_DEPENDS}")
            set(CPACK_ARCH_LIB_PACKAGE_DEPENDS "${PACKAGE_DEV}${CHANNEL}${ARCH_SAME_VERSION}" "${PACKAGE_DEV}-${VARIANT}${CHANNEL}${ARCH_SAME_VERSION}" "${LIBUTILS_PACKAGE}-${VARIANT}>=${ARCH_LIBUTILS_VERSION}")
        else()
            set(CPACK_RPM_LIB_PACKAGE_REQUIRES "${LIBUTILS_PACKAGE}-${VARIANT} >= ${LIBUTILS_VERSION}${RPM_SYSTEM_REQUIRES}")
            set(CPACK_DEBIAN_LIB_PACKAGE_DEPENDS "${LIBUTILS_PACKAGE}-${VARIANT} (>= ${LIBUTILS_VERSION})${SYSTEM_DEPENDS}")
            set(CPACK_ARCH_LIB_PACKAGE_DEPENDS "${LIBUTILS_PACKAGE}-${VARIANT}>=${ARCH_LIBUTILS_VERSION}")
        endif()
        if(XMOUSE_SHARED_LIB AND DEB_RUNTIME_DEPENDS)
            string(APPEND CPACK_DEBIAN_LIB_PACKAGE_DEPENDS ", ${DEB_RUNTIME_DEPENDS}") # .so: linked like an executable
        endif()
        if(VARIANT STREQUAL "db" AND NOT WIN32)
            set(CPACK_RPM_LIB_PACKAGE_SUGGESTS "gdb")
            set(CPACK_DEBIAN_LIB_PACKAGE_SUGGESTS "gdb")
            set(CPACK_ARCH_LIB_PACKAGE_OPTDEPENDS "gdb: debugging")
        endif()
    endif()
endif()

# Arch (same names, channels and dependencies as the RPM / DEB, read by cmake/package/CPackArch.cmake)
set(CPACK_ARCH_PACKAGE_NAME ${CPACK_PACKAGE_NAME})
set(CPACK_ARCH_PACKAGE_DESCRIPTION "${CPACK_PACKAGE_DESCRIPTION_SUMMARY}")
set(CPACK_ARCH_PACKAGE_URL "https://github.com/TsukiNi22/xmouse")
set(CPACK_ARCH_PACKAGE_PACKAGER "${CPACK_PACKAGE_VENDOR} <${CPACK_PACKAGE_CONTACT}>")
set(CPACK_ARCH_PACKAGE_LICENSE "MIT")
set(CPACK_ARCH_PACKAGE_ARCHITECTURE "any") # global package & headers
set(CPACK_ARCH_BIN_PACKAGE_ARCHITECTURE "${CMAKE_SYSTEM_PROCESSOR}")
set(CPACK_ARCH_LIB_PACKAGE_ARCHITECTURE "${CMAKE_SYSTEM_PROCESSOR}")

# RPM
set(CPACK_RPM_PACKAGE_LICENSE "MIT")

# Debian
set(CPACK_DEBIAN_PACKAGE_MAINTAINER "TsukiNi22")
set(CPACK_DEBIAN_PACKAGE_HOMEPAGE "https://github.com/TsukiNi22/xmouse")

include(CPack)
