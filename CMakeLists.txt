cmake_minimum_required(VERSION 3.13)

set(AKIRA_PLATFORM "nx" CACHE STRING "Target console: nx or ounce")
set_property(CACHE AKIRA_PLATFORM PROPERTY STRINGS nx ounce)
if (NOT AKIRA_PLATFORM MATCHES "^(nx|ounce)$")
    message(FATAL_ERROR "AKIRA_PLATFORM must be nx or ounce, not ${AKIRA_PLATFORM}")
endif()

set(AKIRA_TARGET akira)
set(AKIRA_ARISA_GPU "drako3d" CACHE STRING "GPU API of the arisa Switch 2 package: drako3d or vulkan")
set_property(CACHE AKIRA_ARISA_GPU PROPERTY STRINGS drako3d vulkan)
if (NOT AKIRA_ARISA_GPU MATCHES "^(drako3d|vulkan)$")
    message(FATAL_ERROR "AKIRA_ARISA_GPU must be drako3d or vulkan, not ${AKIRA_ARISA_GPU}")
endif()

# Force Switch platform
set(PLATFORM_SWITCH ON CACHE BOOL "Build for Nintendo Switch" FORCE)
if (AKIRA_PLATFORM STREQUAL "ounce")
    set(PLATFORM_SWITCH2 ON CACHE BOOL "Build for Switch 2 with libounce" FORCE)
else()
    set(PLATFORM_SWITCH2 OFF CACHE BOOL "Build for Switch 2 with libounce" FORCE)
endif()

set(AKIRA_DRAKO3D OFF)
set(AKIRA_VULKAN OFF)
if (PLATFORM_SWITCH2 AND AKIRA_ARISA_GPU STREQUAL "drako3d")
    set(AKIRA_DRAKO3D ON)
elseif (PLATFORM_SWITCH2)
    set(AKIRA_VULKAN ON)
endif()

if (PLATFORM_SWITCH2)
    set(AKIRA_WORKER_CORE_MASK "0x3F")
    set(AKIRA_MAIN_CORE "4")
    set(LIBCHIAKING_HORIZON_CORE_MASK ${AKIRA_WORKER_CORE_MASK} CACHE STRING "" FORCE)
else()
    set(AKIRA_WORKER_CORE_MASK "0x7")
    set(AKIRA_MAIN_CORE "-1")
endif()

option(DEBUG_DEKO3D_RENDERING "Enable debug squares in video shader" OFF)

if (NOT DEFINED ENV{DEVKITPRO})
    message(FATAL_ERROR "DEVKITPRO must point at the devkitPro root")
endif()
set(DEVKITPRO $ENV{DEVKITPRO})
if (PLATFORM_SWITCH2)
    set(CMAKE_TOOLCHAIN_FILE ${DEVKITPRO}/libounce/cmake/Switch2.cmake)
else()
    set(CMAKE_C_FLAGS "-I${DEVKITPRO}/libnx/include -I${DEVKITPRO}/portlibs/switch/include")
    set(CMAKE_CXX_FLAGS "${CMAKE_C_FLAGS}")
    include(${DEVKITPRO}/cmake/Switch.cmake REQUIRED)
endif()

project(akira)

add_compile_options(-fno-omit-frame-pointer)
add_compile_definitions(TOML_EXCEPTIONS=0)
add_compile_options("SHELL:-include ${AKIRA_ARISA_PREFIX}/include/arisa/provider/diagnostics/trap.h")

list(APPEND CMAKE_MODULE_PATH ${CMAKE_CURRENT_SOURCE_DIR}/cmake)

# Project metadata + git-derived version
include(version)

# Platform options
list(APPEND APP_PLATFORM_OPTION
    -DBUILD_PACKAGE_NAME=${PACKAGE_NAME}
)

# Threads
find_package(Threads REQUIRED)
list(APPEND APP_PLATFORM_LIB ${CMAKE_THREAD_LIBS_INIT})

include(dependencies)
include(core)
include(core_includes)
find_package(CURL REQUIRED)

# Vendored C libraries (wireguard target + lwIP sources)
include(vendored_libs)

###########################################
# Source files
###########################################
file(GLOB_RECURSE MAIN_SRC CONFIGURE_DEPENDS source/*.cpp)
if (NOT AKIRA_CLOUD)
    list(FILTER MAIN_SRC EXCLUDE REGEX "/source/cloud/(service|library_listing|library_status|catalog_rows|cloud_shortcuts|game_badges|game_actions|game_facts|release_notice|title_refresh_cooldown|launch_checks|fetch_progress|start_steps|cloud_connect_task)\\.cpp$")
    list(FILTER MAIN_SRC EXCLUDE REGEX "/source/(cloud/ui/[a-z_]+|app/arisa/psn_cloud_desk)\\.cpp$")
endif()
include(platform)

if (AKIRA_VULKAN)
    list(FILTER MAIN_SRC EXCLUDE REGEX "/source/app/arisa/deko3d_(host|presenter)\\.cpp$")
else()
    list(FILTER MAIN_SRC EXCLUDE REGEX "/source/app/arisa/vulkan_(host|presenter)\\.cpp$")
endif()
set(AKIRA_SHELL_SRC ${MAIN_SRC})
list(FILTER AKIRA_SHELL_SRC INCLUDE REGEX "/source/(app/arisa|[a-z]+/ui)/")
list(FILTER MAIN_SRC EXCLUDE REGEX "/source/(app/arisa|[a-z]+/ui)/")
add_subdirectory(library/tomlplusplus EXCLUDE_FROM_ALL)

###########################################
# Main target
###########################################
add_executable(${AKIRA_TARGET} ${MAIN_SRC})
set_target_properties(${AKIRA_TARGET} PROPERTIES CXX_STANDARD 23)
if (AKIRA_VIDEO_PROVIDER STREQUAL "vulkan")
    include(vulkan_shaders)
endif()

target_sources(${AKIRA_TARGET} PRIVATE ${LWIP_SRCS} ${LWIP_RELAY_SRCS})
target_sources(${AKIRA_TARGET} PRIVATE ${CMAKE_CURRENT_SOURCE_DIR}/library/qrcodegen/qrcodegen.cpp)

target_include_directories(${AKIRA_TARGET} PRIVATE
    include
    ${CMAKE_CURRENT_SOURCE_DIR}/library/qrcodegen
    ${CMAKE_CURRENT_SOURCE_DIR}/library/stb
    # Generated version header (configure_file in cmake/version.cmake)
    ${CMAKE_BINARY_DIR}/generated
    # Shared IPC definitions
    ${CMAKE_CURRENT_SOURCE_DIR}/overlay/common/include
    ${CMAKE_CURRENT_SOURCE_DIR}/library/nlohmann
    # WireGuard
    ${WIREGUARD_DIR}/include
    ${WIREGUARD_DIR}/src
    ${WIREGUARD_DIR}/lwip-relay/include
    # lwIP includes
    ${LWIP_DIR}/src/include
)

target_compile_options(${AKIRA_TARGET} PRIVATE
    -ffunction-sections
    -fdata-sections
    -Wunused-variable
    ${APP_PLATFORM_OPTION}
)

if (AKIRA_PLATFORM_NX)
    target_compile_definitions(${AKIRA_TARGET} PRIVATE __SWITCH__)
endif()

option(MUTE_CHIAKI_LOGS "Drop every core log line" OFF)
target_compile_definitions(${AKIRA_TARGET} PRIVATE AKIRA_WORKER_CORE_MASK=${AKIRA_WORKER_CORE_MASK}
    AKIRA_MAIN_CORE=${AKIRA_MAIN_CORE})
target_compile_definitions(${AKIRA_TARGET} PRIVATE AKIRA_MUTE_CORE_LOGS=$<BOOL:${MUTE_CHIAKI_LOGS}>)
target_compile_definitions(${AKIRA_TARGET} PRIVATE AKIRA_CLOUD=$<BOOL:${AKIRA_CLOUD}>)
target_compile_definitions(${AKIRA_TARGET} PRIVATE AKIRA_PLATFORM_OUNCE=$<BOOL:${AKIRA_PLATFORM_OUNCE}>)
target_compile_definitions(${AKIRA_TARGET} PRIVATE AKIRA_PS5_CLOUD_LAUNCH=$<BOOL:${AKIRA_PS5_CLOUD_LAUNCH}>)
target_compile_definitions(${AKIRA_TARGET} PRIVATE AKIRA_PS4_CLOUD_LAUNCH=$<BOOL:${AKIRA_PS4_CLOUD_LAUNCH}>)


set(AKIRA_SERVICE_LIBRARIES
    libchiaking_chiaki_ng
    libchiaking_curl
    libchiaking_crypto_libnx
    libchiaking_media_opus
    libchiaking_simdutf
    CURL::libcurl
    tomlplusplus::tomlplusplus
    ${SDL2_LIB}
    PkgConfig::FFMPEG
    ${DAV1D_LIB}
    ${JSONC_LIB}
    wireguard
    ${APP_PLATFORM_LIB}
)
target_link_libraries(${AKIRA_TARGET} PRIVATE ${AKIRA_SERVICE_LIBRARIES})

include(arisa_shell)

# deko3d shader compilation + uam runtime link
if (AKIRA_VIDEO_PROVIDER STREQUAL "deko3d")
    include(deko3d_shaders)
endif()
if (AKIRA_DRAKO3D)
    include(drako3d_shaders)
endif()
target_compile_definitions(${AKIRA_TARGET} PRIVATE AKIRA_DRAKO3D=$<BOOL:${AKIRA_DRAKO3D}> AKIRA_VULKAN=$<BOOL:${AKIRA_VULKAN}>)

# SDL2 depends on EGL/OpenGL libraries on Switch
if (AKIRA_PLATFORM_NX)
    target_link_libraries(${AKIRA_TARGET} PRIVATE EGL glapi drm_nouveau)
endif()

target_link_options(${AKIRA_TARGET} PRIVATE -Wl,-Map,akira.map)
if (PLATFORM_SWITCH)
    target_link_options(${AKIRA_TARGET} PRIVATE
        -Wl,--wrap=svcSetThreadCoreMask
        -Wl,--wrap=getaddrinfo
        -Wl,--wrap=freeaddrinfo)
endif()

# NRO packaging
include(packaging)
