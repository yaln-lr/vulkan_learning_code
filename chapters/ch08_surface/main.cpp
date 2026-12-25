#include <QApplication>
#include <QSize>

#include <cstdint>
#include <memory>

#include "common/demo_log.h"
#include "common/inspect_window.h"
#include "framework/vulkan_inspector.h"

// ---------------------------------------------------------------------------
// 第 08 章：Surface
//
// 创建 Instance + Surface，但不创建设备/交换链：
//   - 打印 surface capabilities / formats / present modes
//   - 拖动窗口，重新查询 currentExtent
// 这样能把“窗口系统契约”和“GPU 图像队列”分开看。
// ---------------------------------------------------------------------------
int main(int argc, char** argv)
{
    QApplication app(argc, argv);
    app.setApplicationName("Vulkan Learning Notes - Ch08");

    InspectWindow window;
    window.setWindowTitle("Ch08 - Surface (resize me)");
    window.setStatus("Creating VkSurfaceKHR...\n\nResize the window to re-query capabilities.");

    auto inspector = std::make_unique<VulkanInspector>(&window, "Ch08 - Surface");

    uint32_t chosenDevice = 0;
    bool chosen = false;

    window.setOnReady([&]() {
        if (!inspector->createInstance(true)) {
            window.setStatus("Failed to create VkInstance.");
            return;
        }
        if (!inspector->createSurface()) {
            window.setStatus("Failed to create VkSurfaceKHR.");
            return;
        }
        if (!inspector->enumerateDevices()) {
            window.setStatus("No Vulkan-capable GPU found.");
            return;
        }

        const auto best = inspector->findBestDevice();
        if (!best.has_value()) {
            window.setStatus("No suitable GPU with surface support.");
            return;
        }

        chosenDevice = best.value();
        chosen = true;
        inspector->printSurfaceInfo(chosenDevice);

        window.setStatus(
            "VkSurfaceKHR created.\n"
            "Capabilities/formats/present modes are in the console.\n\n"
            "Resize the window: currentExtent should change on most platforms.\n"
            "Esc = quit.");
    });

    window.setOnResize([&](const QSize& size) {
        if (!chosen) {
            return;
        }

        demo::log("");
        demo::log("[resize] window " + std::to_string(size.width()) + "x" +
                  std::to_string(size.height()) + " -> re-query surface");
        inspector->printSurfaceInfo(chosenDevice);

        const auto cap = inspector->physicalDevices()[chosenDevice]
                             .getSurfaceCapabilitiesKHR(*inspector->surface());
        window.setStatus(
            "VkSurfaceKHR created.\n"
            "window: " + std::to_string(size.width()) + "x" + std::to_string(size.height()) +
            "\nsurface currentExtent: " + std::to_string(cap.currentExtent.width) + "x" +
            std::to_string(cap.currentExtent.height) +
            "\n\n(Re-queried on resize; see console.)");
    });

    window.showAndRun();
    return app.exec();
}
