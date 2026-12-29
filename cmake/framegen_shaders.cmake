function(framegen_shader name source)
    set(input "${PROJECT_RESOURCES}/video/deko3d/shaders/framegen/${source}.glsl")
    set_property(DIRECTORY "${CMAKE_SOURCE_DIR}" APPEND PROPERTY CMAKE_CONFIGURE_DEPENDS "${input}")
    if (ARGN)
        file(READ "${input}" glsl)
        string(REGEX REPLACE "(#version[^\n]*\n)" "\\1#define ${ARGN}\n" glsl "${glsl}")
        set(input "${CMAKE_BINARY_DIR}/generated/framegen/${name}.glsl")
        file(WRITE "${input}" "${glsl}")
    endif()
    execute_process(
        COMMAND ${FRAMEGEN_COMPILER} -s comp -o "${FRAMEGEN_OUTPUT_DIR}/${name}.dksh" "${input}"
        RESULT_VARIABLE result
        ERROR_VARIABLE log
        OUTPUT_VARIABLE log
        TIMEOUT 60)
    if (NOT result EQUAL 0)
        message(FATAL_ERROR "The frame generation shader ${name} did not compile: ${log}")
    endif()
endfunction()

function(framegen_shaders)
    file(MAKE_DIRECTORY "${FRAMEGEN_OUTPUT_DIR}")
    framegen_shader(shrink shrink)
    framegen_shader(search search)
    framegen_shader(settle settle)
    framegen_shader(choose choose)
    framegen_shader(build_luma build)
    framegen_shader(build_chroma build CHROMA)
    message(STATUS "Compiled frame generation shaders to ${FRAMEGEN_OUTPUT_DIR}")
endfunction()
