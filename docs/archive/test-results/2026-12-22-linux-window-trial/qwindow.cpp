// SPDX-License-Identifier: GPL-2.0-or-later
// The trial with Qt 6 Widgets: a frameless widget whose window is given the
// host's window (argv[1]) as its parent through QWindow::fromWinId, Qt's
// documented way, reporting over the socket (argv[2]).
#include <QApplication>
#include <QBoxLayout>
#include <QCheckBox>
#include <QElapsedTimer>
#include <QFrame>
#include <QLabel>
#include <QLineEdit>
#include <QMouseEvent>
#include <QPushButton>
#include <QSlider>
#include <QTimer>
#include <QWindow>
#include <cstdio>
#include <cstdlib>
#include <sys/socket.h>
#include <X11/Xlib.h>
#undef Bool
#undef None
#undef KeyPress
#undef FocusIn
#undef FocusOut
static int sock = -1;
static void say(const char* what, const QString& value) {
    const QByteArray line = QByteArray(what) + ": " + value.toUtf8() + "\n";
    send(sock, line.constData(), static_cast<size_t>(line.size()), MSG_NOSIGNAL);
}
struct FocusOnClick : QObject {
    QWidget* top;
    explicit FocusOnClick(QWidget* w) : top(w) {}
    bool eventFilter(QObject* o, QEvent* e) override {
        if (e->type() == QEvent::MouseButtonPress && qEnvironmentVariableIsSet("SPIKE_TAKE_FOCUS"))
            if (auto* x11 = qGuiApp->nativeInterface<QNativeInterface::QX11Application>())
                XSetInputFocus(x11->display(), static_cast<Window>(top->winId()), RevertToParent, CurrentTime);
        return QObject::eventFilter(o, e);
    }
};
int main(int argc, char** argv) {
    QElapsedTimer started;
    started.start();
    QApplication app(argc, argv);
    const WId parent = static_cast<WId>(std::strtoul(argv[1], nullptr, 10));
    sock = std::atoi(argv[2]);
    QWidget w;
    w.setWindowTitle("Convolver");
    w.setWindowFlags(qEnvironmentVariableIsSet("SPIKE_XLIB") ? Qt::FramelessWindowHint | Qt::BypassWindowManagerHint : Qt::FramelessWindowHint);
    auto* box = new QVBoxLayout(&w);
    auto* top = new QHBoxLayout;
    auto* status = new QLabel("Playing room-correction.cfg, 2 in, 2 out, 48 kHz");
    auto* choose = new QPushButton("&Choose Filter…");
    auto* bypass = new QCheckBox("&Bypass");
    top->addWidget(status, 1); top->addWidget(choose); top->addWidget(bypass);
    auto* line = new QFrame; line->setFrameShape(QFrame::HLine);
    auto* row = new QHBoxLayout;
    auto* gl = new QLabel("&Gain (dB)");
    auto* gain = new QLineEdit; gain->setMaximumWidth(160); gl->setBuddy(gain);
    auto* ml = new QLabel("&Mix");
    auto* mix = new QSlider(Qt::Horizontal); mix->setRange(0, 100); mix->setValue(100); ml->setBuddy(mix);
    row->addWidget(gl); row->addWidget(gain); row->addWidget(ml); row->addWidget(mix, 1);
    box->addLayout(top); box->addWidget(line); box->addStretch(1); box->addLayout(row);
    QObject::connect(gain, &QLineEdit::textChanged, [](const QString& t) { say("gain field", t); });
    QObject::connect(bypass, &QCheckBox::toggled, [](bool on) { say("bypass", on ? "on" : "off"); });
    QObject::connect(choose, &QPushButton::clicked, [] { say("choose", "clicked"); });
    FocusOnClick focus(&w);
    app.installEventFilter(&focus);
    w.resize(560, 330);
    w.winId(); // make the native window
    if (qEnvironmentVariableIsSet("SPIKE_XLIB")) { // as the GTK trials: Qt keeps thinking the window is top-level
        auto* x11 = qGuiApp->nativeInterface<QNativeInterface::QX11Application>();
        XReparentWindow(x11->display(), static_cast<Window>(w.winId()), static_cast<Window>(parent), 0, 0);
        XSync(x11->display(), 0);
    } else if (!qEnvironmentVariableIsSet("SPIKE_FLOATING")) w.windowHandle()->setParent(QWindow::fromWinId(parent));
    w.move(0, 0);
    w.show();
    QTimer::singleShot(0, [&] { say("window shown", QString::number(started.elapsed()) + " ms after start"); });
    say("window", "Qt 6, foreign parent");
    return app.exec();
}
