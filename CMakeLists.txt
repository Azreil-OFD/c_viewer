cmake_minimum_required(VERSION 3.18)
project(c_viewer CXX)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)

# ── Find dependencies ─────────────────────────────────────────────────────────
find_package(PkgConfig REQUIRED)

# SDL2
pkg_check_modules(SDL2       REQUIRED sdl2)
pkg_check_modules(SDL2_IMAGE REQUIRED SDL2_image)

# libmpv
pkg_check_modules(MPV REQUIRED mpv)

# ── Target ────────────────────────────────────────────────────────────────────
add_executable(c_viewer main.cpp)

target_include_directories(c_viewer PRIVATE
    ${SDL2_INCLUDE_DIRS}
    ${SDL2_IMAGE_INCLUDE_DIRS}
    ${MPV_INCLUDE_DIRS}
)

target_link_libraries(c_viewer PRIVATE
    ${SDL2_LIBRARIES}
    ${SDL2_IMAGE_LIBRARIES}
    ${MPV_LIBRARIES}
)

target_compile_options(c_viewer PRIVATE
    ${SDL2_CFLAGS_OTHER}
    ${MPV_CFLAGS_OTHER}
    -Wall -Wextra -O2
)

# ── Install (optional, for deployment) ────────────────────────────────────────
install(TARGETS c_viewer DESTINATION bin)
