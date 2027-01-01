cmake_minimum_required(VERSION 3.20)
project(anetflight C CXX)

set(CMAKE_C_STANDARD 99)
set(CMAKE_C_STANDARD_REQUIRED ON)
set(CMAKE_CXX_STANDARD 11)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
if(NOT CMAKE_BUILD_TYPE)
    set(CMAKE_BUILD_TYPE Release)
endif()

# OpenDoors is vendored as a plain copy of github.com/RealDeuce/OpenDoors.
set(OPENDOORS_BUILD_EXAMPLES OFF CACHE BOOL "" FORCE)
set(BUILD_TESTING OFF CACHE BOOL "" FORCE)
add_subdirectory(third_party/OpenDoors)

# The JPEG XL encoder behind the HD view (see its README.anetflight).
file(GLOB JXL_TINY_SRC CONFIGURE_DEPENDS third_party/jxl_tiny/encoder/*.cc
     third_party/jxl_tiny/encoder/base/*.cc third_party/jxl_tiny/hwy/*.cc)
add_library(jxl_tiny STATIC ${JXL_TINY_SRC})
target_include_directories(jxl_tiny PUBLIC third_party/jxl_tiny)
target_compile_definitions(jxl_tiny PUBLIC HWY_STATIC_DEFINE)
target_compile_options(jxl_tiny PRIVATE -w -fno-exceptions -fno-rtti)
if(CMAKE_SYSTEM_PROCESSOR MATCHES "aarch64|arm64")
    # Plain NEON: this copy doesn't compile for SVE (and no Raspberry Pi has it).
    target_compile_definitions(jxl_tiny PUBLIC HWY_DISABLED_TARGETS=0xF000000)
elseif(MINGW)
    # GCC doesn't align AVX variables on the Windows stack: SSE4 at most.
    target_compile_definitions(jxl_tiny PUBLIC HWY_DISABLED_TARGETS=0x380)
endif()

# ANetFLIGHT is a console door on every platform.  On Windows it must link
# OpenDoors::StaticConsole: with plain OpenDoors::Static it links fine but
# OpenDoors refuses to start under a console host.
if(WIN32)
    set(OPENDOORS_LINK_TARGET OpenDoors::StaticConsole)
else()
    set(OPENDOORS_LINK_TARGET OpenDoors::Static)
endif()

add_executable(anetflight src/main.c src/seat.c src/term.c src/pad.c src/caps.c src/pal.c src/hd_data.c src/snd.c src/sfx_data.c src/music_data.c src/gfx.c src/world.c src/sim.c src/view.c src/scene.c src/pic.cc src/flight.c src/pilot.c src/ibbs.c)
target_compile_options(anetflight PRIVATE -Wall -Wextra)
set_source_files_properties(src/scene.c PROPERTIES COMPILE_OPTIONS "-O3;-fno-math-errno;-fno-trapping-math")
if(ANF_TESTING)
    target_compile_definitions(anetflight PRIVATE ANF_TESTING)
endif()
if(WIN32)
    # The resource object only defines resources, so a static library would
    # drop it; add it directly so the local window's toolbar icons appear.
    target_sources(anetflight PRIVATE ${CMAKE_CURRENT_SOURCE_DIR}/third_party/OpenDoors/src/ODRes.rc)
    target_link_libraries(anetflight PRIVATE winhttp)
else()
    target_link_libraries(anetflight PRIVATE m)
endif()
target_link_libraries(anetflight PRIVATE ${OPENDOORS_LINK_TARGET} jxl_tiny)
if(MINGW)
    target_link_options(anetflight PRIVATE -static)      # no libstdc++ / libgcc DLLs beside the door
endif()
