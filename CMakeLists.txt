cmake_minimum_required(VERSION 3.24)
project(Lull LANGUAGES C CXX)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)

if(WIN32)
    add_compile_definitions(NOMINMAX WIN32_LEAN_AND_MEAN)
endif()

find_package(Qt6 6.8 REQUIRED COMPONENTS
    Core
    Gui
    Qml
    Quick
    Network
    Concurrent
    ShaderTools
)
if(UNIX AND NOT APPLE)
    find_package(Qt6 6.8 COMPONENTS DBus WaylandClient)
endif()

# ── 1. lull_core (100% pure C++20, zero Qt dependency) ───────────────────────
add_library(lull_core STATIC
    lull_core/src/toml.cpp
    lull_core/src/config_store.cpp
    lull_core/src/world_catalog.cpp
    lull_core/src/shader_preprocessor.cpp
    lull_core/src/simulation_clock.cpp
    lull_core/src/audio_engine.cpp
)
target_include_directories(lull_core PUBLIC
    ${CMAKE_CURRENT_SOURCE_DIR}/lull_core/include
)
target_include_directories(lull_core SYSTEM PRIVATE
    ${CMAKE_CURRENT_SOURCE_DIR}/third_party/miniaudio
    ${CMAKE_CURRENT_SOURCE_DIR}/third_party/tinysoundfont
)
if(UNIX AND NOT APPLE)
    target_link_libraries(lull_core PUBLIC pthread dl m)
endif()
if(CMAKE_CXX_COMPILER_ID MATCHES "GNU|Clang")
    target_compile_options(lull_core PRIVATE -Wall -Wextra -Wno-unused-parameter -Wno-maybe-uninitialized)
endif()

# ── 2. lull_rhi (Qt 6.8 LTS QRhi + QShaderBaker renderer) ────────────────────
add_library(lull_rhi STATIC
    lull_rhi/src/rhi_shader_cache.cpp
    lull_rhi/src/rhi_pipeline.cpp
)
target_include_directories(lull_rhi PUBLIC
    ${CMAKE_CURRENT_SOURCE_DIR}/lull_rhi/include
)
target_link_libraries(lull_rhi PUBLIC
    lull_core
    Qt6::Core
    Qt6::Gui
    Qt6::GuiPrivate
    Qt6::ShaderTools
    Qt6::ShaderToolsPrivate
)
if(CMAKE_CXX_COMPILER_ID MATCHES "GNU|Clang")
    target_compile_options(lull_rhi PRIVATE -Wall -Wextra -Wno-unused-parameter)
endif()

# ── 2b. lull_platform (Cross-platform OS desktop/screensaver adapters) ───────
set(LULL_PLATFORM_EXTRA_SRCS "")
set(LULL_PLATFORM_EXTRA_LIBS "")
set(LULL_PLATFORM_EXTRA_DEFS "")
set(LULL_PLATFORM_EXTRA_INCS "")

if(WIN32)
    set(LULL_PLATFORM_SRC lull_platform/src/platform_windows.cpp)
elseif(APPLE)
    set(LULL_PLATFORM_SRC lull_platform/src/platform_macos.cpp)
else()
    option(LULL_REQUIRE_WAYLAND_LAYER_SHELL "Fail configure if native Wayland zwlr_layer_shell_v1 integration cannot be built" OFF)
    set(LULL_PLATFORM_SRC lull_platform/src/platform_linux.cpp)
    find_program(WAYLAND_SCANNER_EXEC wayland-scanner)
    find_package(PkgConfig QUIET)
    if(PkgConfig_FOUND)
        pkg_check_modules(WAYLAND_CLIENT QUIET wayland-client)
    endif()
    set(WLR_XML "${CMAKE_CURRENT_SOURCE_DIR}/lull_platform/protocols/wlr-layer-shell-unstable-v1.xml")
    set(LULL_WAYLAND_PRIVATE_ENABLED FALSE)
    if(WAYLAND_SCANNER_EXEC AND WAYLAND_CLIENT_FOUND AND EXISTS "${WLR_XML}")
        set(WLR_HDR "${CMAKE_CURRENT_BINARY_DIR}/wlr-layer-shell-unstable-v1-client-protocol.h")
        set(WLR_SRC "${CMAKE_CURRENT_BINARY_DIR}/wlr-layer-shell-unstable-v1-client-protocol.c")
        add_custom_command(
            OUTPUT "${WLR_HDR}"
            COMMAND "${WAYLAND_SCANNER_EXEC}" client-header "${WLR_XML}" "${WLR_HDR}"
            DEPENDS "${WLR_XML}"
            COMMENT "Generating Wayland wlr-layer-shell client header"
        )
        add_custom_command(
            OUTPUT "${WLR_SRC}"
            COMMAND "${WAYLAND_SCANNER_EXEC}" private-code "${WLR_XML}" "${WLR_SRC}"
            DEPENDS "${WLR_XML}"
            COMMENT "Generating Wayland wlr-layer-shell protocol code"
        )
        list(APPEND LULL_PLATFORM_EXTRA_SRCS "${WLR_HDR}" "${WLR_SRC}")
        list(APPEND LULL_PLATFORM_EXTRA_LIBS ${WAYLAND_CLIENT_LIBRARIES})
        list(APPEND LULL_PLATFORM_EXTRA_INCS "${CMAKE_CURRENT_BINARY_DIR}" ${WAYLAND_CLIENT_INCLUDE_DIRS})
        list(APPEND LULL_PLATFORM_EXTRA_DEFS LULL_HAS_WAYLAND_LAYER_SHELL=1)
        if(TARGET Qt6::WaylandClientPrivate)
            list(APPEND LULL_PLATFORM_EXTRA_LIBS Qt6::WaylandClient Qt6::WaylandClientPrivate)
            list(APPEND LULL_PLATFORM_EXTRA_DEFS LULL_HAS_QT_WAYLAND_PRIVATE=1)
            set(LULL_WAYLAND_PRIVATE_ENABLED TRUE)
        endif()
    endif()
    if(LULL_REQUIRE_WAYLAND_LAYER_SHELL AND NOT LULL_WAYLAND_PRIVATE_ENABLED)
        message(FATAL_ERROR "LULL_REQUIRE_WAYLAND_LAYER_SHELL=ON but wayland-scanner / wayland-client / Qt6::WaylandClientPrivate was not found!")
    endif()
endif()
add_library(lull_platform STATIC ${LULL_PLATFORM_SRC} ${LULL_PLATFORM_EXTRA_SRCS})
target_include_directories(lull_platform PUBLIC
    ${CMAKE_CURRENT_SOURCE_DIR}/lull_platform/include
)
target_include_directories(lull_platform PRIVATE ${LULL_PLATFORM_EXTRA_INCS})
target_compile_definitions(lull_platform PRIVATE ${LULL_PLATFORM_EXTRA_DEFS})
target_link_libraries(lull_platform PUBLIC Qt6::Gui Qt6::GuiPrivate ${LULL_PLATFORM_EXTRA_LIBS})
if(WIN32)
    target_link_libraries(lull_platform PRIVATE user32)
elseif(UNIX AND NOT APPLE)
    target_link_libraries(lull_platform PRIVATE dl)
endif()
if(CMAKE_CXX_COMPILER_ID MATCHES "GNU|Clang")
    target_compile_options(lull_platform PRIVATE -Wall -Wextra -Wno-unused-parameter)
endif()

# ── 3. Cross-platform shader & core verification binary ──────────────────────
add_executable(test_lull_core_and_shaders
    lull_core/tests/test_lull_core_and_shaders.cpp
)
target_link_libraries(test_lull_core_and_shaders PRIVATE
    lull_rhi
)

# ── 4. Qt 6.8 QQuickRhiItem Studio (lull-studio) ─────────────────────────────
set(CMAKE_AUTOMOC ON)

find_program(LULL_QSB_EXECUTABLE NAMES qsb HINTS "${Qt6_DIR}/../../../bin")
set(STUDIO_SHADERS
    qt_studio/shaders/kawase_blur.frag
    qt_studio/shaders/liquid_glass.frag
    qt_studio/shaders/rounded_card.frag
)
set(STUDIO_QSB_OUTPUTS "")
foreach(SH ${STUDIO_SHADERS})
    set(SH_IN "${CMAKE_CURRENT_SOURCE_DIR}/${SH}")
    set(SH_OUT "${CMAKE_CURRENT_SOURCE_DIR}/${SH}.qsb")
    add_custom_command(
        OUTPUT "${SH_OUT}"
        COMMAND "${LULL_QSB_EXECUTABLE}" --glsl "100 es,120,150,330" --hlsl 50 --msl 12 -o "${SH_OUT}" "${SH_IN}"
        DEPENDS "${SH_IN}"
        COMMENT "Baking Qt Quick shader ${SH}"
    )
    list(APPEND STUDIO_QSB_OUTPUTS "${SH_OUT}")
endforeach()
add_custom_target(studio_qsb_shaders DEPENDS ${STUDIO_QSB_OUTPUTS})

add_executable(lull-studio
    qt_studio/src/main.cpp
    qt_studio/src/LullCanvasItem.cpp
    qt_studio/src/LullCanvasItem.h
    qt_studio/src/LiveTelemetryService.cpp
    qt_studio/src/LiveTelemetryService.h
    qt_studio/src/MediaService.cpp
    qt_studio/src/MediaService.h
    qt_studio/src/SpringSolver.cpp
    qt_studio/src/SpringSolver.h
    qt_studio/src/StudioMetadata.cpp
    qt_studio/src/StudioMetadata.h
    qt_studio/src/StudioController.cpp
    qt_studio/src/StudioController.h
)
add_dependencies(lull-studio studio_qsb_shaders)
set_target_properties(lull-studio PROPERTIES
    RUNTIME_OUTPUT_DIRECTORY "${CMAKE_CURRENT_SOURCE_DIR}/qt_studio/bin"
    BUILD_RPATH "\$ORIGIN/../qt6/lib;${Qt6_DIR}/../.."
    INSTALL_RPATH "\$ORIGIN/../qt6/lib;\$ORIGIN/../../lib"
)
target_link_libraries(lull-studio PRIVATE
    lull_rhi
    lull_platform
    Qt6::Qml
    Qt6::Quick
    Qt6::Network
    Qt6::Concurrent
)
if(TARGET Qt6::DBus)
    target_link_libraries(lull-studio PRIVATE Qt6::DBus)
    target_compile_definitions(lull-studio PRIVATE LULL_HAS_QT_DBUS=1)
endif()
execute_process(
    COMMAND git -C "${CMAKE_CURRENT_SOURCE_DIR}" rev-parse HEAD
    OUTPUT_VARIABLE LULL_GIT_COMMIT
    OUTPUT_STRIP_TRAILING_WHITESPACE
    ERROR_QUIET
)
if(LULL_GIT_COMMIT)
    target_compile_definitions(lull-studio PRIVATE LULL_BUILD_COMMIT="${LULL_GIT_COMMIT}")
endif()
if(WIN32)
    set_target_properties(lull-studio PROPERTIES WIN32_EXECUTABLE TRUE)
endif()
if(CMAKE_CXX_COMPILER_ID MATCHES "GNU|Clang")
    target_compile_options(lull-studio PRIVATE -Wall -Wextra -Wno-unused-parameter)
endif()

# ── 5. Standalone QRhi Stage Runner (lull-stage: zero QML/SDL2/Cairo/Python) ─
add_executable(lull-stage
    lull_stage/main.cpp
)
set_target_properties(lull-stage PROPERTIES
    RUNTIME_OUTPUT_DIRECTORY "${CMAKE_CURRENT_SOURCE_DIR}/qt_studio/bin"
    BUILD_RPATH "\$ORIGIN/../qt6/lib;${Qt6_DIR}/../.."
    INSTALL_RPATH "\$ORIGIN/../qt6/lib;\$ORIGIN/../../lib"
)
target_link_libraries(lull-stage PRIVATE
    lull_rhi
    lull_platform
    Qt6::Network
)
if(CMAKE_CXX_COMPILER_ID MATCHES "GNU|Clang")
    target_compile_options(lull-stage PRIVATE -Wall -Wextra -Wno-unused-parameter)
endif()
if(WIN32)
    set_target_properties(lull-stage PROPERTIES WIN32_EXECUTABLE TRUE)
endif()
