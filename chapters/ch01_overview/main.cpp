#include <QApplication>

#include <memory>

#include "common/demo_log.h"
#include "common/demo_window.h"
#include "framework/vulkan_context.h"

// ---------------------------------------------------------------------------
// 第 01 章：渲染流程总览
//
// 这个 demo 故意把 VulkanContext 的初始化步骤打出来，让你看到：
//   初始化（一次） -> 每帧 drawFrame（重复） -> 析构（一次）
//
// 重点不是“画三角形”，而是观察对象创建顺序和每帧的 i/k 两个索引。
// ---------------------------------------------------------------------------
class Ch01Window : public DemoWindow
{
public:
    Ch01Window()
    {
        setWindowTitle("Ch01 - Render Flow Overview");
        resize(960, 640);
    }

protected:
    bool initVulkan() override
    {
        m_context = std::make_unique<VulkanContext>(this, "Ch01 - Render Flow Overview");
        m_context->setTrace(true);

        if (!m_context->initialize()) {
            return false;
        }

        demo::log("");
        demo::log("Controls: Esc = quit");
        demo::log("Watch the console: [init] is once, [frame] is every frame.");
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
    app.setApplicationName("Vulkan Learning Notes - Ch01");

    Ch01Window window;
    window.show();

    if (!window.initialize("Ch01 - Render Flow Overview")) {
        return 1;
    }

    window.setEscapeCallback([&app]() { app.quit(); });
    return app.exec();
}
