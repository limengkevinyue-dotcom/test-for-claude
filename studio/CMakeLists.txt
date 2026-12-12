# OpenSPH Studio: built as a subdirectory of the OpenSPH source tree, so it links
# the same `core` library as opensph-cli. packaging/build_deb.sh wires it in:
#   add_subdirectory(<repo>/studio studio)   with -DIMGUI_DIR=<Dear ImGui checkout>

find_package(OpenGL REQUIRED)
find_package(GLEW REQUIRED)
find_package(Threads REQUIRED)
find_package(PkgConfig REQUIRED)
pkg_check_modules(GLFW3 REQUIRED IMPORTED_TARGET glfw3)

if (NOT IMGUI_DIR)
    message(FATAL_ERROR "Set IMGUI_DIR to a Dear ImGui checkout")
endif()

add_executable(opensph-studio
    src/main.cpp
    src/Renderer.cpp
    src/Simulation.cpp src/Scene.cpp src/Editor.cpp
    ${IMGUI_DIR}/imgui.cpp
    ${IMGUI_DIR}/imgui_draw.cpp
    ${IMGUI_DIR}/imgui_tables.cpp
    ${IMGUI_DIR}/imgui_widgets.cpp
    ${IMGUI_DIR}/backends/imgui_impl_glfw.cpp
    ${IMGUI_DIR}/backends/imgui_impl_opengl3.cpp)

target_compile_features(opensph-studio PRIVATE cxx_std_17)
target_compile_definitions(opensph-studio PRIVATE STUDIO_VERSION="${CMAKE_PROJECT_VERSION}")
target_include_directories(opensph-studio PRIVATE
    ${CMAKE_SOURCE_DIR}/core
    ${IMGUI_DIR}
    ${IMGUI_DIR}/backends)
target_link_libraries(opensph-studio PRIVATE
    core
    GLEW::GLEW
    OpenGL::GL
    PkgConfig::GLFW3
    Threads::Threads)
