#pragma once
#include "model.h"
#include "motion.h"
class Editor : public QWidget {
  public:
    QLineEdit name;
    QComboBox preset, rate, scale, rotation, place;
    QSpinBox w, h, x, y;
    QCheckBox primary{"Make primary"};
    QLabel error;
    std::function<void()> changed;
    bool loading = false;
    explicit Editor(bool inlineEditor = false) {
        auto grid = new QGridLayout(this);
        grid->setContentsMargins(0, 0, 0, 0);
        grid->setHorizontalSpacing(12);
        grid->setVerticalSpacing(8);
        auto field = [&](QString title, QWidget *v, int r, int col) {
            auto l = new QLabel(title);
            l->setBuddy(v);
            grid->addWidget(l, r, col, Qt::AlignRight | Qt::AlignVCenter);
            grid->addWidget(v, r, col + 1);
        };
        if(!inlineEditor)field("&Name", &name, 0, 0);
        else {name.setParent(this);name.hide();}
        field("&Resolution", &preset, 1, 0);
        preset.addItems({"1280 × 720","1280 × 800","1920 × 1080","1920 × 1200", "2560 × 1440", "2560 × 1600", "3440 × 1440",
                         "3840 × 2160", "Custom"});
        auto pair = new QHBoxLayout;
        for (auto s : {&w, &h}) {
            s->setRange(1, 8192);
            s->setSuffix(" px");
            pair->addWidget(s);
        }
        w.setAccessibleName("Width");
        h.setAccessibleName("Height");
        grid->addLayout(pair, inlineEditor?4:2, 1);
        field("Refresh (H&z)", &rate, inlineEditor?2:3, 0);
        rate.setEditable(true);
        rate.addItems({"30", "60", "90", "100", "120", "144", "165", "180", "240"});
        field("&Scale", &scale, inlineEditor?1:0, 2);
        for (int i = 100; i <= 300; i += 25)
            scale.addItem(QString::number(i) + "%");
        field("&Orientation", &rotation, inlineEditor?2:1, 2);
        rotation.addItems({"Landscape", "Portrait left", "Inverted", "Portrait right"});
        field("&Placement", &place, inlineEditor?3:2, 2);
        place.addItems({"Right of layout", "Coordinates"});
        auto coords = new QHBoxLayout;
        for (auto s : {&x, &y}) {
            s->setRange(-32767, 32767);
            s->setPrefix(s == &x ? "X  " : "Y  ");
            coords->addWidget(s);
        }
        grid->addLayout(coords, inlineEditor?4:3, 3);
        grid->addWidget(&primary, inlineEditor?3:4, 1);
        grid->addWidget(&error, 5, 0, 1, 4);
        error.setWordWrap(true);
        error.hide();
        grid->setColumnStretch(1, 1);
        grid->setColumnStretch(3, 1);
        connect(&preset, &QComboBox::currentIndexChanged, [this](int i) {
            bool custom = i == preset.count()-1;
            Motion::fold(&w, custom);
            Motion::fold(&h, custom);
            if (!custom && i >= 0) {
                auto dims = preset.currentText().split(" × ");
                w.setValue(dims.first().toInt());
                h.setValue(dims.last().toInt());
            }
            refresh();
        });
        connect(&place, &QComboBox::currentIndexChanged, [this](int i) {
            Motion::fold(&x, i);
            Motion::fold(&y, i);
            refresh();
        });
        for (auto s : {&w, &h, &x, &y})
            connect(s, &QSpinBox::valueChanged, [this] { refresh(); });
        for (auto s : {&scale, &rotation, &rate})
            connect(s, &QComboBox::currentTextChanged, [this] { refresh(); });
        connect(&name, &QLineEdit::textChanged, [this] { refresh(); });
        connect(&primary, &QCheckBox::toggled, [this] { refresh(); });
        load(defaults());
    }
    Obj value() {
        Obj c{{"name", name.text()},
              {"width", w.value()},
              {"height", h.value()},
              {"refresh", rate.currentText().toDouble()},
              {"rotation", rotations.value(rotation.currentIndex())},
              {"scale", 1 + scale.currentIndex() * .25},
              {"primary", primary.isChecked()}};
        if (place.currentIndex()) {
            c["x"] = x.value();
            c["y"] = y.value();
        }
        return c;
    }
    void refresh() {
        if (loading)
            return;
        try {
            validate(value());
            error.clear();
            Motion::fold(&error, false);
        } catch (QString e) {
            error.setText(e);
            Motion::fold(&error, true);
        }
        if (changed)
            changed();
    }
    void load(Obj c) {
        loading = true;
        name.setText(c["name"].toString());
        int i = preset.findText(QString("%1 × %2").arg(c["width"].toInt()).arg(c["height"].toInt()));
        preset.setCurrentIndex(i < 0 ? preset.count() - 1 : i);
        w.setValue(c["width"].toInt());
        h.setValue(c["height"].toInt());
        Motion::fold(&w, i < 0);
        Motion::fold(&h, i < 0);
        rate.setCurrentText(QString::number(c["refresh"].toDouble()));
        rotation.setCurrentIndex(rotations.indexOf(c["rotation"].toString()));
        scale.setCurrentIndex(qRound((c["scale"].toDouble() - 1) * 4));
        place.setCurrentIndex(c.contains("x"));
        x.setValue(c["x"].toInt());
        y.setValue(c["y"].toInt());
        Motion::fold(&x, place.currentIndex());
        Motion::fold(&y, place.currentIndex());
        primary.setChecked(c["primary"].toBool());
        loading = false;
        refresh();
    }
};
