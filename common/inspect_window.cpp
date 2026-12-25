#include "inspect_window.h"

#include <QCloseEvent>
#include <QFont>
#include <QKeyEvent>
#include <QLabel>
#include <QResizeEvent>
#include <QStringList>
#include <QTimer>
#include <QVBoxLayout>

#include <QCoreApplication>

InspectWindow::InspectWindow(QWidget* parent)
    : QWidget(parent)
{
    setWindowTitle("Vulkan Learning Notes - Inspector");
    resize(760, 520);
    setMinimumSize(480, 320);

    auto* layout = new QVBoxLayout(this);
    layout->setContentsMargins(16, 16, 16, 16);

    m_label = new QLabel(this);
    m_label->setAlignment(Qt::AlignLeft | Qt::AlignTop);
    m_label->setWordWrap(true);
    m_label->setTextInteractionFlags(Qt::TextSelectableByMouse);
    m_label->setFont(QFont("Consolas", 10));
    layout->addWidget(m_label);
}

InspectWindow::~InspectWindow() = default;

void InspectWindow::setStatus(const std::string& text)
{
    m_label->setText(QString::fromStdString(text));
}

void InspectWindow::showAndRun()
{
    show();

    const QStringList args = QCoreApplication::arguments();
    const int quitIndex = args.indexOf("--quit-after");
    if (quitIndex >= 0 && quitIndex + 1 < args.size()) {
        bool ok = false;
        const int seconds = args[quitIndex + 1].toInt(&ok);
        if (ok && seconds > 0) {
            QTimer::singleShot(seconds * 1000, this, [this]() { close(); });
        }
    }

    QTimer::singleShot(0, this, [this]() {
        m_ready = true;
        if (m_onReady) {
            m_onReady();
        }
    });
}

void InspectWindow::keyPressEvent(QKeyEvent* event)
{
    if (event->key() == Qt::Key_Escape) {
        close();
        event->accept();
        return;
    }
    QWidget::keyPressEvent(event);
}

void InspectWindow::resizeEvent(QResizeEvent* event)
{
    QWidget::resizeEvent(event);
    if (m_ready && m_onResize) {
        m_onResize(event->size());
    }
}

void InspectWindow::closeEvent(QCloseEvent* event)
{
    if (m_onClose) {
        m_onClose();
    }
    event->accept();
}
