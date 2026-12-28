#pragma once
#include "model.h"
#include "motion.h"
#include <map>
#include <memory>
class Canvas : public QWidget {
    // What is on screen for one display. It outlives the display while fading out.
    struct Node {
        Obj row;
        Motion::Glide frame;
        Motion::Tween alive, active, hover, primary, details;
        explicit Node(std::function<void()> tick) : frame(tick) {
            for (auto t : {&alive, &active, &hover, &primary, &details})
                t->tick = tick;
        }
    };
    std::map<QString, std::unique_ptr<Node>> nodes;
    Motion::Tween guideX, guideY, focused, empty;
    int lineX = 0, lineY = 0;
    QSize painted;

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
        for (auto t : {&guideX, &guideY, &focused, &empty})
            t->tick = [this] { update(); };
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
        empty.to(bounds.isEmpty(), Motion::normal);
        if (empty.now() > 0) {
            p.setOpacity(empty.now());
            p.setPen(ink);
            p.drawText(rect(), Qt::AlignCenter, "No active displays detected");
            p.setOpacity(1);
        }
        if (!dragging && !bounds.isEmpty()) {
            zoom = qMin((width() - 80.) / bounds.width(), (height() - 54.) / bounds.height());
            offset = QPointF(width() / 2., height() / 2.) - QRectF(bounds).center() * zoom;
        }
        const bool resized = painted != size();
        painted = size();
        p.setRenderHint(QPainter::Antialiasing);
        QSet<QString> present;
        for (const auto &o : rows) {
            const auto id = o["name"].toString();
            present << id;
            auto &slot = nodes[id];
            if (!slot)
                slot = std::make_unique<Node>([this] { update(); });
            slot->row = o;
            const auto target = box(o);
            // Follow the pointer and window resizing directly. Animate every other change.
            if (dragging)
                slot->frame.snap(target);
            else if (resized)
                slot->frame.follow(target);
            else
                slot->frame.animate(target);
            slot->alive.to(1, Motion::slow);
            slot->active.to(id == selected, Motion::fast);
            slot->hover.to(id == hover, Motion::fast);
            slot->primary.to(o["primary"].toBool(), Motion::normal);
        }
        for (auto i = nodes.begin(); i != nodes.end();) {
            auto &n = *i->second;
            if (!present.contains(i->first)) {
                n.alive.to(0, Motion::normal);
                if (n.alive.now() <= 0) {
                    i = nodes.erase(i);
                    continue;
                }
            }
            paintDisplay(p, n);
            ++i;
        }
        p.setOpacity(1);
        guideX.to(gx != INT_MIN, Motion::fast);
        guideY.to(gy != INT_MIN, Motion::fast);
        if (gx != INT_MIN)
            lineX = offset.x() + gx * zoom;
        if (gy != INT_MIN)
            lineY = offset.y() + gy * zoom;
        focused.to(hasFocus(), Motion::fast);
        p.setPen(QPen(accent, 1, Qt::DashLine));
        p.setOpacity(guideX.now());
        p.drawLine(lineX, 0, lineX, height());
        p.setOpacity(guideY.now());
        p.drawLine(0, lineY, width(), lineY);
        p.setOpacity(focused.now());
        p.setBrush(Qt::NoBrush);
        p.drawRect(rect().adjusted(1, 1, -2, -2));
    }
    void paintDisplay(QPainter &p, Node &n) {
        const auto pal = palette();
        const auto ink = pal.color(QPalette::Text), accent = pal.color(QPalette::Highlight);
        const auto &o = n.row;
        const auto id = o["name"].toString();
        const double active = n.active.now(), alive = n.alive.now();
        auto blend = [](QColor a, QColor b, double t) {
            auto mix = [t](double x, double y) { return x + (y - x) * t; };
            return QColor::fromRgbF(mix(a.redF(), b.redF()), mix(a.greenF(), b.greenF()),
                                    mix(a.blueF(), b.blueF()), mix(a.alphaF(), b.alphaF()));
        };
        auto r = n.frame.now().adjusted(2, 2, -2, -2);
        // Displays grow into the layout and shrink out of it.
        const double inset = 0.06 * (1 - alive);
        r.adjust(r.width() * inset, r.height() * inset, -r.width() * inset, -r.height() * inset);
        auto idle = ink, chosen = accent;
        idle.setAlphaF((12 + 13 * n.hover.now()) / 255);
        chosen.setAlphaF((35 + 13 * n.hover.now()) / 255);
        p.setOpacity(alive);
        p.setBrush(pal.window());
        p.setPen(Qt::NoPen);
        p.drawRoundedRect(r, 5, 5);
        p.setBrush(blend(idle, chosen, active));
        p.setPen(QPen(blend(pal.color(QPalette::Mid), accent, active), 1 + active,
                      id.startsWith("Virtual-") ? Qt::DashLine : Qt::SolidLine));
        p.drawRoundedRect(r, 5, 5);
        p.save();
        p.setClipRect(r);
        p.setPen(ink);
        auto f = font();
        f.setBold(true);
        p.setFont(f);
        const int h = p.fontMetrics().height();
        const auto label = o["managed"].toString(id);
        const auto goal = n.frame.goal();
        n.details.to(goal.height() > h * 4 && goal.width() > p.fontMetrics().horizontalAdvance(modeText(o)) + 20,
                     Motion::normal);
        const double details = n.details.now(), main = n.primary.now();
        p.drawText(r.translated(0, -h * .65 * details), Qt::AlignCenter,
                   p.fontMetrics().elidedText(label, Qt::ElideRight, qMax(0, int(r.width() - 16))));
        p.setFont(font());
        p.setOpacity(alive * details);
        p.drawText(r.translated(0, h * .65), Qt::AlignCenter, modeText(o));
        p.setOpacity(alive * main);
        p.fillRect(QRectF(r.center().x() - 18 * main, r.top() + 4, 36 * main, 3), blend(ink, accent, active));
        if (r.height() > h * 5)
            p.drawText(r.adjusted(0, 0, 0, -7), Qt::AlignBottom | Qt::AlignHCenter, "Primary");
        p.restore();
    }
    void leaveEvent(QEvent *) override {
        hover.clear();
        update();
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
