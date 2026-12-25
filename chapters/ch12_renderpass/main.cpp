#include <QApplication>

#include <memory>

#include "common/demo_log.h"
#include "common/inspect_window.h"
#include "framework/render_structure_probe.h"
#include "framework/vulkan_inspector.h"

// ---------------------------------------------------------------------------
// 第 12 章：RenderPass（上）
//
// 创建一个双子通道 RenderPass：
//   subpass 0 写颜色附件
//   subpass 1 把同一附件作为 input attachment
// 带正确的 subpass dependency；只验证结构 + 录制 begin/next/end。
// ---------------------------------------------------------------------------
int main(int argc, char** argv)
{
    QApplication app(argc, argv);
    app.setApplicationName("Vulkan Learning Notes - Ch12");

    InspectWindow window;
    window.setWindowTitle("Ch12 - RenderPass (with dependency)");
    window.setStatus("Creating two-subpass RenderPass...\n\nSee console for attachments/subpasses.");

    auto inspector = std::make_unique<VulkanInspector>(&window, "Ch12 - RenderPass");

    window.setOnReady([&]() {
        if (!inspector->createInstance(true) ||
            !inspector->createSurface() ||
            !inspector->enumerateDevices()) {
            window.setStatus("Vulkan init failed. See console.");
            return;
        }

        const auto best = inspector->findBestDevice();
        if (!best.has_value() || !inspector->createDevice(best.value())) {
            window.setStatus("No suitable GPU / device creation failed.");
            return;
        }

        try {
            RenderStructureProbe probe(*inspector, true, "RenderPass with dependency");
            probe.run();
            window.setStatus(
                "Two-subpass RenderPass created:\n"
                "  subpass 0: color attachment\n"
                "  subpass 1: input attachment\n"
                "  dependency: 0 -> 1\n\n"
                "See console for details. Esc = quit.");
        } catch (const std::exception& e) {
            demo::logError(std::string("[ch12] ") + e.what());
            window.setStatus("Probe failed. See console.");
        }
    });

    window.setOnClose([&]() { inspector->waitIdle(); });
    window.showAndRun();
    return app.exec();
}
