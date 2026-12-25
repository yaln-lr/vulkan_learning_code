#include <QApplication>

#include <memory>

#include "common/demo_log.h"
#include "common/inspect_window.h"
#include "framework/render_structure_probe.h"
#include "framework/vulkan_inspector.h"

// ---------------------------------------------------------------------------
// 第 13 章：RenderPass（下）
//
// 与 ch12 相同的双子通道结构，但故意省略 subpass dependency。
// 只验证结构与录制；真正读取 input attachment 时，这会是未定义行为。
// ---------------------------------------------------------------------------
int main(int argc, char** argv)
{
    QApplication app(argc, argv);
    app.setApplicationName("Vulkan Learning Notes - Ch13");

    InspectWindow window;
    window.setWindowTitle("Ch13 - RenderPass (no dependency)");
    window.setStatus("Creating RenderPass WITHOUT dependency...\n\nSee console for why this is a bad idea.");

    auto inspector = std::make_unique<VulkanInspector>(&window, "Ch13 - RenderPass Dependency");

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
            RenderStructureProbe probe(*inspector, false, "RenderPass WITHOUT dependency");
            probe.run();
            window.setStatus(
                "Two-subpass RenderPass created, but no dependency.\n"
                "subpass 1 reads input attachment without a sync guarantee.\n"
                "This records fine; a real draw would be undefined behavior.\n\n"
                "See console. Esc = quit.");
        } catch (const std::exception& e) {
            demo::logError(std::string("[ch13] ") + e.what());
            window.setStatus("Probe failed. See console.");
        }
    });

    window.setOnClose([&]() { inspector->waitIdle(); });
    window.showAndRun();
    return app.exec();
}
