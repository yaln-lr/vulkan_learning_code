#include <QApplication>

#include <memory>

#include "common/demo_log.h"
#include "common/demo_window.h"
#include "framework/vulkan_context.h"

// ---------------------------------------------------------------------------
// 第 03 章：从代码看全流程
//
// 与第 01 章相同的三角形，但打开完整 trace：
//   - 初始化每一步 [init N]
//   - 每帧 [frame] i=... k=...
//   - resize 时 [resize]
//
// 正文会把这里的日志与 initVulkan()/drawFrame() 的 15+16 步一一对应。
// ---------------------------------------------------------------------------
class Ch03Window : public DemoWindow
{
public:
    Ch03Window()
    {
        setWindowTitle("Ch03 - Code Walkthrough");
        resize(960, 640);
    }

protected:
    bool initVulkan() override
    {
        m_context = std::make_unique<VulkanContext>(this, "Ch03 - Code Walkthrough");
        m_context->setTrace(true);
        m_context->setFrameCallback([](uint32_t frameIndex, uint32_t imageIndex) {
            demo::log("[callback] CPU frame slot i=" + std::to_string(frameIndex) +
                      ", swapchain image k=" + std::to_string(imageIndex));
        });

        if (!m_context->initialize()) {
            return false;
        }

        demo::log("");
        demo::log("Controls: Esc = quit, resize the window to watch [resize].");
        return true;
    }

    void drawFrame() override
    {
        m_context->drawFrame();
    }

    void onResize(const QSize&) override
    {
        if (m_context) {
            m_context->onResize();
        }
    }

private:
    std::unique_ptr<VulkanContext> m_context;
};

int main(int argc, char** argv)
{
    QApplication app(argc, argv);
    app.setApplicationName("Vulkan Learning Notes - Ch03");

    Ch03Window window;
    window.show();

    if (!window.initialize("Ch03 - Code Walkthrough")) {
        return 1;
    }

    window.setEscapeCallback([&app]() { app.quit(); });
    return app.exec();
}
