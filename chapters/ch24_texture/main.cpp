#include <QApplication>
#include <QKeyEvent>

#include <memory>

#include "common/demo_log.h"
#include "common/demo_window.h"
#include "framework/vulkan_context.h"

// ---------------------------------------------------------------------------
// 第 24/25/26/27/28 章：纹理 + Sampler + 描述符 + UBO
//
// VulkanContext(enableTexture=true)：
//   - 创建 64x64 程序化棋盘格
//   - 上传到 device-local image，转 SHADER_READ_ONLY
//   - 创建 linear/repeat Sampler
//   - descriptor set: binding 0 = UBO, binding 1 = combined image sampler
// 片段着色器采样棋盘格，并与顶点色相乘。
// ---------------------------------------------------------------------------
class Ch24Window : public DemoWindow
{
public:
    Ch24Window()
    {
        setWindowTitle("Ch24 - Texture, Sampler, Descriptors");
        resize(960, 640);
    }

protected:
    bool initVulkan() override
    {
        m_context = std::make_unique<VulkanContext>(
            this, "Ch24 - Texture/Sampler", false, true);
        m_context->setTrace(true);
        if (!m_context->initialize()) {
            return false;
        }

        demo::log("");
        demo::log("Controls: R = rebuild swapchain, Esc = quit");
        demo::log("Texture: 64x64 checkerboard, linear filter, repeat wrap.");
        demo::log("Descriptor set: binding 0 = UBO, binding 1 = sampler2D.");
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
    app.setApplicationName("Vulkan Learning Notes - Ch24");

    Ch24Window window;
    window.show();

    if (!window.initialize("Ch24 - Texture, Sampler, Descriptors")) {
        return 1;
    }

    window.setEscapeCallback([&app]() { app.quit(); });
    return app.exec();
}
