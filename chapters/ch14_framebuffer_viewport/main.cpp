#include <QApplication>
#include <QKeyEvent>

#include <memory>

#include "common/demo_log.h"
#include "common/demo_window.h"
#include "framework/vulkan_context.h"

// ---------------------------------------------------------------------------
// 第 14 章：Framebuffer 与动态视口
//
// V 切换分屏（两个 viewport 画同一个三角形）；R 强制重建交换链/管线。
// 观察 pipeline rebuild count：动态视口让 resize 不必因尺寸重建管线，
// demo 为了演示重建路径仍会重建 RenderPass/Pipeline。
// ---------------------------------------------------------------------------
class Ch14Window : public DemoWindow
{
public:
    Ch14Window()
    {
        setWindowTitle("Ch14 - Framebuffer and Dynamic Viewport");
        resize(960, 640);
    }

protected:
    bool initVulkan() override
    {
        m_context = std::make_unique<VulkanContext>(this, "Ch14 - Framebuffer/Viewport");
        m_context->setTrace(false);
        if (!m_context->initialize()) {
            return false;
        }

        lastPipelineCount = m_context->pipelineRebuildCount();
        demo::log("");
        demo::log("Controls: V = split viewport, R = force rebuild, Esc = quit");
        demo::log("Pipeline rebuild count: " + std::to_string(lastPipelineCount));
        return true;
    }

    void drawFrame() override
    {
        m_context->drawFrame();

        const int count = m_context->pipelineRebuildCount();
        if (count != lastPipelineCount) {
            lastPipelineCount = count;
            demo::log("[ch14] pipeline rebuild count = " + std::to_string(count));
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
        if (key == Qt::Key_V) {
            m_context->setSplitViewport(!m_context->splitViewport());
            demo::log(std::string("[ch14] split viewport = ") +
                      (m_context->splitViewport() ? "on" : "off"));
        } else if (key == Qt::Key_R) {
            demo::log("[ch14] force swapchain/pipeline rebuild.");
            m_context->requestSwapchainRecreate();
        }
    }

private:
    std::unique_ptr<VulkanContext> m_context;
    int lastPipelineCount = 0;
};

int main(int argc, char** argv)
{
    QApplication app(argc, argv);
    app.setApplicationName("Vulkan Learning Notes - Ch14");

    Ch14Window window;
    window.show();

    if (!window.initialize("Ch14 - Framebuffer and Dynamic Viewport")) {
        return 1;
    }

    window.setEscapeCallback([&app]() { app.quit(); });
    return app.exec();
}
