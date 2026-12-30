// SPDX-License-Identifier: GPL-2.0-or-later
// PLUG-112 and VST3-13: the Qt 6 face of the Linux window program
// (convolver-window-qt6): the window's top line, problems area and
// playback settings, the two filters compared and the speakers in Qt Widgets,
// shown inside the window
// the plug-in gives it: the holder that
// the plug-in keeps in the host's X11 window and at its size (holder.hpp),
// "the host's window" below. What it shows and the
// conversation with the plug-in are face.hpp's; putting the window in the
// host's is embed_x11.hpp's. Qt is the desktop's own copy and is loaded
// into this process only, never the host's.
#include "../embed_x11.hpp"
#include "../face.hpp"
#include "../mark.hpp"
#include <QAbstractNativeEventFilter>
#include <QAccessible>
#include <QApplication>
#include <QCheckBox>
#include <QCloseEvent>
#include <QComboBox>
#include <QDBusConnection>
#include <QDBusMessage>
#include <QDBusVariant>
#include <QFileDialog>
#include <QFont>
#include <QGridLayout>
#include <QHBoxLayout>
#include <QKeyEvent>
#include <QLabel>
#include <QLineEdit>
#include <QMenu>
#include <QMouseEvent>
#include <QPainter>
#include <QPainterPath>
#include <QPointer>
#include <QPushButton>
#include <QResizeEvent>
#include <QSlider>
#include <QSocketNotifier>
#include <QTextBlockFormat>
#include <QTextCursor>
#include <QTextEdit>
#include <QTimer>
#include <QToolButton>
#include <QVBoxLayout>
#include <QWindow>
#include <algorithm>
#include <array>
#include <chrono>
#include <cmath>
#include <cstdio>
#include <functional>
#include <unistd.h>
#include <utility>
#include <vector>
#include <xcb/xcb.h>

namespace {
using convolver::window::FilterItem;
using convolver::window::Press;
using convolver::window::Session;
using convolver::window::Setting;
using convolver::window::Shown;

convolver::window::XDisplay* display() {
    const auto* x11 = qGuiApp->nativeInterface<QNativeInterface::QX11Application>();
    return x11 ? x11->display() : nullptr;
}
// The part of a window's number that its own program chooses
// (keyboard_holder()).
unsigned long id_mask() {
    const auto* x11 = qGuiApp->nativeInterface<QNativeInterface::QX11Application>();
    return x11 && x11->connection() ? xcb_get_setup(x11->connection())->resource_id_mask : 0;
}

// The window's least size before the desktop's scale: the other windows'
// least width, and a height for the top line, two filters compared, a short
// message, the playback settings and the speakers (the plug-in opens the
// host's window at this size).
constexpr int least_width = 560;
constexpr int least_height = 620;

// A tooltip that shows `text` as it is. Qt takes a tooltip that looks like
// HTML for HTML, and a file may be named "<b>room.wav": the text is given
// as HTML that spells out its own characters and keeps its spaces (a name
// may hold several in a row), and a screen reader is told the text itself.
void tell(QWidget* widget, const QString& text) {
    widget->setToolTip(text.isEmpty()
                           ? QString()
                           : QStringLiteral("<qt><span style=\"white-space: pre-wrap\">") +
                                 text.toHtmlEscaped() + QStringLiteral("</span></qt>"));
    widget->setAccessibleDescription(text);
}

// The filter's name on one line, as it is (a name is never read as HTML).
// One that does not fit is shortened in its middle, since a file name's end
// says what kind of file it is, and the label never asks for more room than
// a few letters: a long name cannot make the window wider than the host's.
// The whole name is the tooltip and what a screen reader is told.
class Name final : public QLabel {
  public:
    Name() {
        setTextFormat(Qt::PlainText);
        setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Fixed);
    }
    void show_name(const QString& whole) {
        whole_ = whole;
        setAccessibleName(whole);
        tell(this, whole);
        fit();
    }
    QSize minimumSizeHint() const override {
        const QFontMetrics metrics = fontMetrics();
        return {metrics.averageCharWidth() * 8, metrics.height() + 2 * margin()};
    }
    QSize sizeHint() const override {
        return minimumSizeHint();
    }

  protected:
    void resizeEvent(QResizeEvent* event) override {
        QLabel::resizeEvent(event);
        fit();
    }

  private:
    void fit() {
        const QString fitted =
            fontMetrics().elidedText(whole_, Qt::ElideMiddle, contentsRect().width());
        if (fitted != text())
            setText(fitted);
    }
    QString whole_;
};

// The status: its symbol in its colour (mark.hpp), then its word in bold in
// the ordinary text colour. The symbol is drawn in the label's own margin,
// so that the pointer finds one tooltip over both and a screen reader the
// word alone.
class Status final : public QLabel {
  public:
    Status() {
        setTextFormat(Qt::PlainText);
        QFont heading = font();
        heading.setBold(true);
        setFont(heading);
    }
    void show_status(const QString& word, convolver::window::Mark mark,
                     convolver::window::Tone tone) {
        shape_ = convolver::window::mark_shape(mark);
        tone_ = tone;
        setContentsMargins(shape_.empty() ? 0 : side() + side() / 3, 0, 0, 0);
        setText(word);
        update();
    }

  protected:
    void paintEvent(QPaintEvent* event) override {
        QLabel::paintEvent(event);
        if (shape_.empty())
            return;
        const auto parts = [](const QColor& c) {
            return convolver::window::Colour{c.redF(), c.greenF(), c.blueF()};
        };
        const QColor background = palette().color(QPalette::Window);
        const auto chosen = convolver::window::mark_colour(
            tone_, parts(palette().color(QPalette::WindowText)), parts(background));
        const QColor colour =
            QColor::fromRgbF(static_cast<float>(chosen.red), static_cast<float>(chosen.green),
                             static_cast<float>(chosen.blue));
        QPainter painter(this);
        painter.setRenderHint(QPainter::Antialiasing);
        const int above = (height() - side()) / 2; // Whole, so that edges stay sharp.
        painter.translate(0, above);
        painter.scale(side(), side());
        const auto pen = [](const QColor& of) {
            return QPen(of, convolver::window::mark_line, Qt::SolidLine, Qt::RoundCap,
                        Qt::RoundJoin);
        };
        QPainterPath outline;
        if (shape_.circle > 0)
            outline.addEllipse(QPointF(0.5, 0.5), shape_.circle, shape_.circle);
        else if (!shape_.corners.empty())
            outline = through(shape_.corners);
        outline.closeSubpath();
        if (shape_.filled)
            painter.fillPath(outline, colour);
        else
            painter.strokePath(outline, pen(colour));
        for (const auto& stroke : shape_.strokes)
            painter.strokePath(through(stroke), pen(shape_.filled ? background : colour));
    }

  private:
    static QPainterPath through(const std::vector<convolver::window::Point>& points) {
        QPainterPath path(QPointF(points.front().x, points.front().y));
        for (const auto& point : points)
            path.lineTo(point.x, point.y);
        return path;
    }
    // A little larger than the word's letters.
    int side() const {
        return static_cast<int>(std::lround(QFontInfo(font()).pixelSize() * 1.2));
    }
    convolver::window::MarkShape shape_;
    convolver::window::Tone tone_ = convolver::window::Tone::plain;
};

// What the window says under its top line: the filter's description, a
// problem's headline in bold and its explanation, as one text. It wraps to
// the window's width, breaking a long word or path where it must; it
// scrolls when it is longer than the room; it can be selected and copied;
// and it asks for no room of its own, so what it says never decides how
// small the host may make the window or how large the window opens
// (PLUG-110). The text is put in as it is, never read as HTML.
class Explanation final : public QTextEdit {
  public:
    Explanation() {
        setReadOnly(true);
        setAcceptRichText(false);
        setFrameShape(QFrame::NoFrame);
        setWordWrapMode(QTextOption::WrapAtWordBoundaryOrAnywhere);
        setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
        viewport()->setAutoFillBackground(false);
        document()->setDocumentMargin(0);
        setTabChangesFocus(true); // Tab moves on: nothing is typed here.
        setSizePolicy(QSizePolicy::Ignored, QSizePolicy::Ignored);
        // What a screen reader calls it; it reads the text itself from it.
        setAccessibleName(QStringLiteral("Details"));
        hide(); // Until there is something to say (show_parts()).
    }
    void show_parts(const QString& description, const QString& headline, const QString& message) {
        const QStringList parts{description, headline, message};
        if (parts == parts_)
            return;
        parts_ = parts;
        clear();
        QTextCursor cursor(document());
        QTextCharFormat plain;
        QTextCharFormat bold;
        bold.setFontWeight(QFont::Bold);
        QTextBlockFormat apart; // A part is set a little below the one before it.
        apart.setTopMargin(fontMetrics().height() / 3.0);
        bool any = false;
        for (int part = 0; part < parts.size(); ++part) {
            if (parts[part].isEmpty())
                continue;
            if (any)
                cursor.insertBlock(apart);
            cursor.insertText(parts[part], part == 1 ? bold : plain);
            cursor.setBlockFormat(any ? apart : QTextBlockFormat());
            any = true;
        }
        moveCursor(QTextCursor::Start);
        says_ = any;
        setVisible(any);
    }
    bool says() const {
        return says_;
    }
    // Room for a short explanation; a longer one scrolls.
    QSize minimumSizeHint() const override {
        return {0, 3 * fontMetrics().lineSpacing()};
    }
    QSize sizeHint() const override {
        return minimumSizeHint();
    }

  private:
    QStringList parts_{QString(), QString(), QString()};
    bool says_ = false;
};

// Has a screen reader say `words` now (a finished load's result), as the
// window's own announcement. Qt has a call for that only from 6.8, and
// releases are built with an older one, so this sends the accessibility
// bus's Announcement signal itself, on the connection Qt keeps to that bus
// (Qt names it "a11y") and from the object Qt gave the window there. With
// no screen reader Qt has no such connection and nothing is sent; a reader
// too old to know announcements ignores the signal.
void announce(QWidget& window, const QString& words) {
    const QDBusConnection bus(QStringLiteral("a11y"));
    QAccessibleInterface* object = QAccessible::queryAccessibleInterface(&window);
    if (!bus.isConnected() || !object || words.isEmpty())
        return;
    const QString path = QStringLiteral("/org/a11y/atspi/accessible/") +
                         QString::number(QAccessible::uniqueId(object));
    constexpr int polite = 1; // Said when the reader has finished what it is saying.
    QDBusMessage signal = QDBusMessage::createSignal(
        path, QStringLiteral("org.a11y.atspi.Event.Object"), QStringLiteral("Announcement"));
    signal << QString() << polite << 0 << QVariant::fromValue(QDBusVariant(words)) << QVariantMap();
    bus.send(signal);
}

// Qt ends the program at once, as a crash, when it cannot start at all (no
// plug-in of its own for X11 displays, say). Until the window is shown the
// plug-in is told so in Qt's words instead and the program ends in order:
// the plug-in then starts the other window program in this one's place.
Session* starting = nullptr;
QtMessageHandler qt_says = nullptr;
void said_by_qt(QtMsgType type, const QMessageLogContext& context, const QString& message) {
    if (type == QtFatalMsg && starting) {
        starting->fail("Qt could not start: " + message.simplified().toStdString());
        ::_exit(1);
    }
    if (qt_says)
        qt_says(type, context, message);
}

// A note under or beside a setting: small plain text in a slot as tall as
// the longest text it can show needs at the window's least width, so that
// a note coming, going or changing moves no control.
class Note final : public QLabel {
  public:
    Note() {
        setTextFormat(Qt::PlainText);
        setWordWrap(true);
        setAlignment(Qt::AlignLeft | Qt::AlignTop);
        QFont small = font();
        small.setPointSizeF(small.pointSizeF() * 0.9);
        setFont(small);
    }
    // It asks for no width: a speaker's name without a space, wider than the
    // window, would widen the window past the host's.
    QSize minimumSizeHint() const override {
        return {0, QLabel::minimumSizeHint().height()};
    }
    void show_note(const QString& text, const QString& room, int width) {
        setText(text);
        width = std::max(width, 1);
        if (room == room_ && width == width_)
            return;
        room_ = room;
        width_ = width;
        // As numbers: Qt 6.2, which releases are built with, has no `|` for
        // these two enumerations, and C++20 deprecates the built-in one.
        const int wrapped = static_cast<int>(Qt::TextWordWrap) | static_cast<int>(Qt::AlignLeft);
        setFixedHeight(
            room.isEmpty()
                ? 0
                : fontMetrics().boundingRect(QRect(0, 0, width, 0), wrapped, room).height());
    }

  private:
    QString room_;
    int width_ = -1;
};

// EDGE-4: the button that plays the other of two filters. Its words hold the
// filter's name, so they are shortened in the middle and ask for no width, as
// the filter's name at the top (Name).
class PlayButton final : public QPushButton {
  public:
    PlayButton() {
        setSizePolicy(QSizePolicy::Ignored, QSizePolicy::Fixed);
    }
    void show_title(const QString& whole) {
        whole_ = whole;
        fit();
    }
    QSize minimumSizeHint() const override {
        return {0, QPushButton::minimumSizeHint().height()};
    }

  protected:
    void resizeEvent(QResizeEvent* event) override {
        QPushButton::resizeEvent(event);
        fit();
    }

  private:
    void fit() {
        const int around = 4 * fontMetrics().averageCharWidth();
        QString fitted = fontMetrics().elidedText(whole_, Qt::ElideMiddle, width() - around);
        fitted.replace(QLatin1Char('&'), QStringLiteral("&&")); // Not a letter to press.
        if (fitted != text())
            setText(fitted);
    }
    QString whole_;
};

// A slider that tells Ctrl-click apart: it puts the setting's default back
// and does not move the handle to the pointer.
class Slide final : public QSlider {
  public:
    explicit Slide(std::function<void()> reset)
        : QSlider(Qt::Horizontal), reset_(std::move(reset)) {
        setRange(0, steps);
        setPageStep(steps / 20);
        setSingleStep(steps / 200);
    }
    // The slider's travel, in its own steps.
    static constexpr int steps = 1000;

  protected:
    void mousePressEvent(QMouseEvent* event) override {
        if (event->button() == Qt::LeftButton && (event->modifiers() & Qt::ControlModifier)) {
            event->accept();
            reset_();
            return;
        }
        QSlider::mousePressEvent(event);
    }

  private:
    std::function<void()> reset_;
};

class Window final : public QWidget {
  public:
    Window(Session& session, unsigned long parent) : session_(session), parent_(parent) {
        setWindowTitle(QStringLiteral("Convolver"));
        auto* column = new QVBoxLayout(this);
        auto* top = new QHBoxLayout;
        choose_ = new QPushButton(QStringLiteral("Choose Filter…"));
        choose_->setToolTip(QStringLiteral(
            "Choose a filter file: a configuration, a configuration list or an impulse response"));
        filter_ = new Name;
        QFont heading = filter_->font();
        heading.setBold(true);
        filter_->setFont(heading);
        filter_->setTextInteractionFlags(Qt::TextSelectableByMouse);
        status_ = new Status;
        bypass_ = new QCheckBox(QStringLiteral("Bypass"));
        // EDGE-4: the filter menu, on a button of its own: Choose Filter…
        // stays one click.
        more_ = new QToolButton;
        more_->setArrowType(Qt::DownArrow);
        // One arrow, not a second small one for its menu.
        more_->setStyleSheet(QStringLiteral("QToolButton::menu-indicator { image: none; }"));
        more_->setFocusPolicy(Qt::StrongFocus);
        more_->setPopupMode(QToolButton::InstantPopup);
        more_->installEventFilter(this);
        menu_ = new QMenu(this);
        menu_->setToolTipsVisible(true);
        more_->setMenu(menu_);
        connect(menu_, &QMenu::aboutToShow, this, [this] { fill_menu(); });
        top->addWidget(choose_);
        top->addWidget(more_);
        top->addWidget(filter_, 1);
        top->addWidget(status_);
        top->addSpacing(8); // So that the word is not read as Bypass's.
        top->addWidget(bypass_);
        explanation_ = new Explanation;
        column->addLayout(top);
        column->addWidget(make_comparison());
        // Beside the message, the buttons that answer it (EDGE-20).
        auto* message = new QHBoxLayout;
        auto* answers = new QVBoxLayout;
        yes_ = add_button(Press::What::yes);
        no_ = add_button(Press::What::no);
        answers->addWidget(yes_);
        answers->addWidget(no_);
        answers->addStretch(1);
        yes_->hide();
        no_->hide();
        message->addWidget(explanation_, 1);
        // EDGE-4: in its place while the window asks for a filter's name.
        naming_ = new QWidget;
        auto* named = new QVBoxLayout(naming_);
        named->setContentsMargins(0, 0, 0, 0);
        asks_ = new Name;
        name_ = new QLineEdit;
        name_->setMaxLength(200);
        name_->installEventFilter(this);
        named->addWidget(asks_);
        named->addWidget(name_);
        named->addStretch(1);
        naming_->hide();
        message->addWidget(naming_, 1);
        message->addLayout(answers);
        column->addLayout(message, 1);
        column->addStretch(0); // Takes the room when there is nothing to explain.
        // The playback settings: Gain, Gain mode, Mix, Width, Latency. The
        // plug-in gives every text. Beside a menu are its tick box and a
        // short note, under them a longer one, in slots of their own.
        auto* rows = new QGridLayout;
        rows->setColumnStretch(1, 1);
        add_slider(rows, 0, Setting::gain, gain_);
        gain_mode_.note = new Note;
        match_.note = new Note;
        add_menu(rows, 1, Setting::gain_mode, gain_mode_);
        beside(rows, 1, gain_mode_.menu, add_box(Setting::match_loudness, match_), match_.note);
        rows->addWidget(gain_mode_.note, 2, 1, 1, 3);
        add_slider(rows, 3, Setting::mix, mix_);
        add_ends(rows, 4, mix_);
        add_slider(rows, 5, Setting::width, width_);
        add_ends(rows, 6, width_);
        latency_.note = new Note;
        report_delay_.note = new Note;
        add_menu(rows, 7, Setting::latency, latency_);
        beside(rows, 7, latency_.menu, latency_.note,
               add_box(Setting::report_filter_delay, report_delay_));
        rows->addWidget(report_delay_.note, 8, 1, 1, 3);
        // EDGE-20: what the project does with each speaker, in words, and
        // under it the box and the reset button.
        speakers_ = new QLabel;
        adjusted_ = new Note;
        rows->addWidget(speakers_, 9, 0, Qt::AlignTop);
        rows->addWidget(adjusted_, 9, 1, 1, 3);
        never_ = new QCheckBox;
        reset_ = add_button(Press::What::reset);
        auto* safety = new QHBoxLayout;
        safety->addWidget(never_);
        safety->addStretch(1);
        safety->addWidget(reset_);
        rows->addLayout(safety, 10, 0, 1, 4);
        column->addLayout(rows);
        settling_.setSingleShot(true);
        connect(&settling_, &QTimer::timeout, this, [this] {
            // With a menu's list open too: the click that opened it gave
            // the host the keyboard like any other, the list's own keys
            // come to it either way, and once it has gone the keys are
            // the menu's (Up, Down, Space), not the host's.
            if (dialog_ || !isVisible() || !click_.recent(clock_now()))
                return;
            if (auto* x = display())
                convolver::window::recover_click(x, parent_, winId(), id_mask());
            look_after_click();
        });
        looking_.setSingleShot(true);
        connect(&looking_, &QTimer::timeout, this, [this] { keyboard_back_here(); });
        connect(choose_, &QPushButton::clicked, this, [this] { choose(); });
        // toggled(), not clicked(): a screen reader's toggle changes the box
        // without a click. refresh() shows the plug-in's value without
        // sending it back.
        connect(bypass_, &QCheckBox::toggled, this, [this](bool on) {
            if (!showing_)
                session_.set_bypass(on);
        });
        connect(never_, &QCheckBox::toggled, this, [this](bool on) {
            if (!showing_)
                session_.pressed(on ? Press::What::tick : Press::What::untick);
        });
        refresh();
    }

    void refresh() {
        const Shown& shown = session_.shown();
        const auto text = [](const std::string& utf8) { return QString::fromStdString(utf8); };
        filter_->show_name(text(shown.filter));
        status_->show_status(text(shown.status), shown.mark, shown.tone);
        tell(status_, text(shown.status_help));
        showing_ = true;
        bypass_->setChecked(shown.bypass);
        showing_ = false;
        tell(bypass_, text(shown.bypass_help));
        explanation_->show_parts(text(shown.description), text(shown.headline),
                                 text(shown.message));
        showing_ = true;
        show_slider(gain_, shown.gain);
        show_slider(mix_, shown.mix);
        show_slider(width_, shown.width);
        // The notes' slots are for the window's least width, where each
        // note's longest text is tallest.
        gain_mode_.label->setText(text(shown.gain_mode.name));
        latency_.label->setText(text(shown.latency.name));
        speakers_->setText(text(shown.speakers.name));
        const int names =
            std::max({gain_.label->sizeHint().width(), gain_mode_.label->sizeHint().width(),
                      mix_.label->sizeHint().width(), width_.label->sizeHint().width(),
                      latency_.label->sizeHint().width(), speakers_->sizeHint().width()});
        const int room =
            least_width - 2 * layout()->contentsMargins().left() - names - layout()->spacing();
        show_menu(gain_mode_, shown.gain_mode);
        show_menu(latency_, shown.latency);
        show_box(match_, shown.match_loudness);
        show_box(report_delay_, shown.report_filter_delay);
        showing_ = false;
        const auto left = [&](const Choice& choice, const Box& box) {
            return room - choice.menu->sizeHint().width() - box.box->sizeHint().width() -
                   2 * layout()->spacing();
        };
        const auto put = [&](Note* note, const auto& has, int width) {
            note->show_note(text(has.note), text(has.note_room), width);
        };
        put(gain_mode_.note, shown.gain_mode, room);
        put(match_.note, shown.match_loudness, left(gain_mode_, match_));
        for (const auto& [row, has] :
             {std::pair{&mix_, &shown.mix}, std::pair{&width_, &shown.width}}) {
            put(row->note, *has, room);
            for (QLabel* end : {row->low, row->middle, row->high})
                end->setVisible(has->note.empty() && !end->text().isEmpty());
        }
        put(latency_.note, shown.latency, left(latency_, report_delay_));
        put(report_delay_.note, shown.report_filter_delay, room);
        show_comparison(shown);
        show_speakers(shown, room);
    }
    // Text entered in a setting's box was not a number.
    void refused() {
        QApplication::beep();
    }
    // A load finished: its result, for a screen reader.
    void say() {
        announce(*this, QString::fromStdString(session_.shown().said));
    }

    // The size the window needs, in the screen's pixels: what its controls
    // need at the desktop's scale and text size, whatever the texts say.
    convolver::window::Size needs() const {
        const QSize hint = minimumSizeHint();
        // The explanation's room is kept while there is nothing to explain,
        // so that a problem appearing does not change the window's size.
        // Nor does a question's pair of buttons beside it.
        const int text = explanation_->minimumSizeHint().height();
        const int pair =
            std::max(yes_->sizeHint().height() + no_->sizeHint().height() + layout()->spacing(),
                     naming_->sizeHint().height());
        const int has = !naming_->isHidden()       ? std::max(text, pair)
                        : explanation_->isHidden() ? -layout()->spacing()
                        : no_->isHidden()
                            ? std::max(text, yes_->isHidden() ? 0 : yes_->sizeHint().height())
                            : std::max(text, pair);
        // Nor does a second filter (EDGE-4).
        const int rows =
            comparison_->isHidden() ? comparison_->sizeHint().height() + layout()->spacing() : 0;
        const int height = hint.height() + std::max(text, pair) - has + rows;
        const qreal scale = devicePixelRatioF();
        return {
            static_cast<std::uint32_t>(std::lround(std::max(least_width, hint.width()) * scale)),
            static_cast<std::uint32_t>(std::lround(std::max(least_height, height) * scale))};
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

  protected:
    // In a setting's box, Return enters its text and Escape drops text not
    // yet entered; neither is left for anything else (Qt's box passes
    // Return on, for a dialog's default button).
    // On a button Return presses it, as Space does (Qt leaves that to a
    // dialog), and Escape answers a question with no.
    bool eventFilter(QObject* watched, QEvent* event) override {
        if (watched == name_ && event->type() == QEvent::KeyPress) {
            const int key = static_cast<QKeyEvent*>(event)->key();
            if (key == Qt::Key_Return || key == Qt::Key_Enter)
                answered(Press::What::yes);
            else if (key == Qt::Key_Escape)
                answered(Press::What::no);
            else
                return false;
            return true;
        }
        auto* button = qobject_cast<QAbstractButton*>(watched);
        if (button && event->type() == QEvent::KeyPress) {
            const auto* key = static_cast<QKeyEvent*>(event);
            if (key->key() == Qt::Key_Return || key->key() == Qt::Key_Enter) {
                if (key->isAutoRepeat())
                    return true;
                if (button == more_)
                    more_->showMenu();
                else
                    button->click();
                return true;
            }
            if (key->key() == Qt::Key_Escape && !no_->isHidden()) {
                answered(Press::What::no);
                return true;
            }
        }
        auto* box = qobject_cast<QLineEdit*>(watched);
        if (box && event->type() == QEvent::KeyPress) {
            const int key = static_cast<QKeyEvent*>(event)->key();
            if (key == Qt::Key_Escape && box->isModified()) {
                box->setModified(false);
                refresh();
                return true;
            }
            if (key == Qt::Key_Return || key == Qt::Key_Enter) {
                emit box->editingFinished();
                return true;
            }
        }
        return QWidget::eventFilter(watched, event);
    }

  private:
    void look_after_click() {
        if (const auto after = click_.next_look())
            settling_.start(*after);
    }
    // A slider's row: its name, the slider, the box for its value and the
    // unit.
    struct Row {
        QLabel* label = nullptr;
        Slide* slider = nullptr;
        QLineEdit* box = nullptr;
        QLabel* unit = nullptr;
        // Under the slider of a row that has them (add_ends()).
        QLabel* low = nullptr;
        QLabel* middle = nullptr;
        QLabel* high = nullptr;
        Note* note = nullptr;
    };
    // A menu's row: its name, the menu and its note.
    struct Choice {
        QLabel* label = nullptr;
        QComboBox* menu = nullptr;
        Note* note = nullptr;
    };
    // A tick box beside a menu, and its note.
    struct Box {
        QCheckBox* box = nullptr;
        Note* note = nullptr;
    };
    QPushButton* add_button(Press::What what) {
        auto* made = new QPushButton;
        made->installEventFilter(this);
        connect(made, &QPushButton::clicked, this, [this, what] { answered(what); });
        return made;
    }
    // A button beside the message or beside a name asked for, or another of
    // add_button()'s.
    void answered(Press::What what) {
        const bool names = session_.shown().naming && what != Press::What::reset;
        if (!names)
            return session_.pressed(what);
        // A name left as it was offered is not sent: the box may hold less
        // than the filter's own name (its length, bytes that are no text).
        session_.named(what == Press::What::yes && name_->text() != offered_
                           ? std::optional(name_->text().toStdString())
                           : std::nullopt);
        refresh();
    }
    // EDGE-4: under the top line, a row for each of the two filters compared:
    // the button that plays it or, of the one that plays, its name, and
    // beside it what was done to its level and its timing.
    QWidget* make_comparison() {
        comparison_ = new QWidget;
        auto* rows = new QGridLayout(comparison_);
        rows->setContentsMargins(0, 0, 0, 0);
        rows->setColumnStretch(0, 1);
        rows->setColumnStretch(1, 1);
        question_ = new QLabel;
        question_->setTextFormat(Qt::PlainText);
        timing_ = new QCheckBox;
        levels_ = new QCheckBox;
        connect(levels_, &QCheckBox::toggled, this, [this](bool on) {
            if (!showing_)
                session_.match_levels(on);
        });
        connect(timing_, &QCheckBox::toggled, this, [this](bool on) {
            if (!showing_)
                session_.match_timing(on);
        });
        auto* boxes = new QHBoxLayout;
        boxes->addWidget(levels_);
        boxes->addWidget(timing_);
        boxes->addStretch(1);
        rows->addWidget(question_, 0, 0);
        rows->addLayout(boxes, 0, 1);
        for (int i = 0; i < 2; ++i) {
            auto& side = sides_[static_cast<std::size_t>(i)];
            side.play = new PlayButton;
            side.play->installEventFilter(this);
            side.plays = new Name;
            QFont heading = side.plays->font();
            heading.setBold(true);
            side.plays->setFont(heading);
            side.detail = new Note;
            side.detail->setAlignment(Qt::AlignLeft | Qt::AlignVCenter);
            rows->addWidget(side.play, i + 1, 0);
            rows->addWidget(side.plays, i + 1, 0);
            rows->addWidget(side.detail, i + 1, 1);
            // The same height for a button and a name.
            rows->setRowMinimumHeight(i + 1, side.play->minimumSizeHint().height());
            side.plays->hide();
            connect(side.play, &QPushButton::clicked, this,
                    [this, i] { session_.play(static_cast<std::size_t>(i)); });
        }
        comparison_->hide();
        return comparison_;
    }
    void show_comparison(const Shown& all) {
        const auto text = [](const std::string& utf8) { return QString::fromStdString(utf8); };
        const auto& shown = all.compared;
        more_->setAccessibleName(text(all.filter_menu.name));
        tell(more_, text(all.filter_menu.help));
        // Two lines beside each filter, at the window's least width.
        const int half = (least_width - 2 * layout()->contentsMargins().left()) / 2;
        for (auto& side : sides_)
            side.detail->show_note(side.detail->text(), QStringLiteral("X\nX"), half);
        if (!shown.shown) {
            if (comparison_->isAncestorOf(focusWidget()))
                more_->setFocus(Qt::OtherFocusReason);
            comparison_->hide();
            return;
        }
        question_->setText(text(shown.question));
        showing_ = true;
        for (const auto& [box, has] :
             {std::pair{levels_, &shown.levels}, std::pair{timing_, &shown.timing}}) {
            box->setText(text(has->name));
            box->setChecked(has->ticked);
            box->setEnabled(has->enabled);
            box->setVisible(has->shown);
            tell(box, text(has->help));
        }
        showing_ = false;
        // The filter that plays has no button: the keyboard goes from it to
        // the other's, so that the same key switches back.
        for (std::size_t i = 0; i < sides_.size(); ++i) {
            const bool held = shown.sides[i].plays && sides_[i].play->hasFocus();
            if (!held)
                continue;
            sides_[1 - i].play->setEnabled(true);
            sides_[1 - i].play->show();
            sides_[1 - i].play->setFocus(Qt::OtherFocusReason);
        }
        for (std::size_t i = 0; i < sides_.size(); ++i) {
            const auto& has = shown.sides[i];
            auto& side = sides_[i];
            side.play->show_title(text(has.title));
            side.play->setEnabled(has.enabled);
            side.plays->show_name(text(has.title));
            side.play->setVisible(!has.plays);
            side.plays->setVisible(has.plays);
            side.detail->setText(text(has.detail));
            for (QWidget* one :
                 {static_cast<QWidget*>(side.play), static_cast<QWidget*>(side.plays)}) {
                tell(one, text(has.help));
                one->setAccessibleName(text(has.spoken));
            }
            tell(side.detail, text(has.help));
        }
        comparison_->show();
    }
    // What the filter menu offers now, as it opens.
    void fill_menu() {
        const auto text = [](const std::string& utf8) { return QString::fromStdString(utf8); };
        menu_->clear();
        for (const FilterItem& item : session_.shown().filter_menu.items) {
            if (item.separated)
                menu_->addSeparator();
            QString title = text(item.title);
            title.replace(QLatin1Char('&'), QStringLiteral("&&"));
            QAction* action = menu_->addAction(title);
            action->setEnabled(item.enabled);
            action->setCheckable(item.checked);
            action->setChecked(item.checked);
            action->setToolTip(item.help.empty()
                                   ? text(item.title)
                                   : QStringLiteral("<qt>") + text(item.help).toHtmlEscaped() +
                                         QStringLiteral("</qt>"));
            connect(action, &QAction::triggered, this, [this, item] { chosen(item); });
        }
    }
    void chosen(const FilterItem& item) {
        switch (item.does) {
        case FilterItem::Does::act:
            return session_.act(item);
        case FilterItem::Does::choose:
            return choose();
        case FilterItem::Does::beside:
            return choose(true);
        case FilterItem::Does::name:
            session_.name(item);
            return refresh();
        }
    }
    // EDGE-20: the speakers' rows, and the buttons beside the message.
    void show_speakers(const Shown& all, int room) {
        const auto text = [](const std::string& utf8) { return QString::fromStdString(utf8); };
        const auto& shown = all.speakers;
        adjusted_->show_note(text(shown.text), text(shown.text_room), room);
        tell(adjusted_, text(shown.whole));
        showing_ = true;
        never_->setText(text(shown.box));
        never_->setChecked(shown.ticked);
        showing_ = false;
        tell(never_, text(shown.box_help));
        // EDGE-4: a filter's name asked for takes the message's place.
        // Rename chosen again leaves what was typed, and has the keyboard.
        const bool opens = all.naming && naming_->isHidden();
        const bool fresh = all.naming && shown.asks != asked_;
        if (opens) {
            asks_->show_name(text(all.filter_menu.asks));
            name_->setAccessibleName(text(all.filter_menu.asks));
            name_->setText(text(all.filter_menu.now));
            offered_ = name_->text();
            tell(name_, text(all.filter_menu.asks_help));
            name_->setPlaceholderText(text(all.filter_menu.asks_help));
        }
        const bool typing = name_->hasFocus();
        // The keyboard goes to a new question's Cancel, and back to where
        // it was once the button that has it goes. A notice's OK takes it
        // from nothing, and keeps it for as long as the notice shows.
        const bool asks = !shown.no.empty(), answers = !shown.yes.empty();
        const bool held = yes_->hasFocus() || no_->hasFocus() || typing;
        const bool goes =
            (yes_->hasFocus() && !answers) || (no_->hasFocus() && !asks) || (typing && !all.naming);
        if (answers && !held && shown.asks != asked_)
            before_ = focusWidget();
        reset_->setText(text(shown.reset));
        tell(reset_, text(shown.reset_help));
        // With what there is to reset, which a screen reader otherwise
        // finds only by going to look.
        reset_->setAccessibleDescription(text(shown.whole + " " + shown.reset_help));
        const QString question =
            text(all.naming ? all.filter_menu.asks : all.headline + "\n" + all.message);
        for (auto [button, words] : {std::pair{yes_, &shown.yes}, std::pair{no_, &shown.no}}) {
            button->setText(text(*words));
            button->setAccessibleDescription(question);
        }
        no_->setVisible(asks);
        yes_->setVisible(answers);
        reset_->setEnabled(shown.resets);
        naming_->setVisible(all.naming);
        explanation_->setVisible(!all.naming && explanation_->says());
        if (fresh) {
            name_->setFocus(Qt::OtherFocusReason);
            if (opens)
                name_->selectAll();
        } else if (asks && shown.asks != asked_) {
            no_->setFocus(Qt::OtherFocusReason);
        } else if (goes) {
            QWidget* back = before_ && before_->isEnabled() ? before_.data() : never_;
            back->setFocus(Qt::OtherFocusReason);
            before_.clear();
        }
        asked_ = answers ? shown.asks : 0;
    }
    void add_slider(QGridLayout* rows, int row, Setting setting, Row& made) {
        made.label = new QLabel;
        made.slider = new Slide([this, setting] { session_.slider_reset(setting); });
        made.box = new QLineEdit;
        made.box->setAlignment(Qt::AlignRight);
        // Room for the longest value text, a value just inside an end of its
        // range, with the box's own margins.
        made.box->setFixedWidth(
            made.box->fontMetrics().horizontalAdvance(QStringLiteral("-99.999999")) +
            2 * made.box->fontMetrics().averageCharWidth());
        made.unit = new QLabel;
        rows->addWidget(made.label, row, 0);
        rows->addWidget(made.slider, row, 1);
        rows->addWidget(made.box, row, 2);
        rows->addWidget(made.unit, row, 3);
        // One change, as a host records it, from the press to the release;
        // a key or the wheel moves the slider without a press, and is a
        // change of its own.
        connect(made.slider, &QSlider::sliderPressed, this,
                [this, setting] { session_.slider_held(setting); });
        connect(made.slider, &QSlider::valueChanged, this, [this, setting](int value) {
            if (!showing_)
                session_.slider_moved(setting, static_cast<std::uint32_t>(value) *
                                                   (convolver::window::whole / Slide::steps));
        });
        connect(made.slider, &QSlider::sliderReleased, this,
                [this, setting] { session_.slider_released(setting); });
        // Escape in the box drops text the user has not entered.
        made.box->installEventFilter(this);
        // Return, or leaving the box: text the user changed is sent, and the
        // plug-in answers with the value it then has.
        connect(made.box, &QLineEdit::editingFinished, this, [this, setting, box = made.box] {
            if (!box->isModified())
                return;
            box->setModified(false);
            session_.entered(setting, box->text().toStdString());
        });
    }
    void add_menu(QGridLayout* rows, int row, Setting setting, Choice& made) {
        made.label = new QLabel;
        made.menu = new QComboBox;
        // What a screen reader calls the menu: on Linux Qt names a menu by
        // its choice, and by the label that goes with it.
        made.label->setBuddy(made.menu);
        rows->addWidget(made.label, row, 0);
        // activated(): the user's choice only, not refresh() showing the plug-in's.
        connect(made.menu, &QComboBox::activated, this, [this, setting](int entry) {
            if (!showing_ && entry >= 0)
                session_.chosen(setting, static_cast<std::uint32_t>(entry));
        });
    }
    QCheckBox* add_box(Setting setting, Box& made) {
        made.box = new QCheckBox;
        connect(made.box, &QCheckBox::toggled, this, [this, setting](bool on) {
            if (!showing_)
                session_.ticked(setting, on);
        });
        return made.box;
    }
    // A menu's row: the menu, then its tick box and a note in either order.
    // The note has what width is left, and is level with the others' middle.
    static void beside(QGridLayout* rows, int row, QComboBox* menu, QWidget* first,
                       QWidget* second) {
        auto* line = new QHBoxLayout;
        line->addWidget(menu);
        for (QWidget* one : {first, second}) {
            auto* note = qobject_cast<QLabel*>(one);
            if (note)
                note->setAlignment(Qt::AlignLeft | Qt::AlignVCenter);
            line->addWidget(one, note ? 1 : 0);
        }
        rows->addLayout(line, row, 1, 1, 3);
    }
    // The words under a slider's ends and its middle, and in their place its
    // note: why it does nothing, when they say nothing either.
    static void add_ends(QGridLayout* rows, int row, Row& made) {
        auto* ends = new QGridLayout;
        made.low = new QLabel;
        made.middle = new QLabel;
        made.high = new QLabel;
        ends->addWidget(made.low, 0, 0, Qt::AlignLeft);
        ends->addWidget(made.middle, 0, 1, Qt::AlignHCenter);
        ends->addWidget(made.high, 0, 2, Qt::AlignRight);
        ends->setColumnStretch(0, 1);
        ends->setColumnStretch(2, 1);
        rows->addLayout(ends, row, 1, Qt::AlignTop);
        made.note = new Note;
        rows->addWidget(made.note, row, 1, 1, 3, Qt::AlignTop);
    }
    static void show_box(const Box& box, const convolver::window::TickBox& shown) {
        box.box->setText(QString::fromStdString(shown.name));
        box.box->setChecked(shown.ticked);
        tell(box.box, QString::fromStdString(shown.help));
    }
    void show_slider(Row& row, const convolver::window::Slider& shown) {
        const auto text = [](const std::string& utf8) { return QString::fromStdString(utf8); };
        row.label->setText(text(shown.name));
        row.unit->setText(text(shown.unit).trimmed());
        row.slider->setAccessibleName(text(shown.name));
        // What a screen reader reads for the value, not the slider's steps.
        row.slider->setAccessibleDescription(text(shown.spoken));
        row.slider->setToolTip(text(shown.slider_help));
        // Also under the user's hand: the session keeps a held slider
        // where the user has it, and gives the plug-in's position once the
        // drag is over for the plug-in (a restored project).
        row.slider->setValue(static_cast<int>(
            std::lround(shown.position / (convolver::window::whole / double(Slide::steps)))));
        row.slider->setEnabled(shown.takes);
        row.box->setAccessibleName(text(shown.name) + QStringLiteral(" value"));
        tell(row.box, text(shown.box_help));
        // Read-only, not disabled: the number stays as readable as the rest.
        row.box->setReadOnly(!shown.takes);
        // Text the user is typing stays until it is entered or left.
        if (!(row.box->hasFocus() && row.box->isModified()) || !shown.takes) {
            // What was selected to type over stays selected, whatever comes.
            const auto now = text(shown.text);
            if (now != row.box->text()) {
                const bool all = row.box->hasSelectedText() &&
                                 row.box->selectedText().size() == row.box->text().size();
                row.box->setText(now);
                if (all)
                    row.box->selectAll();
            }
            row.box->setModified(false);
        }
        if (!row.low)
            return;
        row.low->setText(text(shown.low));
        row.middle->setText(text(shown.middle));
        row.high->setText(text(shown.high));
    }
    void show_menu(Choice& choice, const convolver::window::Menu& shown) {
        const auto text = [](const std::string& utf8) { return QString::fromStdString(utf8); };
        QComboBox* menu = choice.menu;
        QStringList entries;
        for (const auto& entry : shown.entries)
            entries.push_back(text(entry));
        QStringList has;
        for (int i = 0; i < menu->count(); ++i)
            has.push_back(menu->itemText(i));
        if (has != entries) {
            menu->clear();
            menu->addItems(entries);
        }
        menu->setCurrentIndex(entries.isEmpty() ? -1 : static_cast<int>(shown.chosen));
        menu->setAccessibleName(text(shown.name));
        tell(menu, text(shown.help));
    }
    void choose(bool beside = false) {
        settling_.stop();
        if (dialog_) {
            dialog_->raise();
            dialog_->activateWindow();
            return;
        }
        // The desktop's own dialog where Qt has one, any file (a list may
        // have any name), one at a time; in front of the host's window.
        dialog_ = new QFileDialog(
            nullptr, beside ? QString::fromStdString(session_.shown().filter_menu.beside_title)
                            : QStringLiteral("Choose Filter"));
        dialog_->setAttribute(Qt::WA_DeleteOnClose);
        dialog_->setFileMode(QFileDialog::ExistingFile);
        dialog_->setAcceptMode(QFileDialog::AcceptOpen);
        dialog_->setModal(true);
        session_.choosing(beside);
        dialog_->winId();
        if (auto* x = display(); x && dialog_->windowHandle()) {
            // Qt's object for the host's window (not the window itself)
            // goes with the dialog.
            if (auto* host = QWindow::fromWinId(convolver::window::host_window(x, parent_))) {
                dialog_->windowHandle()->setTransientParent(host);
                connect(dialog_, &QObject::destroyed, host, &QObject::deleteLater);
            }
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
            // Closed, though Qt deletes it only later: a click on Choose
            // Filter that follows at once must open a new dialog, not
            // raise this one.
            dialog_.clear();
            wait_.dialog_closed(
                closed_for_user_, [this] { looking_.stop(); },
                [this](int delay) { looking_.start(delay); });
        });
        dialog_->open();
    }
    // By the time the window manager has had its turn the user may have
    // gone on: with the dialog open again the keyboard is the dialog's,
    // and with a window of another program's it stays there. (A click in
    // another window of the host's before this has looked cannot be told
    // from the window manager's own choice of one, and loses the keyboard
    // to this window.) When it looks, and what it does about what it
    // finds, is KeyboardWait's.
    void keyboard_back_here() {
        using Then = convolver::window::KeyboardWait::Then;
        auto* x = display();
        if (!x || dialog_ || !isVisible())
            return;
        const auto next = wait_.found(convolver::window::keyboard_holder(
            x, convolver::window::host_window(x, parent_), winId(), id_mask()));
        if (next.then == Then::take) {
            convolver::window::take_keyboard(x, winId(), 0 /* CurrentTime */);
            // A host may answer this as it answers a click
            // (ClickKeyboard::taken): look again.
            click_.taken(clock_now());
            look_after_click();
        } else if (next.then == Then::look) {
            looking_.start(next.after);
        }
    }

  public:
    // A click in the window, at the X server's `time`, and the keyboard
    // gone from the window: ClickKeyboard's rule (embed_x11.hpp).
    void clicked(unsigned long time) {
        if (auto* x = display()) {
            convolver::window::take_keyboard(x, winId(), time);
            click_.clicked(clock_now(), time);
            look_after_click();
        }
    }
    void keyboard_lost() {
        const auto time = click_.lost(clock_now());
        auto* x = display();
        if (!time || !x || dialog_ || !isVisible())
            return;
        if (convolver::window::keyboard_holder(x, convolver::window::host_window(x, parent_),
                                               winId(),
                                               id_mask()) == convolver::window::Keyboard::free)
            convolver::window::take_keyboard(x, winId(), *time);
    }
    // The host closed the editor or replaced the project. The old
    // dialog's answer would be discarded.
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
    Name* filter_ = nullptr;
    Status* status_ = nullptr;
    QCheckBox* bypass_ = nullptr;
    Explanation* explanation_ = nullptr; // The description, a problem and its explanation.
    // EDGE-4: the filter menu, the two filters compared and, in the
    // message's place, the name of one.
    QToolButton* more_ = nullptr;
    QMenu* menu_ = nullptr;
    QWidget* comparison_ = nullptr;
    QLabel* question_ = nullptr;
    QCheckBox* levels_ = nullptr;
    QCheckBox* timing_ = nullptr;
    struct Side {
        PlayButton* play = nullptr;
        Name* plays = nullptr;
        Note* detail = nullptr;
    };
    std::array<Side, 2> sides_;
    QWidget* naming_ = nullptr;
    Name* asks_ = nullptr;
    QLineEdit* name_ = nullptr;
    QString offered_; // The name in the box as it opened.
    Row gain_, mix_, width_;
    Choice gain_mode_, latency_;
    Box match_, report_delay_;
    // EDGE-20.
    QPushButton* yes_ = nullptr; // Beside the message.
    QPushButton* no_ = nullptr;
    QLabel* speakers_ = nullptr;
    Note* adjusted_ = nullptr;
    QCheckBox* never_ = nullptr;
    QPushButton* reset_ = nullptr;
    std::uint32_t asked_ = 0;  // The question shown; 0 for none.
    QPointer<QWidget> before_; // Had the keyboard when it came.
    bool showing_ = false;     // refresh() is setting a control: not the user's change.
    static long long clock_now() {
        return std::chrono::duration_cast<std::chrono::milliseconds>(
                   std::chrono::steady_clock::now().time_since_epoch())
            .count();
    }

    convolver::window::KeyboardWait wait_;
    convolver::window::ClickKeyboard click_;
    QTimer settling_;
    QTimer looking_;
    QPointer<QFileDialog> dialog_;
    bool closed_for_user_ = false; // end_choice() closed the dialog, not the user.
};

// A click in the window takes the keyboard for it, and the pointer coming
// in or the keyboard arriving tells Qt where the window is (embed_x11.hpp).
class Clicks final : public QObject {
  public:
    explicit Clicks(Window& window) : window_(window) {}

  protected:
    bool eventFilter(QObject* watched, QEvent* event) override {
        // The second press of a double click too: the window manager gives
        // the host's window the keyboard at every press.
        if (event->type() == QEvent::MouseButtonPress ||
            event->type() == QEvent::MouseButtonDblClick) {
            const auto* widget = qobject_cast<QWidget*>(watched);
            if (widget && widget->window() == &window_)
                window_.clicked(static_cast<const QMouseEvent*>(event)->timestamp());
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
        } else if (kind == XCB_FOCUS_OUT) {
            // This window had the keyboard and another has it now: one it
            // is in (Ancestor) or one elsewhere (Nonlinear). Not a grab (a
            // menu's list), and not the other things X11 says with this
            // event: as the window takes the keyboard from one it is in,
            // with the pointer in it, it is told that the pointer no
            // longer brings it the keys (Pointer).
            const auto* lost = reinterpret_cast<const xcb_focus_out_event_t*>(event);
            if (own_ && lost->event == own_ && lost->mode == XCB_NOTIFY_MODE_NORMAL &&
                (lost->detail == XCB_NOTIFY_DETAIL_ANCESTOR ||
                 lost->detail == XCB_NOTIFY_DETAIL_NONLINEAR))
                window_.keyboard_lost();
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
        // No display named: none of this host's windows can be shown. A
        // display that is named and does not answer may answer the next
        // time (an X server with every place for a client taken has one
        // free again later), so that is this opening's fault alone.
        if (qEnvironmentVariableIsEmpty("DISPLAY"))
            session.fail(problem);
        else
            session.missed(problem);
        return 1;
    }
    // The host's window is an X11 window, on a Wayland desktop too (XWayland).
    qputenv("QT_QPA_PLATFORM", "xcb");
    starting = &session;
    qt_says = qInstallMessageHandler(said_by_qt);
    struct StartingGuard {
        ~StartingGuard() {
            starting = nullptr;
            qInstallMessageHandler(qt_says);
        }
    } starting_guard;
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
    struct NativeFilterGuard {
        QApplication& app;
        Notices& filter;
        ~NativeFilterGuard() {
            app.removeNativeEventFilter(&filter);
        }
    } notices_guard{application, notices};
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
    starting = nullptr;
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
        if (update.refused)
            window.refused();
        if (update.say)
            window.say();
    });
    session.shown_in_host(window.needs());
    return QApplication::exec();
}
