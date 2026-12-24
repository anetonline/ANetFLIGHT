cmake_minimum_required(VERSION 3.20)
project(anetflight C)

set(CMAKE_C_STANDARD 99)
set(CMAKE_C_STANDARD_REQUIRED ON)
if(NOT CMAKE_BUILD_TYPE)
    set(CMAKE_BUILD_TYPE Release)
endif()

# OpenDoors is vendored as a plain copy of github.com/RealDeuce/OpenDoors.
set(OPENDOORS_BUILD_EXAMPLES OFF CACHE BOOL "" FORCE)
set(BUILD_TESTING OFF CACHE BOOL "" FORCE)
add_subdirectory(third_party/OpenDoors)

# ANetFLIGHT is a console door on every platform.  On Windows it must link
# OpenDoors::StaticConsole: with plain OpenDoors::Static it links fine but
# OpenDoors refuses to start under a console host.
if(WIN32)
    set(OPENDOORS_LINK_TARGET OpenDoors::StaticConsole)
else()
    set(OPENDOORS_LINK_TARGET OpenDoors::Static)
endif()

add_executable(anetflight src/main.c src/term.c src/caps.c src/pal.c src/hd_data.c src/snd.c src/sfx_data.c src/music_data.c src/gfx.c src/world.c src/sim.c src/view.c src/flight.c src/pilot.c src/ibbs.c)
target_compile_options(anetflight PRIVATE -Wall -Wextra)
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
target_link_libraries(anetflight PRIVATE ${OPENDOORS_LINK_TARGET})
