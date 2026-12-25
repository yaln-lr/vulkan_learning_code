#include <QApplication>
#include <QCoreApplication>
#include <QStringList>

#include <cstdint>
#include <memory>

#include "common/demo_log.h"
#include "common/inspect_window.h"
#include "framework/vulkan_inspector.h"

// ---------------------------------------------------------------------------
// 第 07 章：逻辑设备与队列
//
// 在 06 的基础上创建 VkDevice：
//   - 打印启用的队列族
//   - 打印 limits / features / device-local memory
//   - 提交一条空命令缓冲并等待 Fence，验证队列真的能用
// ---------------------------------------------------------------------------
int main(int argc, char** argv)
{
    QApplication app(argc, argv);
    app.setApplicationName("Vulkan Learning Notes - Ch07");

    InspectWindow window;
    window.setWindowTitle("Ch07 - Logical Device and Queues");
    window.setStatus("Creating VkDevice...");

    auto inspector = std::make_unique<VulkanInspector>(&window, "Ch07 - Logical Device");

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

        uint32_t forced = UINT32_MAX;
        const QStringList args = QCoreApplication::arguments();
        const int gpuIndex = args.indexOf("--gpu");
        if (gpuIndex >= 0 && gpuIndex + 1 < args.size()) {
            bool ok = false;
            const uint32_t value = args[gpuIndex + 1].toUInt(&ok);
            if (ok) {
                forced = value;
            }
        }

        uint32_t chosen = 0;
        if (forced != UINT32_MAX) {
            if (forced >= inspector->physicalDevices().size()) {
                window.setStatus("Invalid --gpu index.");
                return;
            }
            chosen = forced;
        } else {
            const auto best = inspector->findBestDevice();
            if (!best.has_value()) {
                window.setStatus("No suitable GPU.");
                return;
            }
            chosen = best.value();
        }

        if (!inspector->createDevice(chosen)) {
            window.setStatus("Failed to create VkDevice. See console.");
            return;
        }

        inspector->printDeviceInfo();
        inspector->submitEmptyCommandBuffer();

        const auto props = inspector->physicalDevice().getProperties();
        window.setStatus(
            "VkDevice created:\n" +
            std::string(props.deviceName.data()) +
            "\n\ngraphics family=" + std::to_string(inspector->graphicsFamily()) +
            ", present family=" + std::to_string(inspector->presentFamily()) +
            "\n\nEmpty command buffer submitted and fence waited.\n"
            "Esc = quit.");
    });

    window.setOnClose([&]() {
        inspector->waitIdle();
    });

    window.showAndRun();
    return app.exec();
}
