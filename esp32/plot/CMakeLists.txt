cmake_minimum_required(VERSION 3.16)
project(esp32_real_time_monitor)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)

# Fetch ImGui + ImPlot
include(FetchContent)
FetchContent_Declare(imgui
    GIT_REPOSITORY https://github.com/ocornut/imgui.git
    GIT_TAG v1.91.8
)
FetchContent_Declare(implot
    GIT_REPOSITORY https://github.com/epezent/implot.git
    GIT_TAG v0.16
)

FetchContent_MakeAvailable(imgui implot)

# Find SDL2 (best backend for macOS/Linux)
find_package(SDL2 REQUIRED)
find_library(OPENGL_FRAMEWORK OpenGL)
find_library(COREVIDEO_FRAMEWORK CoreVideo)
add_compile_options(-Wno-deprecated-declarations)

add_executable(esp_monitor
    main.cpp
    ${imgui_SOURCE_DIR}/imgui.cpp
    ${imgui_SOURCE_DIR}/imgui_draw.cpp
    ${imgui_SOURCE_DIR}/imgui_tables.cpp
    ${imgui_SOURCE_DIR}/imgui_widgets.cpp
    ${imgui_SOURCE_DIR}/backends/imgui_impl_sdl2.cpp
    ${imgui_SOURCE_DIR}/backends/imgui_impl_opengl3.cpp
    ${implot_SOURCE_DIR}/implot.cpp
    ${implot_SOURCE_DIR}/implot_items.cpp
)

target_include_directories(esp_monitor PRIVATE
    ${imgui_SOURCE_DIR}
    ${imgui_SOURCE_DIR}/backends
    ${implot_SOURCE_DIR}
    /Users/anthony/Documents/Code/faraday/esp32/plot/include
    /opt/homebrew/Cellar/glfw/3.4/include/GLFW
)

target_link_libraries(esp_monitor 
    PRIVATE 
    SDL2::SDL2
    ${OPENGL_FRAMEWORK}
    ${COREVIDEO_FRAMEWORK}
    )
