###########################################
# Find dependencies for Switch
###########################################
if (PLATFORM_SWITCH)
    find_package(PkgConfig REQUIRED)

    pkg_check_modules(FFMPEG REQUIRED IMPORTED_TARGET libavcodec libavutil libswscale libswresample)

    pkg_check_modules(SDL2 REQUIRED IMPORTED_TARGET sdl2)
    pkg_check_modules(JSONC REQUIRED IMPORTED_TARGET json-c)
    set(SDL2_LIB PkgConfig::SDL2)
    set(JSONC_LIB PkgConfig::JSONC)

    if (NOT PLATFORM_SWITCH2)
        # Find dav1d (AV1 decoder)
        find_library(DAV1D_LIB dav1d)
    endif()
endif()
