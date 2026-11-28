# Compile deko3d shaders and link uam runtime library
# uam must be linked BEFORE EGL because both bundle mesa GLSL symbols;
# link order determines which symbols win with -z,muldefs
if (USE_DEKO3D)
    find_program(NX_UAM_EXE NAMES uam HINTS "${DEVKITPRO}/tools/bin")
    if (NOT NX_UAM_EXE)
        message(FATAL_ERROR "Could not find uam: try installing uam")
    endif()

    find_library(UAM_LIB uam HINTS "$ENV{NX_DEPS}/uam/lib")
    find_path(UAM_INCLUDE_DIR uam.h HINTS "$ENV{NX_DEPS}/uam/include")
    if (NOT UAM_LIB OR NOT UAM_INCLUDE_DIR)
        message(FATAL_ERROR "Could not find libuam and uam.h: the nx builder installs them from nx-deps")
    endif()
    target_link_libraries(${AKIRA_TARGET} PRIVATE ${UAM_LIB})
    target_include_directories(${AKIRA_TARGET} PRIVATE "${UAM_INCLUDE_DIR}")
    target_link_options(${AKIRA_TARGET} PRIVATE -Wl,-z,muldefs)

    set(SHADER_DIR "${PROJECT_RESOURCES}/video/deko3d/shaders")
    set(SHADER_OUT_DIR "${CMAKE_BINARY_DIR}/resources/shaders")

    # Compile borealis/nanovg shaders
    if (AKIRA_SHELL STREQUAL "borealis")
        gen_dksh("${SHADER_OUT_DIR}")
    else()
        set(AKIRA_DEKO3D_SHIM "${CMAKE_BINARY_DIR}/generated/deko3d_shim")
        file(WRITE "${AKIRA_DEKO3D_SHIM}/borealis/platforms/switch/dk.hpp" "#pragma once\n\n#include <deko3d.hpp>\n")
        target_include_directories(${AKIRA_TARGET} BEFORE PRIVATE "${AKIRA_DEKO3D_SHIM}")
        if (TARGET akira_arisa_shell)
            target_include_directories(akira_arisa_shell BEFORE PRIVATE "${AKIRA_DEKO3D_SHIM}")
        endif()
    endif()

    # Compile text shaders (video shaders are compiled at runtime via uam library)
    file(MAKE_DIRECTORY "${SHADER_OUT_DIR}")

    execute_process(COMMAND ${NX_UAM_EXE} -s vert --min-stall=6 -o "${SHADER_OUT_DIR}/text_vsh.dksh" "${SHADER_DIR}/text_vsh.glsl" TIMEOUT 5)
    execute_process(COMMAND ${NX_UAM_EXE} -s frag --min-stall=6 -o "${SHADER_OUT_DIR}/text_fsh.dksh" "${SHADER_DIR}/text_fsh.glsl" TIMEOUT 5)
    message(STATUS "Compiled text shaders to ${SHADER_OUT_DIR}")
    message(STATUS "Video shaders will be compiled at runtime via uam library")
endif()
