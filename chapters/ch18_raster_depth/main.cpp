#include <QApplication>

#include <memory>

#include "common/demo_log.h"
#include "common/demo_window.h"
#include "framework/vulkan_context.h"

// ---------------------------------------------------------------------------
// 第 18 章：光栅化与深度测试
//
// 两个重叠三角形：前面的小三角形先画，后面的大三角形后画。
// 开深度测试时，后面的不会盖住前面的；关掉深度测试就会反过来。
// demo 用 enableDepth=true 创建上下文。
// ---------------------------------------------------------------------------
class Ch18Window : public DemoWindow
{
public:
    Ch18Window()
    {
        setWindowTitle("Ch18 - Rasterization and Depth Test");
        resize(960, 640);
    }

protected:
    bool initVulkan() override
    {
        m_context = std::make_unique<VulkanContext>(
            this, "Ch18 - Rasterization/Depth", true);
        m_context->setTrace(false);
        if (!m_context->initialize()) {
            return false;
        }

        demo::log("");
        demo::log("Two overlapping triangles, depth test enabled.");
        demo::log("Front triangle is drawn first; back triangle is drawn second.");
        demo::log("With depth: front wins. Without depth: back would cover it.");
        demo::log("Esc = quit, R = force swapchain rebuild.");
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
        if (key == Qt::Key_R) {
            m_context->requestSwapchainRecreate();
        }
    }

private:
    std::unique_ptr<VulkanContext> m_context;
};

int main(int argc, char** argv)
{
    QApplication app(argc, argv);
    app.setApplicationName("Vulkan Learning Notes - Ch18");

    Ch18Window window;
    window.show();

    if (!window.initialize("Ch18 - Rasterization and Depth Test")) {
        return 1;
    }

    window.setEscapeCallback([&app]() { app.quit(); });
    return app.exec();
}
