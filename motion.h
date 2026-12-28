#pragma once
#include <QtWidgets>
#include <functional>

// Motion shared by the interface. Durations match Orbits and follow Plasma's animation
// speed. When animations are off, every change applies at once.
namespace Motion {
constexpr int fast = 150, normal = 260, slow = 380;

inline int ms(int base) {
    static const double factor = [] {
        QSettings globals(QStandardPaths::writableLocation(QStandardPaths::GenericConfigLocation) + "/kdeglobals",
                          QSettings::IniFormat);
        bool ok = false;
        double f = globals.value("KDE/AnimationDurationFactor", 1).toDouble(&ok);
        return ok && std::isfinite(f) ? qBound(0., f, 4.) : 1.;
    }();
    return qRound(base * factor);
}

// A number that glides to its goal and can be redirected at any time.
class Tween : public QVariantAnimation {
    double current, target;

  public:
    std::function<void()> tick;
    explicit Tween(double initial = 0, std::function<void()> changed = {})
        : current(initial), target(initial), tick(std::move(changed)) {}
    ~Tween() override { tick = {}; }
    double now() const { return current; }
    double goal() const { return target; }
    void set(double v) {
        stop();
        current = target = v;
    }
    void to(double goal, int base = normal, QEasingCurve::Type curve = QEasingCurve::OutCubic) {
        if (goal == target)
            return;
        stop();
        target = goal;
        const int length = ms(base);
        if (!length) {
            current = goal;
            if (tick)
                tick();
            return;
        }
        setStartValue(current);
        setEndValue(goal);
        setDuration(length);
        setEasingCurve(curve);
        start();
    }

  protected:
    void updateCurrentValue(const QVariant &v) override {
        if (state() == Stopped)
            return;
        current = v.toDouble();
        if (tick)
            tick();
    }
};

// A rectangle that glides. Moving the goal without animate() keeps a running glide smooth.
class Glide {
    QRectF from, to;
    Tween progress{1};
    bool placed = false;

  public:
    explicit Glide(std::function<void()> changed) { progress.tick = std::move(changed); }
    QRectF now() const {
        const double t = progress.now();
        auto mix = [t](double a, double b) { return a + (b - a) * t; };
        return {mix(from.x(), to.x()), mix(from.y(), to.y()), mix(from.width(), to.width()),
                mix(from.height(), to.height())};
    }
    QRectF goal() const { return to; }
    void follow(QRectF r) {
        to = r;
        if (!placed)
            from = r;
        placed = true;
    }
    void snap(QRectF r) {
        progress.set(1);
        from = to = r;
        placed = true;
    }
    void animate(QRectF r, int base = slow, QEasingCurve::Type curve = QEasingCurve::OutQuint) {
        if (!placed)
            return snap(r);
        if (r == to)
            return;
        from = now();
        to = r;
        progress.set(0);
        progress.to(1, base, curve);
    }
};

// Fades a widget in while it rises into place.
class Appear : public QGraphicsEffect {
    Tween progress{1};
    double rise = 0;

  public:
    explicit Appear(QObject *parent) : QGraphicsEffect(parent) {
        progress.tick = [this] {
            update();
            if (progress.now() >= 1)
                setEnabled(false);
        };
    }
    void play(double distance, int base) {
        rise = distance;
        progress.set(0);
        setEnabled(true);
        progress.to(1, base);
    }

  protected:
    void draw(QPainter *p) override {
        QPoint offset;
        const auto pixmap = sourcePixmap(Qt::DeviceCoordinates, &offset);
        if (pixmap.isNull())
            return;
        p->save();
        p->setWorldTransform({});
        p->setOpacity(p->opacity() * progress.now());
        p->drawPixmap(QPointF(offset) + QPointF(0, rise * (1 - progress.now())), pixmap);
        p->restore();
    }
};
inline void appear(QWidget *w, double rise = 0, int base = normal) {
    if (!w || !ms(base) || !w->isVisible())
        return;
    auto effect = dynamic_cast<Appear *>(w->graphicsEffect());
    if (!effect) {
        effect = new Appear(w);
        w->setGraphicsEffect(effect);
    }
    effect->play(rise, base);
}
// Show or hide without moving the neighbours smoothly, for small controls in a row.
inline void reveal(QWidget *w, bool show) {
    const bool fresh = show && w->isHidden();
    w->setVisible(show);
    if (fresh)
        appear(w);
}
inline void setText(QLabel *label, const QString &text, double rise = 0) {
    if (label->text() == text)
        return;
    label->setText(text);
    appear(label, rise);
}

// Opens and closes a widget by height, so its neighbours slide instead of jumping.
class Fold : public QObject {
    QWidget *widget;
    Tween height;
    int limit;

    void finish() {
        widget->setMaximumHeight(limit);
        widget->setVisible(open);
    }

  public:
    bool open;
    explicit Fold(QWidget *w) : QObject(w), widget(w), limit(w->maximumHeight()), open(!w->isHidden()) {
        setObjectName("motion-fold");
        height.tick = [this] {
            widget->setMaximumHeight(qRound(height.now()));
            if (height.now() == height.goal())
                finish();
        };
    }
    static Fold *of(const QWidget *w) {
        return static_cast<Fold *>(w->findChild<QObject *>("motion-fold", Qt::FindDirectChildrenOnly));
    }
    void set(bool show) {
        const bool animate = ms(normal) && widget->parentWidget() && widget->parentWidget()->isVisible();
        if (show == open && (animate || widget->isHidden() == !show))
            return;
        const int start = widget->isHidden() ? 0 : widget->height();
        open = show;
        if (!animate) {
            height.set(0);
            finish();
            return;
        }
        int end = 0;
        if (show) {
            widget->setMaximumHeight(start);
            widget->setVisible(true);
            const auto room = widget->parentWidget()->contentsRect().width();
            end = widget->hasHeightForWidth() ? widget->heightForWidth(qMax(widget->width(), room - 36))
                                              : widget->sizeHint().height();
            end = qBound(1, end, limit);
            appear(widget);
        }
        height.set(start);
        if (start == end)
            finish();
        else
            height.to(end, normal);
    }
};
inline void fold(QWidget *w, bool show) {
    auto f = Fold::of(w);
    (f ? f : new Fold(w))->set(show);
}
// The intended state, which a closing widget reaches a moment later.
inline bool shown(const QWidget *w) {
    auto f = Fold::of(w);
    return f ? f->open : !w->isHidden();
}

// List whose highlight glides between rows. New rows fade in and moved rows slide.
class List : public QListWidget {
    class Delegate : public QStyledItemDelegate {
        List *view;

      public:
        explicit Delegate(List *l) : QStyledItemDelegate(l), view(l) {}
        void paint(QPainter *p, const QStyleOptionViewItem &option, const QModelIndex &index) const override {
            auto o = option;
            o.state &= ~(QStyle::State_Selected | QStyle::State_MouseOver | QStyle::State_HasFocus);
            const auto id = key(index);
            const double left = 1 - view->arrange.now();
            p->save();
            if (view->fresh.contains(id)) {
                p->setOpacity(p->opacity() * (1 - left));
                p->translate(-10 * left, 0);
            } else
                p->translate(0, view->shift.value(id) * left);
            QStyledItemDelegate::paint(p, o, index);
            p->restore();
        }
    };
    Tween arrange{1}, marked, hovered, strength;
    Glide marker, pointer;
    QHash<QString, double> places, shift;
    QSet<QString> fresh;
    QPersistentModelIndex under;

    static QString key(const QModelIndex &i) {
        auto id = i.data(Qt::UserRole).toString();
        return id.isEmpty() ? "text:" + i.data().toString() : "id:" + id;
    }
    QRectF place(const QModelIndex &i) const {
        return QRectF(visualRect(i)).translated(0, verticalScrollBar()->value());
    }
    void arrangeRows() {
        QHash<QString, double> now;
        for (int i = 0; i < count(); i++)
            now[key(model()->index(i, 0))] = place(model()->index(i, 0)).y();
        if (now == places)
            return;
        const double left = 1 - arrange.now();
        QHash<QString, double> moved;
        QSet<QString> added;
        for (auto i = now.cbegin(); i != now.cend(); ++i)
            if (!places.contains(i.key()) || (fresh.contains(i.key()) && left > 0))
                added << i.key();
            else
                moved[i.key()] = places[i.key()] + shift.value(i.key()) * left - i.value();
        places = now;
        shift = moved;
        fresh = added;
        arrange.set(0);
        arrange.to(1, slow);
    }

  public:
    List()
        : marker([this] { viewport()->update(); }), pointer([this] { viewport()->update(); }) {
        for (auto t : {&arrange, &marked, &hovered, &strength})
            t->tick = [this] { viewport()->update(); };
        setItemDelegate(new Delegate(this));
        setMouseTracking(true);
        setVerticalScrollMode(QAbstractItemView::ScrollPerPixel);
    }

  protected:
    void paintEvent(QPaintEvent *e) override {
        arrangeRows();
        const auto selected = currentIndex();
        const bool on = selected.isValid() && selectionModel()->isSelected(selected);
        if (on)
            marked.now() > 0 ? marker.animate(place(selected)) : marker.snap(place(selected));
        marked.to(on, fast);
        strength.to(hasFocus(), fast);
        const bool over = under.isValid() && under != selected && (under.flags() & Qt::ItemIsSelectable);
        if (over)
            hovered.now() > 0 ? pointer.animate(place(under), fast, QEasingCurve::OutCubic)
                              : pointer.snap(place(under));
        hovered.to(over, fast);
        {
            QPainter p(viewport());
            p.setRenderHint(QPainter::Antialiasing);
            p.setPen(Qt::NoPen);
            p.translate(0, -verticalScrollBar()->value());
            auto fill = palette().color(QPalette::Text);
            fill.setAlphaF(0.08 * hovered.now());
            p.setBrush(fill);
            p.drawRoundedRect(pointer.now(), 6, 6);
            fill = palette().color(QPalette::Active, QPalette::Highlight);
            fill.setAlphaF((0.32 + 0.16 * strength.now()) * marked.now());
            p.setBrush(fill);
            p.drawRoundedRect(marker.now(), 6, 6);
        }
        QListWidget::paintEvent(e);
    }
    void mouseMoveEvent(QMouseEvent *e) override {
        QListWidget::mouseMoveEvent(e);
        under = indexAt(e->position().toPoint());
        viewport()->update();
    }
    bool viewportEvent(QEvent *e) override {
        if (e->type() == QEvent::Leave) {
            under = QModelIndex();
            viewport()->update();
        }
        return QListWidget::viewportEvent(e);
    }
};

// Status line that folds away when empty. text() is the intended text, not a closing one.
class Status : public QLabel {
    QString value;

  public:
    Status() { hide(); }
    QString text() const { return value; }
    void clear() { setText({}); }
    void setText(const QString &text) {
        if (value == text)
            return;
        value = text;
        if (!text.isEmpty()) {
            const bool replaced = shown(this);
            QLabel::setText(text);
            if (replaced)
                appear(this);
        }
        fold(this, !text.isEmpty());
    }
};
} // namespace Motion
