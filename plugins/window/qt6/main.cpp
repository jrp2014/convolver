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
#include <QMouseEvent>
#include <QPointer>
#include <QPushButton>
#include <QScrollArea>
#include <QSocketNotifier>
#include <QTimer>
#include <QVBoxLayout>
#include <QWindow>
#include <algorithm>
#include <chrono>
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
// How long a watcher that has woken waits for the plug-in's summary.
constexpr std::chrono::seconds wake_limit{10};
// How long after its file dialog closes the window takes the keyboard back.
constexpr int keyboard_back = 100; // ms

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
        // The explanation scrolls, so that what the window shows never
        // decides how small the host may make it (PLUG-110).
        message_->setAlignment(Qt::AlignTop | Qt::AlignLeft);
        scroll_ = new QScrollArea;
        scroll_->setWidget(message_);
        scroll_->setWidgetResizable(true);
        scroll_->setFrameShape(QFrame::NoFrame);
        scroll_->setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
        scroll_->viewport()->setAutoFillBackground(false);
        message_->setAutoFillBackground(false);
        column->addWidget(scroll_, 1);
        column->addStretch(0); // Takes the room when there is no explanation.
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
        scroll_->setVisible(!shown.message.empty());
    }

    // The size the window needs now, in the screen's pixels.
    convolver::window::Size needs() const {
        const QSize hint = sizeHint();
        const qreal scale = devicePixelRatioF();
        return {
            static_cast<std::uint32_t>(std::lround(std::max(least_width, hint.width()) * scale)),
            static_cast<std::uint32_t>(std::lround(std::max(least_height, hint.height()) * scale))};
    }
    // The size of the host's window, in the screen's pixels: this window
    // fills it.
    void take(convolver::window::Area size) {
        const qreal scale = devicePixelRatioF();
        setGeometry(0, 0, static_cast<int>(std::lround(size.width / scale)),
                    static_cast<int>(std::lround(size.height / scale)));
        // At a fractional scale Qt's whole units do not reach every size in
        // pixels (627 units at 150% are 940.5 pixels): the window itself is
        // then given the host's size exactly, so that no strip of the
        // host's window shows beside it and none of it is cut off.
        if (auto* x = display(); x && testAttribute(Qt::WA_WState_Created)) {
            if (holder_)
                convolver::window::resize_in_host(x, holder_, size.width, size.height);
            convolver::window::resize_in_host(x, winId(), size.width, size.height);
            // setGeometry() put the window at the screen's corner in Qt's
            // mind again.
            convolver::window::tell_place(x, winId());
        }
    }

    // The holder this window is in, which is resized with it.
    void fill(convolver::window::XWindow holder) {
        holder_ = holder;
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
        session_.choosing();
        dialog_->winId();
        if (auto* x = display(); x && dialog_->windowHandle()) {
            // Qt's object for the host's window (not the window itself)
            // goes with the dialog.
            host_ = QWindow::fromWinId(convolver::window::host_window(x, parent_));
            dialog_->windowHandle()->setTransientParent(host_);
            connect(dialog_, &QObject::destroyed, host_, &QObject::deleteLater);
        }
        connect(dialog_, &QFileDialog::fileSelected, this,
                [this](const QString& path) { session_.choose(path.toStdString()); });
        connect(dialog_, &QDialog::rejected, this, [this] { session_.choose({}); });
        // The keyboard was the dialog's; when the user closes it the
        // window manager hands the keyboard to a window of the host's
        // choosing (Ardour's editor, in Ardour 8.4), and the next Space
        // would start the transport. It comes back to this window, where
        // the user was. After the window manager has had its turn, or its
        // choice would follow this one. Not when the dialog was closed for
        // them (end_choice): they may be anywhere.
        closed_for_user_ = false;
        connect(dialog_, &QDialog::finished, this, [this] {
            if (closed_for_user_)
                return;
            QTimer::singleShot(keyboard_back, this, [this] {
                if (auto* x = display())
                    convolver::window::take_keyboard(x, winId(), 0 /* CurrentTime */);
            });
        });
        dialog_->open();
    }

  public:
    // The project the open dialog was for has been replaced: the dialog
    // goes, since its answer would be discarded.
    void end_choice() {
        if (!dialog_)
            return;
        closed_for_user_ = true;
        dialog_->reject();
    }

  private:
    Session& session_;
    unsigned long parent_;
    convolver::window::XWindow holder_ = 0;
    QPushButton* choose_ = nullptr;
    QLabel* filter_ = nullptr;
    QLabel* status_ = nullptr;
    QCheckBox* bypass_ = nullptr;
    QLabel* description_ = nullptr;
    QLabel* headline_ = nullptr;
    QLabel* message_ = nullptr;
    QScrollArea* scroll_ = nullptr; // Around message_.
    bool showing_ = false;          // refresh() is setting Bypass: not the user's change.
    QPointer<QFileDialog> dialog_;
    bool closed_for_user_ = false; // end_choice() closed the dialog, not the user.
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
                    convolver::window::take_keyboard(
                        x, window_.winId(), static_cast<const QMouseEvent*>(event)->timestamp());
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

// What the X server says about the host's windows, which Qt does not pass
// on. The window the plug-in was given is the one source of this window's
// size and lifetime: when the host resizes it, this window fills it again,
// and when the host destroys it (and this window with it), the program
// says so and ends. Qt's own close event for that does not always come
// (not after the window was resized, in Qt 6.4). And when the host's outer
// window is moved, Qt is told where its window now is (tell_place()).
class Notices final : public QAbstractNativeEventFilter {
  public:
    Notices(Session& session, Window& window, WId parent, WId host)
        : session_(session), window_(window), own_(window.winId()), parent_(parent), host_(host) {}
    bool nativeEventFilter(const QByteArray& type, void* message, qintptr* /*result*/) override {
        if (type != "xcb_generic_event_t")
            return false;
        const auto* event = static_cast<const xcb_generic_event_t*>(message);
        const int kind = event->response_type & 0x7f;
        // NOLINTBEGIN(cppcoreguidelines-pro-type-reinterpret-cast): xcb's own way to read an event.
        if (kind == XCB_DESTROY_NOTIFY) {
            const auto gone = reinterpret_cast<const xcb_destroy_notify_event_t*>(event)->window;
            if (gone == own_ || gone == parent_) {
                session_.closed_by_host();
                QApplication::quit();
            }
        } else if (kind == XCB_CONFIGURE_NOTIFY) {
            const auto* changed = reinterpret_cast<const xcb_configure_notify_event_t*>(event);
            if (changed->window == parent_ && changed->width > 0 && changed->height > 0)
                window_.take({changed->width, changed->height});
            else if (changed->window == host_)
                if (auto* x = display())
                    convolver::window::tell_place(x, own_);
        }
        // NOLINTEND(cppcoreguidelines-pro-type-reinterpret-cast)
        return false;
    }

  private:
    Session& session_;
    Window& window_;
    WId own_;
    WId parent_; // The host's window that this one fills.
    WId host_;   // The host's outer window, which the user moves.
};
} // namespace

int main(int argc, char** argv) {
    const auto arguments = convolver::window::arguments(argc, argv);
    if (!arguments) {
        std::fprintf(stderr, "%s\n", convolver::window::usage);
        return 64;
    }
    Session session(arguments->socket);
    if (arguments->wait) {
        // A watcher: nothing of Qt until the host has shown its window
        // again, then a start as any other.
        using convolver::window::Waited;
        for (bool waiting = true; waiting;) {
            switch (convolver::window::wait_until_shown(arguments->parent, arguments->socket)) {
            case Waited::shown:
                if (!session.woken(wake_limit)) {
                    if (session.told_to_leave())
                        convolver::window::let_go(arguments->parent);
                    return 0;
                }
                waiting = false;
                break;
            case Waited::told:
                if (const Session::Update update = session.read(); update.ended) {
                    if (update.leave)
                        convolver::window::let_go(arguments->parent);
                    return 0;
                }
                break;
            case Waited::gone:
                session.closed_by_host();
                return 0;
            case Waited::left:
                return 0;
            case Waited::no_display:
                waiting = false; // Said below.
                break;
            }
        }
    }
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
    // What the plug-in sent before the window existed: what to show.
    if (const Session::Update update = session.read(); update.ended) {
        if (update.leave)
            convolver::window::let_go(arguments->parent);
        return 0;
    }
    window.refresh();
    // The host's window says how large this one is, now and whenever the
    // host resizes it: asked to tell first, then read, so that no change
    // between the two is missed.
    convolver::window::follow(x, arguments->parent);
    const auto size = convolver::window::area_of(x, arguments->parent);
    if (size)
        window.take(*size);
    // Into the holder, which stays in the host's window when this program
    // ends, not into the host's window itself.
    const auto holder = size ? convolver::window::hold(x, arguments->parent) : 0;
    window.fill(holder);
    if (!holder || !convolver::window::place_in_host(x, window.winId(), holder)) {
        session.missed("the host's window is not there");
        return 1;
    }
    window.move(0, 0);
    window.take(*size); // Again, now that the window exists: exact to the pixel.
    // The window is never the desktop's active window, which Qt otherwise
    // waits for before it shows a tooltip.
    window.setAttribute(Qt::WA_AlwaysShowToolTips);
    window.show();
    convolver::window::tell_place(x, window.winId());
    const WId host = convolver::window::host_window(x, arguments->parent);
    convolver::window::watch_place(x, host);
    Notices notices(session, window, arguments->parent, host);
    application.installNativeEventFilter(&notices);
    Clicks clicks(window);
    application.installEventFilter(&clicks);
    QSocketNotifier readable(arguments->socket, QSocketNotifier::Read);
    QObject::connect(&readable, &QSocketNotifier::activated, &application, [&] {
        const Session::Update update = session.read();
        if (update.ended) {
            if (update.leave)
                convolver::window::let_go(arguments->parent);
            readable.setEnabled(false);
            QApplication::quit();
            return;
        }
        if (update.content)
            window.refresh();
        if (update.choice_over)
            window.end_choice();
    });
    session.shown_in_host(window.needs());
    return QApplication::exec();
}
