#include <QApplication>
#include <QCoreApplication>

#include <memory>

#include "common/demo_log.h"
#include "common/inspect_window.h"
#include "framework/vulkan_inspector.h"

// ---------------------------------------------------------------------------
// 第 05 章：Instance 与 Layer
//
// 只创建到 VkInstance 为止：
//   - 启用了哪些 layer / extension
//   - 系统里能看到几块 GPU
// 不创建 Surface/Device，方便把“实例级”和“设备级”分开观察。
// ---------------------------------------------------------------------------
int main(int argc, char** argv)
{
    QApplication app(argc, argv);
    app.setApplicationName("Vulkan Learning Notes - Ch05");

    InspectWindow window;
    window.setWindowTitle("Ch05 - Instance, Layers, Extensions");
    window.setStatus("Creating VkInstance...\n\nWatch the console for layers/extensions.");

    auto inspector = std::make_unique<VulkanInspector>(&window, "Ch05 - Instance");

    window.setOnReady([&]() {
        const bool validation = !QCoreApplication::arguments().contains("--no-validation");
        if (!inspector->createInstance(validation)) {
            window.setStatus("Failed to create VkInstance. See console.");
            return;
        }

        inspector->printInstanceInfo();

        if (!inspector->enumerateDevices()) {
            demo::logError("[gpu] no Vulkan-capable GPU found.");
            window.setStatus("Instance created, but no GPU found.");
            return;
        }

        demo::log("");
        demo::log("Vulkan-capable GPU count: " +
                  std::to_string(inspector->physicalDevices().size()));

        window.setStatus(
            "VkInstance created.\n"
            "Layers/extensions are printed in the console.\n\n"
            "Esc = quit. Use --quit-after <seconds> for automation.");
    });

    window.showAndRun();
    return app.exec();
}
