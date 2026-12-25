#pragma once

#include <QWidget>

#include <functional>
#include <string>

class QLabel;
class QKeyEvent;
class QResizeEvent;
class QCloseEvent;

// ---------------------------------------------------------------------------
// InspectWindow
//
// 用于 05-08 这种“查询/打印/创建但不渲染”的章节：
//   - 普通 QWidget（不是 WA_PaintOnScreen），可以正常显示 QLabel
//   - show() 后触发 onReady，让 Vulkan 查询在窗口存在后执行
//   - resize/close/Esc 转发给回调
// ---------------------------------------------------------------------------
class InspectWindow : public QWidget
{
public:
    explicit InspectWindow(QWidget* parent = nullptr);
    ~InspectWindow() override;

    void setStatus(const std::string& text);
    void setOnReady(std::function<void()> callback) { m_onReady = std::move(callback); }
    void setOnResize(std::function<void(const QSize&)> callback) { m_onResize = std::move(callback); }
    void setOnClose(std::function<void()> callback) { m_onClose = std::move(callback); }

    void showAndRun();

protected:
    void keyPressEvent(QKeyEvent* event) override;
    void resizeEvent(QResizeEvent* event) override;
    void closeEvent(QCloseEvent* event) override;

private:
    QLabel* m_label = nullptr;
    std::function<void()> m_onReady;
    std::function<void(const QSize&)> m_onResize;
    std::function<void()> m_onClose;
    bool m_ready = false;
};
