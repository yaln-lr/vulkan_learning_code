#include "demo_window.h"

#include "demo_log.h"

#include <QApplication>
#include <QCloseEvent>
#include <QKeyEvent>
#include <QPaintEvent>
#include <QResizeEvent>
#include <QStringList>
#include <QTimer>

#include <exception>

DemoWindow::DemoWindow(QWidget* parent)
    : QWidget(parent)
{
    setMinimumSize(640, 480);
    setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Expanding);
    setFocusPolicy(Qt::StrongFocus);

    // 和 YalnEngine 的 QtViewer 相同的做法：
    // WA_NativeWindow 让 QWidget 拥有原生 HWND，WA_PaintOnScreen 阻止 Qt 在 Vulkan 上面重绘。
    setAttribute(Qt::WA_NativeWindow);
    setAttribute(Qt::WA_PaintOnScreen);
}

DemoWindow::~DemoWindow()
{
    if (m_timer) {
        m_timer->stop();
    }
}

bool DemoWindow::initialize(std::string_view appName)
{
    if (m_initialized) {
        return true;
    }

    demo::log("============================================================");
    demo::log(std::string("  ") + std::string(appName));
    demo::log("============================================================");

    try {
        m_initialized = initVulkan();
    } catch (const std::exception& e) {
        demo::logError(std::string("[fatal] ") + e.what());
        m_initialized = false;
    }

    if (!m_initialized) {
        demo::logError("[fatal] Vulkan initialization failed.");
        return false;
    }

    // 自动化/CI：--quit-after <秒>，到点自动关闭，方便跑冒烟测试。
    const QStringList args = QCoreApplication::arguments();
    const int quitIndex = args.indexOf("--quit-after");
    if (quitIndex >= 0 && quitIndex + 1 < args.size()) {
        bool ok = false;
        const int seconds = args[quitIndex + 1].toInt(&ok);
        if (ok && seconds > 0) {
            QTimer::singleShot(seconds * 1000, this, [this]() { close(); });
        }
    }

    startRenderLoop();
    return true;
}

void DemoWindow::startRenderLoop(int intervalMs)
{
    if (!m_timer) {
        m_timer = new QTimer(this);
        connect(m_timer, &QTimer::timeout, this, &DemoWindow::onFrameTimeout);
    }
    m_timer->start(intervalMs);
}

void DemoWindow::onFrameTimeout()
{
    if (!m_initialized || m_inFrame) {
        return;
    }

    // 最小化时不要 acquire/present，否则某些平台会拿到 0x0 的 extent。
    if (isMinimized() || !isVisible()) {
        return;
    }

    m_inFrame = true;
    try {
        drawFrame();
    } catch (const std::exception& e) {
        demo::logError(std::string("[frame] ") + e.what());
        if (m_timer) {
            m_timer->stop();
        }
    }
    m_inFrame = false;
}

void DemoWindow::keyPressEvent(QKeyEvent* event)
{
    if (event->key() == Qt::Key_Escape) {
        if (m_escapeCallback) {
            m_escapeCallback();
        }
        close();
        event->accept();
        return;
    }

    onKeyPress(event->key());
    event->accept();
}

void DemoWindow::resizeEvent(QResizeEvent* event)
{
    QWidget::resizeEvent(event);
    if (m_initialized) {
        onResize(event->size());
    }
}

void DemoWindow::paintEvent(QPaintEvent* event)
{
    (void)event;
    // Vulkan 直接写交换链图像，这里不需要 Qt 绘制。
}

void DemoWindow::closeEvent(QCloseEvent* event)
{
    if (m_timer) {
        m_timer->stop();
    }
    onClose();
    event->accept();
}
