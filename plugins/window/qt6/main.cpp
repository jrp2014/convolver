// SPDX-License-Identifier: GPL-2.0-or-later
// PLUG-112 (a prototype): the Qt 6 face of the Linux window program
// (convolver-window-qt6): the window's top line and problems area in Qt
// Widgets, shown inside the window the plug-in gives it: the holder that
// the plug-in keeps in the host's X11 window and at its size (holder.hpp),
// "the host's window" below. What it shows and the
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
#include <cmath>
#include <cstdio>
#include <vector>
#include <xcb/xcb.h>

namespace {
using convolver::window::Session;
using convolver::window::Shown;

convolver::window::XDisplay* display() {
    const auto* x11 = qGuiApp->nativeInterface<QNativeInterface::QX11Application>();
    return x11 ? x11->display() : nullptr;
}
// The part of a window's number that its own program chooses
// (keyboard_with_another()).
unsigned long id_mask() {
    const auto* x11 = qGuiApp->nativeInterface<QNativeInterface::QX11Application>();
    return x11 && x11->connection() ? xcb_get_setup(x11->connection())->resource_id_mask : 0;
}

// The prototype's least size before the desktop's scale, as the other
// windows' least width and a height for the top line and a short message.
constexpr int least_width = 560;
constexpr int least_height = 220;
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
            convolver::window::resize_in_host(x, winId(), size.width, size.height);
            // setGeometry() put the window at the screen's corner in Qt's
            // mind again.
            convolver::window::tell_place(x, winId());
        }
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
            if (!closed_for_user_)
                QTimer::singleShot(keyboard_back, this, [this] { keyboard_back_here(); });
        });
        dialog_->open();
    }
    // By the time the window manager has had its turn the user may have
    // gone on: with the dialog open again the keyboard is the dialog's,
    // and with a window of another program's it stays there. (A click in
    // another window of the host's within that tenth of a second cannot be
    // told from the window manager's own choice of one, and loses the
    // keyboard to this window.)
    void keyboard_back_here() {
        auto* x = display();
        if (!x || dialog_ || !isVisible())
            return;
        if (convolver::window::keyboard_with_another(x, convolver::window::host_window(x, parent_),
                                                     id_mask()))
            return;
        convolver::window::take_keyboard(x, winId(), 0 /* CurrentTime */);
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
    Notices(Session& session, Window& window, WId parent)
        : session_(session), window_(window), parent_(parent) {}
    // Once the window is in the host's: the windows above are watched from
    // here on.
    void placed(WId own) {
        own_ = own;
        watch_above();
    }
    bool nativeEventFilter(const QByteArray& type, void* message, qintptr* /*result*/) override {
        if (type != "xcb_generic_event_t")
            return false;
        const auto* event = static_cast<const xcb_generic_event_t*>(message);
        const int kind = event->response_type & 0x7f;
        // NOLINTBEGIN(cppcoreguidelines-pro-type-reinterpret-cast): xcb's own way to read an event.
        if (kind == XCB_DESTROY_NOTIFY) {
            const auto gone = reinterpret_cast<const xcb_destroy_notify_event_t*>(event)->window;
            if ((own_ && gone == own_) || gone == parent_) {
                session_.closed_by_host();
                QApplication::quit();
            }
        } else if (kind == XCB_CONFIGURE_NOTIFY) {
            const auto* changed = reinterpret_cast<const xcb_configure_notify_event_t*>(event);
            if (changed->window == parent_ && changed->width > 0 && changed->height > 0)
                window_.take({changed->width, changed->height});
            else if (is_above(changed->window))
                tell_place();
        } else if (kind == XCB_GRAVITY_NOTIFY) {
            // Moved by a resize of the window it is in.
            if (is_above(reinterpret_cast<const xcb_gravity_notify_event_t*>(event)->window))
                tell_place();
        } else if (kind == XCB_REPARENT_NOTIFY) {
            // A window manager put a frame around the host's window, or
            // took it away; or the host moved its window into another.
            const auto moved = reinterpret_cast<const xcb_reparent_notify_event_t*>(event)->window;
            if (moved == parent_ || is_above(moved)) {
                watch_above();
                tell_place();
            }
        }
        // NOLINTEND(cppcoreguidelines-pro-type-reinterpret-cast)
        return false;
    }

  private:
    bool is_above(WId window) const {
        return std::find(above_.begin(), above_.end(), window) != above_.end();
    }
    void tell_place() {
        if (auto* x = display(); x && own_)
            convolver::window::tell_place(x, own_);
    }
    // Asks to be told of the windows now above, then reads them again
    // until the reading finds none it has not asked about (one put around
    // the host's window between a reading and its asking is told of only
    // from the asking on), and only then lets go of those no longer above.
    void watch_above() {
        auto* x = display();
        if (!x)
            return;
        std::vector<WId> asked = above_;
        std::vector<WId> now;
        for (int readings = 0; readings < 8; ++readings) {
            bool more = false;
            now.clear();
            for (const auto one : convolver::window::windows_above(x, parent_)) {
                now.push_back(one);
                if (std::find(asked.begin(), asked.end(), one) == asked.end()) {
                    convolver::window::watch_place(x, one);
                    asked.push_back(one);
                    more = true;
                }
            }
            if (!more)
                break;
        }
        for (const auto one : asked)
            if (std::find(now.begin(), now.end(), one) == now.end())
                convolver::window::forget_place(x, one);
        above_ = std::move(now);
    }

    Session& session_;
    Window& window_;
    WId own_ = 0;
    WId parent_;             // The host's window that this one fills.
    std::vector<WId> above_; // The windows that one is in, which the user or the host moves.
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
    // What the plug-in sent before the window existed: what to show.
    if (session.read().ended)
        return 0;
    window.refresh();
    // The host's window says how large this one is, now and whenever the
    // host resizes it, and ends this program when the host destroys it:
    // what the X server tells of it is listened for first, then asked for,
    // then the size is read, so that no change between them is missed.
    // (Qt hands on what the server told only once its event loop runs,
    // below; that this comes first does not depend on it.)
    Notices notices(session, window, arguments->parent);
    application.installNativeEventFilter(&notices);
    convolver::window::follow(x, arguments->parent);
    const auto size = convolver::window::area_of(x, arguments->parent);
    if (size)
        window.take(*size);
    if (!size || !convolver::window::place_in_host(x, window.winId(), arguments->parent)) {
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
    notices.placed(window.winId());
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
        if (update.choice_over)
            window.end_choice();
    });
    session.shown_in_host(window.needs());
    return QApplication::exec();
}
