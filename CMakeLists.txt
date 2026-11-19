cmake_minimum_required(VERSION 4.5.0)

project(Thoughtcrime
    VERSION 0
    LANGUAGES C
)

set(CMAKE_C_STANDARD 23)
set(CMAKE_C_STANDARD_REQUIRED ON)

# Find SDL2
find_package(SDL2 REQUIRED)

# Configure LVGL
set(LV_CONF_PATH
    "${CMAKE_CURRENT_SOURCE_DIR}/lv_conf.h"
    CACHE STRING "" FORCE
)

# Include stuff
add_subdirectory(external/lvgl)
add_subdirectory(external/SDL)


# Create application
add_executable(thoughtcrime
    src/main.c
)

# Include project headers
target_include_directories(thoughtcrime PRIVATE
    include
)

# Link dependencies
target_link_libraries(thoughtcrime PRIVATE
    lvgl
    SDL2::SDL2
)
