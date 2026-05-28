cmake_minimum_required(VERSION 3.16)

project(plasma_terminal_demo LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)

find_package(SDL2 REQUIRED)
find_package(SDL2_mixer REQUIRED)

add_executable(plasma plasma.cpp)

target_compile_options(plasma PRIVATE
    -Wall
    -Wextra
    -Wpedantic
    -O2
)

target_include_directories(plasma PRIVATE ${SDL2_INCLUDE_DIRS})
target_link_libraries(plasma PRIVATE ${SDL2_LIBRARIES})

if(TARGET SDL2_mixer::SDL2_mixer)
    target_link_libraries(plasma PRIVATE SDL2_mixer::SDL2_mixer)
else()
    target_link_libraries(plasma PRIVATE ${SDL2_MIXER_LIBRARIES})
    target_include_directories(plasma PRIVATE ${SDL2_MIXER_INCLUDE_DIRS})
endif()
