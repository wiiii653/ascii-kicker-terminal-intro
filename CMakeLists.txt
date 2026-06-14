cmake_minimum_required(VERSION 3.16)

project(plasma_terminal_demo LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)

# Try pkg-config first, fall back to CMake find modules
find_package(PkgConfig QUIET)

if(PkgConfig_FOUND)
    pkg_check_modules(SDL2 sdl2 QUIET IMPORTED_TARGET)
    pkg_check_modules(SDL2_MIXER SDL2_mixer QUIET IMPORTED_TARGET)
endif()

add_executable(plasma plasma.cpp)

target_compile_options(plasma PRIVATE
    $<$<COMPILE_LANGUAGE:CXX>:-Wall -Wextra -Wpedantic -O2>
)

if(SDL2_FOUND AND SDL2_MIXER_FOUND)
    target_link_libraries(plasma PRIVATE PkgConfig::SDL2 PkgConfig::SDL2_MIXER)
else()
    # Fallback: CMake find modules
    find_package(SDL2 REQUIRED)
    find_package(SDL2_mixer REQUIRED)

    if(TARGET SDL2::SDL2)
        target_link_libraries(plasma PRIVATE SDL2::SDL2)
    else()
        target_include_directories(plasma PRIVATE ${SDL2_INCLUDE_DIRS})
        target_link_libraries(plasma PRIVATE ${SDL2_LIBRARIES})
    endif()

    if(TARGET SDL2_mixer::SDL2_mixer)
        target_link_libraries(plasma PRIVATE SDL2_mixer::SDL2_mixer)
    else()
        target_link_libraries(plasma PRIVATE ${SDL2_MIXER_LIBRARIES})
        target_include_directories(plasma PRIVATE ${SDL2_MIXER_INCLUDE_DIRS})
    endif()
endif()

include(GNUInstallDirs)

install(TARGETS plasma RUNTIME DESTINATION ${CMAKE_INSTALL_BINDIR})
install(FILES ascii_logos.txt ascii_kicker.mp3 DESTINATION ${CMAKE_INSTALL_DATADIR}/plasma)
