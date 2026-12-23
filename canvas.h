#pragma once
#include "model.h"
#include <QtWidgets>
class Canvas : public QWidget {
  public:
    Rows rows;
    QString selected, hover;
    QPointF offset, start;
    double zoom = 1;
    bool dragging = false;
    QRect original;
    int gx = INT_MIN, gy = INT_MIN;
    std::function<void(QString)> select;
    std::function<void(QPoint)> moveDisplay;
    Canvas() {
        setFocusPolicy(Qt::StrongFocus);
        setMouseTracking(true);
        setMinimumHeight(175);
        setAccessibleName(
            "Display layout. Tab through the display list or use arrows to move a managed display.");
    }
    QRectF box(Obj o) {
        auto g = geometryOf(o);
        return {offset + QPointF(g.topLeft()) * zoom, QSizeF(g.size()) * zoom};
    }
    QString hit(QPointF p) {
        for (auto o : rows)
            if (box(o).contains(p))
                return o["name"].toString();
        return {};
    }
    void paintEvent(QPaintEvent *) override {
        QPainter p(this);
        auto pal = palette();
        auto ink = pal.color(QPalette::Text), accent = pal.color(QPalette::Highlight);
        p.fillRect(rect(), pal.base());
        auto dot = ink;
        dot.setAlpha(27);
        p.setPen(dot);
        for (int i = 10; i < width(); i += 16)
            for (int j = 10; j < height(); j += 16)
                p.drawPoint(i, j);
        QRect bounds;
        for (auto o : rows)
            bounds |= geometryOf(o);
        if (bounds.isEmpty()) {
            p.setPen(ink);
            p.drawText(rect(), Qt::AlignCenter, "No active displays detected");
            return;
        }
        if (!dragging) {
            zoom = qMin((width() - 80.) / bounds.width(), (height() - 54.) / bounds.height());
            offset = QPointF(width() / 2., height() / 2.) - QRectF(bounds).center() * zoom;
        }
        p.setRenderHint(QPainter::Antialiasing);
        for (auto o : rows) {
            auto id = o["name"].toString();
            auto r = box(o).adjusted(2, 2, -2, -2);
            bool active = id == selected, virt = id.startsWith("Virtual-");
            auto fill = active ? accent : ink;
            fill.setAlpha(active ? 35 : id == hover ? 25 : 12);
            p.setBrush(pal.window());
            p.setPen(Qt::NoPen);
            p.drawRoundedRect(r, 5, 5);
            p.setBrush(fill);
            p.setPen(QPen(active ? accent : pal.color(QPalette::Mid), active ? 2 : 1,
                          virt ? Qt::DashLine : Qt::SolidLine));
            p.drawRoundedRect(r, 5, 5);
            p.save();
            p.setClipRect(r);
            p.setPen(ink);
            auto f = font();
            f.setBold(true);
            p.setFont(f);
            int h = p.fontMetrics().height();
            auto label = o["managed"].toString(id);
            bool details =
                r.height() > h * 4 && r.width() > p.fontMetrics().horizontalAdvance(modeText(o)) + 16;
            p.drawText(r.translated(0, details ? -h * .65 : 0), Qt::AlignCenter,
                       p.fontMetrics().elidedText(label, Qt::ElideRight, qMax(0, int(r.width() - 16))));
            p.setFont(font());
            if (details)
                p.drawText(r.translated(0, h * .65), Qt::AlignCenter, modeText(o));
            if (o["primary"].toBool()) {
                p.fillRect(QRectF(r.center().x() - 18, r.top() + 4, 36, 3), active ? accent : ink);
                if (r.height() > h * 5)
                    p.drawText(r.adjusted(0, 0, 0, -7), Qt::AlignBottom | Qt::AlignHCenter, "Primary");
            }
            p.restore();
        }
        p.setPen(QPen(accent, 1, Qt::DashLine));
        if (gx != INT_MIN) {
            int x = offset.x() + gx * zoom;
            p.drawLine(x, 0, x, height());
        }
        if (gy != INT_MIN) {
            int y = offset.y() + gy * zoom;
            p.drawLine(0, y, width(), y);
        }
        if (hasFocus())
            p.drawRect(rect().adjusted(1, 1, -2, -2));
    }
    void mousePressEvent(QMouseEvent *e) override {
        auto id = hit(e->position());
        if (id.isEmpty())
            return;
        select(id);
        for (auto o : rows)
            if (o["name"] == id && o.value("managed").isString()) {
                dragging = true;
                start = e->position();
                original = geometryOf(o);
            }
    }
    void mouseMoveEvent(QMouseEvent *e) override {
        if (!dragging) {
            hover = hit(e->position());
            setCursor(hover.isEmpty() ? Qt::ArrowCursor : Qt::PointingHandCursor);
            update();
            return;
        }
        auto r = original.translated(((e->position() - start) / zoom).toPoint());
        gx = gy = INT_MIN;
        for (auto o : rows)
            if (o["name"] != selected) {
                auto g = geometryOf(o);
                for (int x : {g.x(), g.right() + 1})
                    for (int dx : {0, r.width()})
                        if (qAbs(x - r.x() - dx) * zoom < 9) {
                            gx = x;
                            r.moveLeft(x - dx);
                        }
                for (int y : {g.y(), g.bottom() + 1})
                    for (int dy : {0, r.height()})
                        if (qAbs(y - r.y() - dy) * zoom < 9) {
                            gy = y;
                            r.moveTop(y - dy);
                        }
            }
        moveDisplay(r.topLeft());
        update();
    }
    void mouseReleaseEvent(QMouseEvent *) override {
        dragging = false;
        gx = gy = INT_MIN;
        update();
    }
    void keyPressEvent(QKeyEvent *e) override {
        auto k = e->key();
        if (k >= Qt::Key_Left && k <= Qt::Key_Down) {
            for (auto o : rows)
                if (o["name"] == selected && o.value("managed").isString())
                    moveDisplay(geometryOf(o).topLeft() +
                                QPoint((k == Qt::Key_Right) - (k == Qt::Key_Left),
                                       (k == Qt::Key_Down) - (k == Qt::Key_Up)) *
                                    (e->modifiers() & Qt::ShiftModifier ? 10 : 1));
        } else
            QWidget::keyPressEvent(e);
    }
};
