cmake_minimum_required(VERSION 3.20)

project(VulkanLearningDemos LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)
set(CMAKE_EXPORT_COMPILE_COMMANDS ON)

# 本项目不用 Q_OBJECT/信号槽；关掉 AUTOMOC，避免 Qt 工具在非 ASCII 路径下生成 moc 文件。
set(CMAKE_AUTOMOC OFF)
set(CMAKE_AUTOUIC OFF)
set(CMAKE_AUTORCC OFF)

if(NOT WIN32)
    message(FATAL_ERROR "These demos currently target Windows: Qt winId() -> HWND -> VkSurfaceKHR.")
endif()

# ---------------------------------------------------------------------------
# 依赖路径：与 F:\YalnEngine\.vscode 保持一致
# ---------------------------------------------------------------------------
set(VULKAN_SDK "D:/VulkanSDK/1.4.341.1" CACHE PATH "Vulkan SDK root")
set(Qt6_DIR "D:/QT6/6.11.0/mingw_64/lib/cmake/Qt6" CACHE PATH "Qt6 CMake package dir")

find_package(Qt6 REQUIRED COMPONENTS Core Gui Widgets)

find_program(GLSLC_EXECUTABLE
    NAMES glslc
    HINTS "${VULKAN_SDK}/Bin"
    REQUIRED
)

find_library(VULKAN_LIBRARY
    NAMES vulkan-1
    HINTS "${VULKAN_SDK}/Lib"
    REQUIRED
)

message(STATUS "Vulkan SDK : ${VULKAN_SDK}")
message(STATUS "glslc      : ${GLSLC_EXECUTABLE}")
message(STATUS "vulkan lib : ${VULKAN_LIBRARY}")
message(STATUS "Qt6        : ${Qt6_DIR}")

# ---------------------------------------------------------------------------
# 公共层：窗口、日志、工具、Vulkan 上下文
# 只放“每章都要用、但和本章主题无关”的样板；Vulkan 关键流程仍然可读。
# ---------------------------------------------------------------------------
add_library(demo_common STATIC
    common/demo_window.cpp
    common/demo_window.h
    common/inspect_window.cpp
    common/inspect_window.h
    common/demo_util.cpp
    common/demo_util.h
    framework/vulkan_context.cpp
    framework/vulkan_context.h
    framework/vulkan_inspector.cpp
    framework/vulkan_inspector.h
    framework/render_structure_probe.cpp
    framework/render_structure_probe.h
)

target_include_directories(demo_common PUBLIC
    ${CMAKE_CURRENT_SOURCE_DIR}
    ${VULKAN_SDK}/Include
)

target_compile_definitions(demo_common PUBLIC
    VK_USE_PLATFORM_WIN32_KHR
    NOMINMAX
    WIN32_LEAN_AND_MEAN
)

target_link_libraries(demo_common PUBLIC
    Qt6::Core
    Qt6::Gui
    Qt6::Widgets
    ${VULKAN_LIBRARY}
)

if(MSVC)
    target_compile_options(demo_common PRIVATE /W4 /utf-8)
else()
    target_compile_options(demo_common PRIVATE -Wall -Wextra -Wpedantic)
endif()

include(cmake/ShaderCompile.cmake)

# ---------------------------------------------------------------------------
# add_demo：每章一个独立可执行文件
#   add_demo(ch01_overview SOURCES main.cpp)
#   add_demo(ch03_code_walkthrough SOURCES main.cpp
#            SHADER_DIR ${CMAKE_CURRENT_SOURCE_DIR}/../ch01_overview/shaders)
# ---------------------------------------------------------------------------
function(add_demo NAME)
    cmake_parse_arguments(DEMO "" "SHADER_DIR" "SOURCES" ${ARGN})

    if(NOT DEMO_SOURCES)
        message(FATAL_ERROR "add_demo(${NAME}) needs SOURCES")
    endif()

    if(NOT DEMO_SHADER_DIR)
        if(EXISTS "${CMAKE_CURRENT_SOURCE_DIR}/shaders")
            set(DEMO_SHADER_DIR "${CMAKE_CURRENT_SOURCE_DIR}/shaders")
        endif()
    endif()

    add_executable(${NAME} ${DEMO_SOURCES})
    target_link_libraries(${NAME} PRIVATE demo_common)

    set_target_properties(${NAME} PROPERTIES
        RUNTIME_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}/bin"
    )

    if(MSVC)
        target_compile_options(${NAME} PRIVATE /W4 /utf-8)
    else()
        target_compile_options(${NAME} PRIVATE -Wall -Wextra -Wpedantic)
    endif()

    if(DEMO_SHADER_DIR)
        add_shader_target(${NAME} "${DEMO_SHADER_DIR}")
    endif()
endfunction()

add_subdirectory(chapters/ch01_overview)
add_subdirectory(chapters/ch02_lifetime)
add_subdirectory(chapters/ch03_code_walkthrough)
add_subdirectory(chapters/ch05_instance)
add_subdirectory(chapters/ch06_devices)
add_subdirectory(chapters/ch07_device)
add_subdirectory(chapters/ch08_surface)
add_subdirectory(chapters/ch09_swapchain)
add_subdirectory(chapters/ch10_swapchain_rebuild)
add_subdirectory(chapters/ch11_image_view)
add_subdirectory(chapters/ch12_renderpass)
add_subdirectory(chapters/ch13_renderpass_dependency)
add_subdirectory(chapters/ch14_framebuffer_viewport)
add_subdirectory(chapters/ch18_raster_depth)
add_subdirectory(chapters/ch24_texture)
add_subdirectory(chapters/ch34_compute)
add_subdirectory(chapters/ch35_dynamic_rendering)
