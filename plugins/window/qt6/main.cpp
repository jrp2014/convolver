// SPDX-License-Identifier: GPL-2.0-or-later
// PLUG-112 (a prototype): the Qt 6 face of the Linux window program
// (convolver-window-qt6): the window's top line and problems area in Qt
// Widgets, shown inside the host's X11 window. What it shows and the
// conversation with the plug-in are face.hpp's; putting the window in the
// host's is embed_x11.hpp's. Qt is the desktop's own copy and is loaded
// into this process only, never the host's.
#include "../embed_x11.hpp"
#include "../face.hpp"
#include <QAbstractNativeEventFilter>
#include <QApplication>
#include <QCheckBox>
#include <QCloseEvent>
#include <QFileDialog>
#include <QFont>
#include <QHBoxLayout>
#include <QLabel>
#include <QPointer>
#include <QPushButton>
#include <QSocketNotifier>
#include <QVBoxLayout>
#include <QWindow>
#include <algorithm>
#include <cmath>
#include <cstdio>
#include <xcb/xcb.h>

namespace {
using convolver::window::Session;
using convolver::window::Shown;

convolver::window::XDisplay* display() {
    const auto* x11 = qGuiApp->nativeInterface<QNativeInterface::QX11Application>();
    return x11 ? x11->display() : nullptr;
}

// The prototype's least size before the desktop's scale, as the other
// windows' least width and a height for the top line and a short message.
constexpr int least_width = 560;
constexpr int least_height = 220;

class Window final : public QWidget {
  public:
    Window(Session& session, unsigned long parent) : session_(session), parent_(parent) {
        setWindowTitle(QStringLiteral("Convolver"));
        auto* column = new QVBoxLayout(this);
        auto* top = new QHBoxLayout;
        choose_ = new QPushButton(QStringLiteral("Choose Filter…"));
        choose_->setToolTip(QStringLiteral(
            "Choose a filter file: a configuration, a configuration list or an impulse response"));
        filter_ = new QLabel;
        QFont heading = filter_->font();
        heading.setBold(true);
        filter_->setFont(heading);
        filter_->setTextInteractionFlags(Qt::TextSelectableByMouse);
        status_ = new QLabel;
        bypass_ = new QCheckBox(QStringLiteral("Bypass"));
        top->addWidget(choose_);
        top->addWidget(filter_, 1);
        top->addWidget(status_);
        top->addWidget(bypass_);
        description_ = new QLabel;
        headline_ = new QLabel;
        headline_->setFont(heading);
        message_ = new QLabel;
        for (QLabel* text : {description_, headline_, message_}) {
            text->setWordWrap(true);
            text->setTextInteractionFlags(Qt::TextSelectableByMouse);
        }
        column->addLayout(top);
        column->addWidget(description_);
        column->addWidget(headline_);
        column->addWidget(message_);
        column->addStretch(1);
        connect(choose_, &QPushButton::clicked, this, [this] { choose(); });
        // toggled(), not clicked(): a screen reader's toggle changes the box
        // without a click. refresh() shows the plug-in's value without
        // sending it back.
        connect(bypass_, &QCheckBox::toggled, this, [this](bool on) {
            if (!showing_)
                session_.set_bypass(on);
        });
        refresh();
    }

    void refresh() {
        const Shown& shown = session_.shown();
        const auto text = [](const std::string& utf8) { return QString::fromStdString(utf8); };
        filter_->setText(text(shown.filter));
        filter_->setToolTip(text(shown.filter));
        status_->setText(text(shown.status));
        status_->setToolTip(text(shown.status_help));
        showing_ = true;
        bypass_->setChecked(shown.bypass);
        showing_ = false;
        bypass_->setToolTip(text(shown.bypass_help));
        description_->setText(text(shown.description));
        description_->setVisible(!shown.description.empty());
        headline_->setText(text(shown.headline));
        headline_->setVisible(!shown.headline.empty());
        message_->setText(text(shown.message));
        message_->setVisible(!shown.message.empty());
    }

    // The size the window needs now, in the screen's pixels.
    convolver::window::Size needs() const {
        const QSize hint = sizeHint();
        const qreal scale = devicePixelRatioF();
        return {
            static_cast<std::uint32_t>(std::lround(std::max(least_width, hint.width()) * scale)),
            static_cast<std::uint32_t>(std::lround(std::max(least_height, hint.height()) * scale))};
    }
    // The size the host gave, in the screen's pixels.
    void take(convolver::window::Size size) {
        const qreal scale = devicePixelRatioF();
        setGeometry(0, 0, static_cast<int>(std::lround(size.width / scale)),
                    static_cast<int>(std::lround(size.height / scale)));
    }

  protected:
    // The host closed its window, and this one with it.
    void closeEvent(QCloseEvent* event) override {
        session_.closed_by_host();
        event->accept();
        QApplication::quit();
    }

  private:
    void choose() {
        if (dialog_) {
            dialog_->raise();
            dialog_->activateWindow();
            return;
        }
        // The desktop's own dialog where Qt has one, any file (a list may
        // have any name), one at a time; in front of the host's window.
        dialog_ = new QFileDialog(nullptr, QStringLiteral("Choose Filter"));
        dialog_->setAttribute(Qt::WA_DeleteOnClose);
        dialog_->setFileMode(QFileDialog::ExistingFile);
        dialog_->setAcceptMode(QFileDialog::AcceptOpen);
        dialog_->setModal(true);
        dialog_->winId();
        if (auto* x = display(); x && dialog_->windowHandle()) {
            host_ = QWindow::fromWinId(convolver::window::host_window(x, parent_));
            dialog_->windowHandle()->setTransientParent(host_);
        }
        connect(dialog_, &QFileDialog::fileSelected, this,
                [this](const QString& path) { session_.choose(path.toStdString()); });
        dialog_->open();
    }

    Session& session_;
    unsigned long parent_;
    QPushButton* choose_ = nullptr;
    QLabel* filter_ = nullptr;
    QLabel* status_ = nullptr;
    QCheckBox* bypass_ = nullptr;
    QLabel* description_ = nullptr;
    QLabel* headline_ = nullptr;
    QLabel* message_ = nullptr;
    bool showing_ = false; // refresh() is setting Bypass: not the user's change.
    QPointer<QFileDialog> dialog_;
    QPointer<QWindow> host_;
};

// A click in the window takes the keyboard for it, and the pointer coming
// in or the keyboard arriving tells Qt where the window is (embed_x11.hpp).
class Clicks final : public QObject {
  public:
    explicit Clicks(Window& window) : window_(window) {}

  protected:
    bool eventFilter(QObject* watched, QEvent* event) override {
        if (event->type() == QEvent::MouseButtonPress) {
            const auto* widget = qobject_cast<QWidget*>(watched);
            if (widget && widget->window() == &window_)
                if (auto* x = display())
                    convolver::window::take_keyboard(x, window_.winId());
        } else if (watched == &window_ &&
                   (event->type() == QEvent::Enter || event->type() == QEvent::WindowActivate)) {
            if (auto* x = display())
                convolver::window::tell_place(x, window_.winId());
        }
        return QObject::eventFilter(watched, event);
    }

  private:
    Window& window_;
};

// The host destroyed its window, and this one with it, before telling the
// plug-in. Qt's own close event for it does not always come (not after the
// window was resized, in Qt 6.4), so the X server's own notice is read.
class Gone final : public QAbstractNativeEventFilter {
  public:
    Gone(Session& session, WId own) : session_(session), own_(own) {}
    bool nativeEventFilter(const QByteArray& type, void* message, qintptr* /*result*/) override {
        if (type != "xcb_generic_event_t")
            return false;
        const auto* event = static_cast<const xcb_generic_event_t*>(message);
        if ((event->response_type & 0x7f) != XCB_DESTROY_NOTIFY)
            return false;
        // NOLINTNEXTLINE(cppcoreguidelines-pro-type-reinterpret-cast): xcb's own way to read an
        // event.
        if (reinterpret_cast<const xcb_destroy_notify_event_t*>(event)->window != own_)
            return false;
        session_.closed_by_host();
        QApplication::quit();
        return false;
    }

  private:
    Session& session_;
    WId own_;
};
} // namespace

int main(int argc, char** argv) {
    const auto arguments = convolver::window::arguments(argc, argv);
    if (!arguments) {
        std::fprintf(stderr, "%s\n", convolver::window::usage);
        return 64;
    }
    Session session(arguments->socket);
    if (const std::string problem = convolver::window::display_problem(); !problem.empty()) {
        session.fail(problem);
        return 1;
    }
    // The host's window is an X11 window, on a Wayland desktop too (XWayland).
    qputenv("QT_QPA_PLATFORM", "xcb");
    QApplication application(argc, argv);
    // What a screen reader calls the program.
    QApplication::setApplicationName(QStringLiteral("Convolver"));
    auto* x = display();
    if (!x) {
        session.fail("Qt gave no X11 connection");
        return 1;
    }
    Window window(session, arguments->parent);
    window.setWindowFlags(Qt::FramelessWindowHint | Qt::BypassWindowManagerHint);
    // What the plug-in sent before the window existed: what to show, and
    // the host's size if it has changed since the program was started.
    const Session::Update first = session.read();
    if (first.ended)
        return 0;
    window.refresh();
    window.take(first.size.value_or(arguments->size));
    if (!convolver::window::place_in_host(x, window.winId(), arguments->parent)) {
        session.fail("the host's window is not there");
        return 1;
    }
    window.move(0, 0);
    // The window is never the desktop's active window, which Qt otherwise
    // waits for before it shows a tooltip.
    window.setAttribute(Qt::WA_AlwaysShowToolTips);
    window.show();
    convolver::window::tell_place(x, window.winId());
    Gone gone(session, window.winId());
    application.installNativeEventFilter(&gone);
    Clicks clicks(window);
    application.installEventFilter(&clicks);
    QSocketNotifier readable(arguments->socket, QSocketNotifier::Read);
    QObject::connect(&readable, &QSocketNotifier::activated, &application, [&] {
        const Session::Update update = session.read();
        if (update.ended) {
            readable.setEnabled(false);
            QApplication::quit();
            return;
        }
        if (update.content)
            window.refresh();
        if (update.size)
            window.take(*update.size);
    });
    session.shown_in_host(window.needs());
    return QApplication::exec();
}
