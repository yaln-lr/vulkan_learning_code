#include <QApplication>
#include <QCoreApplication>
#include <QStringList>

#include <cstdint>
#include <memory>

#include "common/demo_log.h"
#include "common/inspect_window.h"
#include "framework/vulkan_inspector.h"

// ---------------------------------------------------------------------------
// 第 06 章：物理设备与队列族
//
// 创建 Instance + Surface，然后：
//   - 枚举所有 GPU
//   - 打印队列族、内存堆/类型、Surface 能力
//   - 用评分函数选出“最合适”的一块
//   - --gpu=N 可以强制选择
// ---------------------------------------------------------------------------
int main(int argc, char** argv)
{
    QApplication app(argc, argv);
    app.setApplicationName("Vulkan Learning Notes - Ch06");

    InspectWindow window;
    window.setWindowTitle("Ch06 - Physical Devices and Queue Families");
    window.setStatus("Enumerating GPUs...\n\nSee console for queue families and memory heaps.");

    auto inspector = std::make_unique<VulkanInspector>(&window, "Ch06 - Devices");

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

        inspector->printInstanceInfo();
        inspector->printAllDevices();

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
            demo::log("");
            demo::log("[select] forced by --gpu=" + std::to_string(chosen));
        } else {
            const auto best = inspector->findBestDevice();
            if (!best.has_value()) {
                window.setStatus("No suitable GPU (graphics+present+swapchain).");
                return;
            }
            chosen = best.value();
            demo::log("");
            demo::log("[select] best device = " + std::to_string(chosen));
        }

        const auto props = inspector->physicalDevices()[chosen].getProperties();
        window.setStatus(
            "Selected GPU:\n" +
            std::string(props.deviceName.data()) +
            "\n\nQueue families / memory heaps / surface formats are in the console.\n"
            "Esc = quit. Try --gpu=N to force another device.");
    });

    window.showAndRun();
    return app.exec();
}
