cmake_minimum_required(VERSION 3.20)

if(NOT DEFINED CMAKE_BUILD_TYPE)
    set(CMAKE_BUILD_TYPE "Debug" CACHE STRING "Choose the type of build, options are: Debug Release RelWithDebInfo" FORCE)
endif()

project(dethrace C)

list(APPEND CMAKE_MODULE_PATH "${CMAKE_SOURCE_DIR}/cmake/")

if(MSVC)
    set(CMAKE_INSTALL_BINDIR "." CACHE PATH "User executables")
    set(CMAKE_INSTALL_DOCDIR "." CACHE PATH "Documentation root")
endif()

include(GNUInstallDirs)
include(CheckCCompilerFlag)
include(CMakeDependentOption)

if(EXISTS "${CMAKE_CURRENT_SOURCE_DIR}/VERSION")
    file(READ "${CMAKE_CURRENT_SOURCE_DIR}/VERSION" DETHRACE_VERSION)
    string(STRIP "${DETHRACE_VERSION}" DETHRACE_VERSION)
else()
    include(GetGitRevisionDescription)
    git_describe(DETHRACE_VERSION)

    if(NOT DETHRACE_VERSION)
        set(DETHRACE_VERSION "unknown")
    endif()
endif()

message(STATUS "dethrace version ${DETHRACE_VERSION}")

set(CMAKE_RUNTIME_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}")

set(DETHRACE_IDE_ARGUMENTS "" CACHE STRING "DethRace arguments (only used by MSVC when debugging")
set(DETHRACE_IDE_ROOT_DIR "" CACHE PATH "DethRace rootdir (only used by MSVC when debugging)")
option(DETHRACE_INSTALL "Add install target" OFF)
option(BUILD_TESTS "The automatic tests, run by ctest (docs/TESTING.md)" OFF)
option(DETHRACE_WERROR "Treat warnings as errors")
option(DETHRACE_FIX_BUGS "Fix Dethrace bugs" ON)
option(DETHRACE_3DFX_PATCH "Include changes from VOODOO2C.EXE" ON)
option(DETHRACE_SOUND_ENABLED "Include audio support" ON)
option(DETHRACE_NET_ENABLED "Include net support" ON)
option(DETHRACE_PLATFORM_SDL1 "Support SDL 1.2 platform driver" OFF)
option(DETHRACE_PLATFORM_SDL2 "Support SDL 2 platform driver" ON)
option(DETHRACE_PLATFORM_SDL3 "Support SDL 3 platform driver" OFF)
option(DETHRACE_PLATFORM_LAB "The lab: no window, simulated time, for development (docs/LAB.md)" OFF)

option(DETHRACE_ASAN "Build with AddressSanitizer: finds bad memory accesses where they happen (slower; for finding bugs)" OFF)

if(DETHRACE_ASAN)
    add_compile_definitions(DETHRACE_ASAN=1)
    # -fsanitize-recover: the program goes on after a report (with halt_on_error=0, set in src/harness/os/windows_crash.c)
    add_compile_options(-fsanitize=address -fsanitize-recover=address -fno-omit-frame-pointer)

    if(WIN32)
        # clang-cl: CMake calls the linker directly, so the runtime has to be named here
        if(NOT CMAKE_C_COMPILER_ID STREQUAL "Clang")
            message(FATAL_ERROR "On Windows, DETHRACE_ASAN needs -DCMAKE_C_COMPILER=clang-cl")
        endif()

        execute_process(COMMAND "${CMAKE_C_COMPILER}" /clang:-print-resource-dir OUTPUT_VARIABLE asan_dir OUTPUT_STRIP_TRAILING_WHITESPACE)
        file(TO_CMAKE_PATH "${asan_dir}/lib/windows" asan_dir)
        message(STATUS "ASAN runtime: ${asan_dir}")
        find_file(ASAN_DLL clang_rt.asan_dynamic-x86_64.dll PATHS "${asan_dir}" NO_DEFAULT_PATH REQUIRED)
        find_file(ASAN_LIB clang_rt.asan_dynamic-x86_64.lib PATHS "${asan_dir}" NO_DEFAULT_PATH REQUIRED)
        find_file(ASAN_THUNK clang_rt.asan_static_runtime_thunk-x86_64.lib PATHS "${asan_dir}" NO_DEFAULT_PATH REQUIRED)
        string(REPLACE "/INCREMENTAL" "/INCREMENTAL:NO" CMAKE_EXE_LINKER_FLAGS_RELWITHDEBINFO "${CMAKE_EXE_LINKER_FLAGS_RELWITHDEBINFO}")
        add_link_options("/WHOLEARCHIVE:${ASAN_THUNK}")
        link_libraries("${ASAN_LIB}" "${ASAN_THUNK}")
        file(COPY "${ASAN_DLL}" DESTINATION "${CMAKE_BINARY_DIR}")
    else()
        add_link_options(-fsanitize=address)
    endif()
endif()

option(MSVC_42_FOR_RECCMP "Build with MSVC 4.2 to match assembly" OFF)

if(MSVC_42_FOR_RECCMP)
    set(DETHRACE_FIX_BUGS OFF)
    set(DETHRACE_3DFX_PATCH OFF)
    set(DETHRACE_SOUND_ENABLED OFF)
    set(DETHRACE_NET_ENABLED OFF)
    set(DETHRACE_PLATFORM_SDL1 OFF)
    set(DETHRACE_PLATFORM_SDL2 OFF)
    set(DETHRACE_PLATFORM_SDL3 OFF)
    set(BRENDER_BUILD_DRIVERS OFF)

    # Allow us to explicitly set "/MLd"
    set(CMAKE_MSVC_RUNTIME_LIBRARY "" CACHE STRING "" FORCE)

    set(CMAKE_C_FLAGS_DEBUG "/Od /Oi /Zi /MLd")

    include("reccmp")
endif()

function(add_compile_flag_if_supported TARGET FLAG)
    cmake_parse_arguments(ARGS "" "" "LANGUAGES" ${ARGN})

    if(NOT ARGS_LANGUAGES)
        set(ARGS_LANGUAGES C CXX)
    endif()

    string(MAKE_C_IDENTIFIER "${FLAG}" FLAG_TO_IDENTIFIER)
    set(HAVE_FLAG_VARIABLE_NAME "HAVE_${FLAG_TO_IDENTIFIER}")
    check_c_compiler_flag("${FLAG}" "${HAVE_FLAG_VARIABLE_NAME}")

    if(${HAVE_FLAG_VARIABLE_NAME})
        string(REPLACE ";" "," ARGS_LANGUAGES "${ARGS_LANGUAGES}")
        target_compile_options("${TARGET}" PRIVATE "$<$<COMPILE_LANGUAGE:${ARGS_LANGUAGES}>:${FLAG}>")
    endif()
endfunction()

function(add_compile_flags_if_supported TARGET)
    foreach(FLAG ${ARGN})
        add_compile_flag_if_supported("${TARGET}" "${FLAG}")
    endforeach()
endfunction()

if(CMAKE_C_BYTE_ORDER STREQUAL "BIG_ENDIAN")
    set(WORDS_BIGENDIAN TRUE)
    add_definitions(-DBR_ENDIAN_BIG=1 -DBR_ENDIAN_LITTLE=0)
elseif(CMAKE_C_BYTE_ORDER STREQUAL "LITTLE_ENDIAN")
    set(WORDS_BIGENDIAN FALSE)
    add_definitions(-DBR_ENDIAN_BIG=0 -DBR_ENDIAN_LITTLE=1)
else()
    set(WORDS_BIGENDIAN FALSE)
    message(WARNING "Endianness could not be determined.")
endif()

set(count_sdl_platforms 0)

set(DETHRACE_PLATFORMS)

if(DETHRACE_PLATFORM_SDL1)
    find_package(SDL REQUIRED)
    list(APPEND DETHRACE_PLATFORMS SDL1)
    math(EXPR count_sdl_platforms "${count_sdl_platforms} + 1")
endif()

if(EMSCRIPTEN)
    # Web build: SDL2 comes from Emscripten's own port, there is nothing to find
    set(DETHRACE_NET_ENABLED OFF)
    add_library(SDL2::SDL2 INTERFACE IMPORTED)
    target_compile_options(SDL2::SDL2 INTERFACE "-sUSE_SDL=2")
    target_link_options(SDL2::SDL2 INTERFACE "-sUSE_SDL=2")
endif()

if(DETHRACE_PLATFORM_SDL2 AND NOT EMSCRIPTEN)
    find_package(SDL2 CONFIG)

    if(NOT SDL2_FOUND)
        find_package(SDL2 MODULE REQUIRED)
    endif()

    list(APPEND DETHRACE_PLATFORMS SDL2)
    math(EXPR count_sdl_platforms "${count_sdl_platforms} + 1")
elseif(DETHRACE_PLATFORM_SDL2)

    list(APPEND DETHRACE_PLATFORMS SDL2)
    math(EXPR count_sdl_platforms "${count_sdl_platforms} + 1")
endif()

if(DETHRACE_PLATFORM_SDL3)
    find_package(SDL3 CONFIG REQUIRED)
    list(APPEND DETHRACE_PLATFORMS SDL3)
    math(EXPR count_sdl_platforms "${count_sdl_platforms} + 1")
endif()

if(DETHRACE_PLATFORM_LAB)
    list(APPEND DETHRACE_PLATFORMS LAB)
endif()

if(count_sdl_platforms GREATER 1)
    # Force dynamic SDL when enabling 2 (or more) SDL platform backends
    set(dynamic_sdl_force TRUE)
else()
    # When no SDL backend is selected, disable dynamic SDL backend
    # Enabling one SDL backend is a don-t-care
    set(dynamic_sdl_force FALSE)
endif()

cmake_dependent_option(DETHRACE_PLATFORM_SDL_DYNAMIC "Load SDL dynamically" FALSE "count_sdl_platforms EQUAL 1" "${dynamic_sdl_force}")

if(NOT DETHRACE_PLATFORMS AND NOT MSVC_42_FOR_RECCMP)
    message(FATAL_ERROR "No platform drivers enabled")
endif()

add_subdirectory(lib/BRender-v1.3.2)
add_subdirectory(lib/libsmacker)
add_subdirectory(lib/inih)

if(DETHRACE_SOUND_ENABLED)
    add_subdirectory(lib/miniaudio)
    add_subdirectory(lib/stb)
endif()

if(DETHRACE_NET_ENABLED)
    add_subdirectory(lib/enet)
endif()

add_library(compile_with_werror INTERFACE)
add_subdirectory(src/harness)
add_subdirectory(src/S3)
add_subdirectory(src/smackw32)
add_subdirectory(src/DETHRACE)

if(BUILD_TESTS AND NOT MSVC_42_FOR_RECCMP AND NOT EMSCRIPTEN)
    enable_testing()
    add_subdirectory(test)
endif()

if(DETHRACE_WERROR)
    if(MSVC)
        target_compile_options(compile_with_werror INTERFACE /WX)
    else()
        target_compile_options(compile_with_werror INTERFACE -Werror)
    endif()
endif()

if(DETHRACE_INSTALL)
    include(InstallConfig)
endif()
