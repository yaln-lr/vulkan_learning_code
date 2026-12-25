#include <QApplication>
#include <QKeyEvent>

#include <memory>

#include "common/demo_log.h"
#include "common/demo_window.h"
#include "framework/vulkan_context.h"

// ---------------------------------------------------------------------------
// 第 09 章：交换链（上）
//
// 按键 1 循环切换 present mode（FIFO / MAILBOX / IMMEDIATE / ...）。
// 每次切换都会重建交换链；观察控制台的 request/创建日志和画面节奏。
// ---------------------------------------------------------------------------
class Ch09Window : public DemoWindow
{
public:
    Ch09Window()
    {
        setWindowTitle("Ch09 - Swapchain Present Modes");
        resize(960, 640);
    }

protected:
    bool initVulkan() override
    {
        m_context = std::make_unique<VulkanContext>(this, "Ch09 - Swapchain");
        m_context->setTrace(false);
        if (!m_context->initialize()) {
            return false;
        }

        demo::log("");
        demo::log("Controls: 1 = cycle present mode, Esc = quit");
        demo::log("Present mode: " + vk::to_string(m_context->presentMode()));
        demo::log("Swapchain images: " + std::to_string(m_context->swapchainImageCount()));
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

    void onKeyPress(int key) override
    {
        if (key == Qt::Key_1) {
            m_context->cyclePresentMode();
            demo::log("[ch09] requested present mode switch; recreate happens next frame.");
        }
    }

private:
    std::unique_ptr<VulkanContext> m_context;
};

int main(int argc, char** argv)
{
    QApplication app(argc, argv);
    app.setApplicationName("Vulkan Learning Notes - Ch09");

    Ch09Window window;
    window.show();

    if (!window.initialize("Ch09 - Swapchain Present Modes")) {
        return 1;
    }

    window.setEscapeCallback([&app]() { app.quit(); });
    return app.exec();
}
