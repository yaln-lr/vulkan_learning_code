#include <QApplication>
#include <QKeyEvent>

#include <memory>

#include "common/demo_log.h"
#include "common/demo_window.h"
#include "framework/vulkan_context.h"

// ---------------------------------------------------------------------------
// 第 10 章：交换链（下）
//
// 按键 R 强制重建交换链；拖动窗口也会触发重建。
// 观察 [resize] 日志、pipeline rebuild count、present mode / image count。
// ---------------------------------------------------------------------------
class Ch10Window : public DemoWindow
{
public:
    Ch10Window()
    {
        setWindowTitle("Ch10 - Swapchain Rebuild");
        resize(960, 640);
    }

protected:
    bool initVulkan() override
    {
        m_context = std::make_unique<VulkanContext>(this, "Ch10 - Swapchain Rebuild");
        m_context->setTrace(true);
        if (!m_context->initialize()) {
            return false;
        }

        lastPipelineCount = m_context->pipelineRebuildCount();
        demo::log("");
        demo::log("Controls: R = force swapchain rebuild, Esc = quit");
        demo::log("Resize the window to trigger OUT_OF_DATE/SUBOPTIMAL rebuild.");
        printState();
        return true;
    }

    void drawFrame() override
    {
        m_context->drawFrame();

        const int count = m_context->pipelineRebuildCount();
        if (count != lastPipelineCount) {
            lastPipelineCount = count;
            demo::log("[ch10] pipeline rebuild count = " + std::to_string(count));
            printState();
        }
    }

    void onResize(const QSize&) override
    {
        if (m_context) {
            m_context->onResize();
        }
    }

    void onKeyPress(int key) override
    {
        if (key == Qt::Key_R) {
            demo::log("[ch10] force swapchain rebuild requested.");
            m_context->requestSwapchainRecreate();
        }
    }

private:
    void printState()
    {
        demo::log("[ch10] present mode = " + vk::to_string(m_context->presentMode()) +
                  ", images = " + std::to_string(m_context->swapchainImageCount()) +
                  ", extent = " + std::to_string(m_context->extent().width) + "x" +
                  std::to_string(m_context->extent().height));
    }

    std::unique_ptr<VulkanContext> m_context;
    int lastPipelineCount = 0;
};

int main(int argc, char** argv)
{
    QApplication app(argc, argv);
    app.setApplicationName("Vulkan Learning Notes - Ch10");

    Ch10Window window;
    window.show();

    if (!window.initialize("Ch10 - Swapchain Rebuild")) {
        return 1;
    }

    window.setEscapeCallback([&app]() { app.quit(); });
    return app.exec();
}
