#pragma once

#include <QWidget>

#include <functional>
#include <string_view>

class QTimer;
class QKeyEvent;
class QResizeEvent;
class QCloseEvent;
class QPaintEvent;
class QPaintEngine;

// ---------------------------------------------------------------------------
// DemoWindow
//
// 只负责 Qt 侧的事情：
//   - 原生窗口（WA_NativeWindow / WA_PaintOnScreen），让 winId() 直接是 HWND
//   - QTimer 驱动帧循环
//   - 键盘事件、窗口大小变化、关闭事件转发给子类
//
// Vulkan 初始化与绘制由子类实现；这样每章都能独立决定“这一章要建哪些对象”。
// 不使用 Q_OBJECT / 信号槽，避免 moc 在非 ASCII 路径下生成文件的问题。
// ---------------------------------------------------------------------------
class DemoWindow : public QWidget
{
public:
    explicit DemoWindow(QWidget* parent = nullptr);
    ~DemoWindow() override;

    // 先 show()，再 initialize()：确保 winId() 已经对应一个真实 HWND。
    bool initialize(std::string_view appName);

    void startRenderLoop(int intervalMs = 16);

    void setEscapeCallback(std::function<void()> callback)
    {
        m_escapeCallback = std::move(callback);
    }

protected:
    virtual bool initVulkan() = 0;
    virtual void drawFrame() = 0;

    virtual void onKeyPress(int key) { (void)key; }
    virtual void onResize(const QSize& size) { (void)size; }
    virtual void onClose() {}

    void keyPressEvent(QKeyEvent* event) override;
    void resizeEvent(QResizeEvent* event) override;
    void paintEvent(QPaintEvent* event) override;
    void closeEvent(QCloseEvent* event) override;
    QPaintEngine* paintEngine() const override { return nullptr; }

private:
    void onFrameTimeout();

    QTimer* m_timer = nullptr;
    bool m_initialized = false;
    bool m_inFrame = false;
    std::function<void()> m_escapeCallback;
};

