#pragma once
#include "motion.h"

// The title bar blends into the interface, as in Orbits: the sidebar header and page
// headings move the window, and window buttons follow the order chosen in Plasma.
namespace Ui {
constexpr int pageTop = 14, controlSize = 36, windowButton = 32, windowRadius = 12;

inline QColor mix(QColor a, QColor b, double t) {
    return QColor::fromRgbF(a.redF() + (b.redF() - a.redF()) * t, a.greenF() + (b.greenF() - a.greenF()) * t,
                            a.blueF() + (b.blueF() - a.blueF()) * t);
}
inline QColor tint(const QPalette &p, double t) { return mix(p.color(QPalette::Window), p.color(QPalette::WindowText), t); }
inline QColor sidebarColor(const QPalette &p) { return tint(p, 0.035); }

struct WindowButtonOrder {
    QStringList left, right;
};
inline const WindowButtonOrder &windowButtons() {
    static const auto order = [] {
        QSettings kwin(QStandardPaths::writableLocation(QStandardPaths::GenericConfigLocation) + "/kwinrc",
                       QSettings::IniFormat);
        auto read = [&](QString key, QString fallback) {
            QStringList names;
            for (auto c : kwin.value("org.kde.kdecoration2/" + key, fallback).toString()) {
                if (c == 'I') names << "minimize";
                if (c == 'A') names << "maximize";
                if (c == 'X') names << "close";
            }
            return names;
        };
        WindowButtonOrder o{read("ButtonsOnLeft", "MS"), read("ButtonsOnRight", "HIAX")};
        if (!o.left.contains("close") && !o.right.contains("close"))
            o.right << "close";
        return o;
    }();
    return order;
}
inline int buttonsWidth(qsizetype count) { return count ? int(count) * (windowButton + 2) - 2 : 0; }

// Flat button with the outline icons used by Orbits, drawn on a 24 × 24 grid.
class GlyphButton : public QAbstractButton {
    QString glyph;
    Motion::Tween hover, press, awake{1}, large, turn;
    bool busy = false;

    void spin() {
        turn.set(0);
        turn.to(360, 900, QEasingCurve::Linear);
    }

  public:
    GlyphButton(QString name, QString label, int size, QWidget *parent = nullptr)
        : QAbstractButton(parent), glyph(name) {
        setFixedSize(size, size);
        setLabel(label);
        setAttribute(Qt::WA_Hover);
        setFocusPolicy(Qt::TabFocus);
        for (auto t : {&hover, &press, &awake, &large, &turn})
            t->tick = [this] { update(); };
        connect(this, &QAbstractButton::pressed, this, [this] { press.to(1, 80); });
        connect(this, &QAbstractButton::released, this, [this] { press.to(0, Motion::fast); });
        // A turn always completes, so short requests do not stop it halfway.
        connect(&turn, &QAbstractAnimation::finished, this, [this] {
            if (busy)
                QTimer::singleShot(0, this, [this] { spin(); });
        });
    }
    void setLabel(QString label) {
        setToolTip(label);
        setAccessibleName(label);
    }
    void setBusy(bool on) {
        busy = on;
        if (on && Motion::ms(900) && turn.state() != QAbstractAnimation::Running)
            spin();
    }

  protected:
    bool event(QEvent *e) override {
        if (e->type() == QEvent::Enter || e->type() == QEvent::Leave)
            hover.to(e->type() == QEvent::Enter, Motion::fast);
        if (glyph != "menu" && glyph != "refresh" &&
            (e->type() == QEvent::WindowActivate || e->type() == QEvent::WindowDeactivate))
            awake.to(e->type() == QEvent::WindowActivate ? 1 : 0, Motion::normal);
        return QAbstractButton::event(e);
    }
    void paintEvent(QPaintEvent *) override {
        QPainter p(this);
        p.setRenderHint(QPainter::Antialiasing);
        const bool danger = glyph == "close", dark = palette().color(QPalette::Window).lightnessF() < 0.5;
        const double level = qMax(hover.now(), press.now());
        if (level > 0) {
            QColor fill = danger ? QColor(dark ? "#c8485a" : "#c02b3c") : palette().color(QPalette::WindowText);
            if (danger)
                fill = mix(fill, fill.darker(115), press.now());
            fill.setAlphaF(level * (danger ? 1 : (dark ? 0.10 : 0.07) + 0.06 * press.now()));
            p.setPen(Qt::NoPen);
            p.setBrush(fill);
            p.drawRoundedRect(rect(), 8, 8);
        }
        if (hasFocus()) {
            p.setPen(QPen(palette().color(QPalette::Highlight), 2));
            p.setBrush(Qt::NoBrush);
            p.drawRoundedRect(QRectF(rect()).adjusted(1, 1, -1, -1), 7, 7);
        }
        const double ink = isEnabled() ? 0.55 + 0.45 * awake.now() : 0.55;
        p.setOpacity(ink);
        // Icons shrink slightly under a press and turn while busy.
        const double scale = 20 / 24. * (1 - 0.1 * press.now());
        p.translate(width() / 2., height() / 2.);
        p.rotate(turn.now());
        p.scale(scale, scale);
        p.translate(-12, -12);
        const auto text = palette().color(QPalette::WindowText);
        p.setPen(QPen(danger ? mix(text, Qt::white, level) : text, 1.6, Qt::SolidLine,
                      Qt::RoundCap, Qt::RoundJoin));
        p.setBrush(Qt::NoBrush);
        if (glyph == "close") {
            p.drawLine(QPointF(6.5, 6.5), QPointF(17.5, 17.5));
            p.drawLine(QPointF(17.5, 6.5), QPointF(6.5, 17.5));
        } else if (glyph == "minimize")
            p.drawLine(QPointF(7, 12.5), QPointF(17, 12.5));
        else if (glyph == "menu")
            for (double y : {7., 12., 17.})
                p.drawLine(QPointF(4.5, y), QPointF(19.5, y));
        else if (glyph == "refresh") {
            p.drawArc(QRectF(4.5, 4.5, 15, 15), 46 * 16, 314 * 16);
            p.drawPolyline(QPolygonF{{19.5, 3.5}, {19.5, 7.5}, {15.5, 7.5}});
        } else {
            large.to(window()->isMaximized(), Motion::normal);
            p.setOpacity(ink * (1 - large.now()));
            p.drawRoundedRect(QRectF(7, 7, 10, 10), 1.6, 1.6);
            p.setOpacity(ink * large.now());
            p.drawRoundedRect(QRectF(6.5, 9.5, 8, 8), 1.4, 1.4);
            QPainterPath back(QPointF(9.5, 9.5));
            back.lineTo(9.5, 8);
            back.quadTo(9.5, 6.5, 11, 6.5);
            back.lineTo(16, 6.5);
            back.quadTo(17.5, 6.5, 17.5, 8);
            back.lineTo(17.5, 13);
            back.quadTo(17.5, 14.5, 16, 14.5);
            back.lineTo(14.5, 14.5);
            p.drawPath(back);
        }
    }
};

// Paints the rounded window, its sidebar and its border.
class Surface : public QWidget {
  public:
    QWidget *rail = nullptr;

  protected:
    void paintEvent(QPaintEvent *) override {
        QPainter p(this);
        p.setRenderHint(QPainter::Antialiasing);
        const bool filled = window()->isMaximized() || window()->isFullScreen();
        QPainterPath shape;
        if (filled)
            shape.addRect(rect());
        else
            shape.addRoundedRect(QRectF(rect()).adjusted(.5, .5, -.5, -.5), windowRadius, windowRadius);
        p.fillPath(shape, palette().color(QPalette::Window));
        if (rail) {
            const double edge = rail->geometry().right() + 1;
            p.save();
            p.setClipRect(QRectF(0, 0, edge, height()));
            p.fillPath(shape, sidebarColor(palette()));
            p.restore();
            p.setPen(tint(palette(), 0.10));
            p.drawLine(QPointF(edge - .5, 0), QPointF(edge - .5, height()));
        }
        if (!filled) {
            p.setPen(tint(palette(), 0.16));
            p.drawPath(shape);
        }
    }
};

// Resize handle for a window without system decorations.
class Edge : public QWidget {
    Qt::Edges edges;

  public:
    Edge(Qt::Edges e, QWidget *parent) : QWidget(parent), edges(e) {
        const bool corner = (e & (Qt::LeftEdge | Qt::RightEdge)) && (e & (Qt::TopEdge | Qt::BottomEdge));
        setCursor(!corner ? (e & (Qt::LeftEdge | Qt::RightEdge) ? Qt::SizeHorCursor : Qt::SizeVerCursor)
                  : e == (Qt::TopEdge | Qt::LeftEdge) || e == (Qt::BottomEdge | Qt::RightEdge) ? Qt::SizeFDiagCursor
                                                                                               : Qt::SizeBDiagCursor);
    }
    void place() {
        const bool x = bool(edges & (Qt::LeftEdge | Qt::RightEdge)), y = bool(edges & (Qt::TopEdge | Qt::BottomEdge));
        const int grip = x && y ? 8 : 4, w = parentWidget()->width(), h = parentWidget()->height();
        setGeometry(edges & Qt::RightEdge ? w - grip : 0, edges & Qt::BottomEdge ? h - grip : 0, x ? grip : w,
                    y ? grip : h);
    }

  protected:
    void mousePressEvent(QMouseEvent *e) override {
        if (e->button() == Qt::LeftButton && window()->windowHandle())
            window()->windowHandle()->startSystemResize(edges);
    }
};

class BlendedWindow : public QMainWindow {
    QList<Edge *> grips;
    QWidget *leftControls = nullptr, *rightControls = nullptr;
    QPointF origin;
    bool pressed = false;

    QWidget *controls(const QStringList &names) {
        auto box = new QWidget(this);
        auto row = new QHBoxLayout(box);
        row->setContentsMargins(0, 0, 0, 0);
        row->setSpacing(2);
        for (const auto &name : names) {
            auto b = new GlyphButton(name, name == "close" ? "Close" : name == "minimize" ? "Minimize" : "Maximize",
                                     windowButton);
            b->setFocusPolicy(Qt::NoFocus);
            connect(b, &QAbstractButton::clicked, this, [this, name] {
                name == "close" ? void(close()) : name == "minimize" ? showMinimized() : toggleMaximized();
            });
            if (name == "maximize")
                maximizeButtons << b;
            row->addWidget(b);
        }
        box->setFixedSize(buttonsWidth(names.size()), windowButton);
        box->setVisible(!names.isEmpty());
        return box;
    }
    QList<GlyphButton *> maximizeButtons;
    void toggleMaximized() { isMaximized() ? showNormal() : showMaximized(); }
    void placeOverlays() {
        if (!rightControls)
            return;
        leftControls->move(12, 10);
        rightControls->move(width() - rightControls->width() - 12, pageTop + (controlSize - windowButton) / 2);
        for (auto g : grips) {
            g->place();
            g->setVisible(!isMaximized() && !isFullScreen());
        }
    }

  protected:
    // Whether a point belongs to the empty space that acts as the title bar.
    virtual bool isTitleBar(QPoint) const = 0;
    BlendedWindow() {
        setWindowFlag(Qt::FramelessWindowHint);
        setAttribute(Qt::WA_TranslucentBackground);
    }
    // Call after the central widget is in place, so the buttons and handles stay above it.
    void addWindowControls() {
        leftControls = controls(windowButtons().left);
        rightControls = controls(windowButtons().right);
        for (Qt::Edges e : {Qt::Edges(Qt::TopEdge), Qt::Edges(Qt::BottomEdge), Qt::Edges(Qt::LeftEdge),
                            Qt::Edges(Qt::RightEdge), Qt::TopEdge | Qt::LeftEdge, Qt::BottomEdge | Qt::RightEdge,
                            Qt::TopEdge | Qt::RightEdge, Qt::BottomEdge | Qt::LeftEdge})
            grips << new Edge(e, this);
        placeOverlays();
    }
    void resizeEvent(QResizeEvent *e) override {
        QMainWindow::resizeEvent(e);
        placeOverlays();
    }
    void changeEvent(QEvent *e) override {
        QMainWindow::changeEvent(e);
        if (e->type() == QEvent::WindowStateChange) {
            for (auto b : maximizeButtons)
                b->setLabel(isMaximized() ? "Restore" : "Maximize");
            placeOverlays();
        }
        if (e->type() == QEvent::WindowStateChange || e->type() == QEvent::ActivationChange)
            update();
    }
    void mousePressEvent(QMouseEvent *e) override {
        pressed = e->button() == Qt::LeftButton && isTitleBar(e->position().toPoint());
        origin = e->position();
    }
    void mouseMoveEvent(QMouseEvent *e) override {
        if (pressed && (e->buttons() & Qt::LeftButton) && windowHandle() &&
            (e->position() - origin).manhattanLength() > QApplication::startDragDistance()) {
            pressed = false;
            windowHandle()->startSystemMove();
        }
    }
    void mouseReleaseEvent(QMouseEvent *) override { pressed = false; }
    void mouseDoubleClickEvent(QMouseEvent *e) override {
        pressed = false;
        if (e->button() == Qt::LeftButton && isTitleBar(e->position().toPoint()))
            toggleMaximized();
    }
    void contextMenuEvent(QContextMenuEvent *e) override {
        if (!isTitleBar(e->pos()))
            return e->ignore();
        auto menu = new QMenu(this);
        menu->setAttribute(Qt::WA_DeleteOnClose);
        menu->addAction("Minimize", this, [this] { showMinimized(); });
        menu->addAction(isMaximized() ? "Restore" : "Maximize", this, [this] { toggleMaximized(); });
        menu->addAction("Close", this, [this] { close(); });
        menu->popup(e->globalPos());
    }
};
} // namespace Ui
