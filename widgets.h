#pragma once
#include <QtWidgets>

namespace Ui {
inline QFrame *rule(QFrame::Shape shape = QFrame::HLine) {
    auto frame = new QFrame;
    frame->setFrameShape(shape);
    frame->setFrameShadow(QFrame::Sunken);
    return frame;
}
inline QLabel *title(QString text, int extra = 0) {
    auto label = new QLabel(text);
    label->setTextFormat(Qt::PlainText);
    auto f = label->font();
    f.setBold(true);
    if (f.pointSizeF() > 0)
        f.setPointSizeF(f.pointSizeF() + extra);
    label->setFont(f);
    return label;
}
inline QLabel *note(QString text) {
    auto label = new QLabel(text);
    label->setTextFormat(Qt::PlainText);
    label->setWordWrap(true);
    label->setSizePolicy(QSizePolicy::Ignored, QSizePolicy::Preferred);
    return label;
}
inline QToolButton *tool(QString icon, QString text, bool withText = false) {
    auto b = new QToolButton;
    b->setAutoRaise(true);
    b->setText(text);
    b->setToolTip(text);
    b->setAccessibleName(text);
    b->setIcon(QIcon::fromTheme(icon));
    if(withText || b->icon().isNull())
        b->setToolButtonStyle(Qt::ToolButtonTextBesideIcon);
    return b;
}
inline QHBoxLayout *heading(QVBoxLayout *page, QString text) {
    auto h = new QHBoxLayout;
    h->addWidget(title(text,3));
    h->addStretch();
    page->addLayout(h);
    return h;
}
inline QVBoxLayout *page(QWidget *w) {
    auto v = new QVBoxLayout(w);
    v->setContentsMargins(18,14,18,14);
    v->setSpacing(12);
    return v;
}
} // namespace Ui
