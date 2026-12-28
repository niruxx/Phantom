#pragma once
#include "model.h"
#include "widgets.h"

// Builds copyable hooks only. Sunshine configuration stays under user control.
class StreamSetup : public QWidget {
    QLineEdit name;
    QComboBox mode;
    QCheckBox primary{"Make the virtual display primary"};
    QCheckBox rounding{"Allow KWin to round by up to 0.25 Hz"};
    QLabel *description, *notice, *active;
    QLineEdit start, stop, output;
    QList<QToolButton *> copy;
    Obj profiles;
    QStringList inUse;
    QSettings settings;

    void command(QGridLayout *g, int row, QString text, QLineEdit &line) {
        auto l = new QLabel(text);
        l->setBuddy(&line);
        line.setReadOnly(true);
        line.setFont(QFontDatabase::systemFont(QFontDatabase::FixedFont));
        line.setAccessibleName(text);
        auto button = Ui::tool("edit-copy", "Copy " + text);
        connect(button, &QToolButton::clicked, this, [&line,button] {
            QApplication::clipboard()->setText(line.text());
            line.selectAll();
            QToolTip::showText(button->mapToGlobal(QPoint(0, button->height())), "Copied", button);
        });
        copy << button;
        g->addWidget(l,row,0);
        g->addWidget(&line,row,1);
        g->addWidget(button,row,2);
    }
    void updateCommands() {
        auto n = name.text().trimmed();
        bool fixed = mode.currentIndex()>0;
        Motion::fold(&primary, !fixed);
        Motion::fold(&rounding, !fixed);
        auto profile = mode.currentText();
        auto c = profiles.value(profile).toObject();
        Motion::setText(description, fixed ? modeText(c) + QString("    ·    %1% scale    ·    %2").arg(c["scale"].toDouble()*100).arg(c["primary"].toBool()?"Primary":"Secondary")
                                   : "Use the resolution and frame rate requested by Moonlight. Only SDR is supported.");
        auto set = [](QLineEdit &line, QString value) {
            line.setText(value);
            line.setCursorPosition(0);
            line.setToolTip(value);
        };
        // Only generate plain arguments, including for profiles imported via CLI.
        auto quote = [](QString arg) {
            check(QRegularExpression("^[A-Za-z0-9_./][A-Za-z0-9 _./-]*\\z").match(arg).hasMatch(),
                  "For Sunshine commands, use letters, digits, spaces, underscores, dots or hyphens.");
            return arg.contains(' ') ? "\"" + arg + "\"" : arg;
        };
        auto report = [this](const QString &text) {
            if (!text.isEmpty())
                Motion::setText(notice, text);
            Motion::fold(notice, !text.isEmpty());
        };
        try {
            auto config = defaults();config["name"]=n;validate(config);
            const auto exe = quote(QCoreApplication::applicationFilePath());
            auto option = fixed ? " --profile " + quote(profile) : QString();
            if(!fixed && primary.isChecked())option += " --primary";
            if(!fixed && rounding.isChecked())option += " --allow-rounded-hz";
            set(start,exe + " stream start " + quote(n) + option);
            set(stop,exe + " stream stop " + quote(n));
            set(output,connector(n));
            for(auto b:copy)b->setEnabled(true);
            report(inUse.contains(n) ? "This name is in use. Choose a different name or remove the existing display before launch." : QString());
            settings.setValue("stream/name",n);
        } catch(const QString &error) {
            for(auto l:{&start,&stop,&output})l->clear();
            for(auto b:copy)b->setEnabled(false);
            report(error);
        }
    }
  public:
    StreamSetup() {
        auto v = Ui::page(this);
        Ui::heading(v,"Sunshine setup");
        v->addWidget(Ui::rule());
        auto form = new QFormLayout;
        form->setFieldGrowthPolicy(QFormLayout::AllNonFixedFieldsGrow);
        form->setRowWrapPolicy(QFormLayout::DontWrapRows);
        name.setText(settings.value("stream/name","Moonlight").toString());
        name.setMaxLength(48);
        mode.addItem("Match Moonlight");
        primary.setChecked(settings.value("stream/primary", false).toBool());
        rounding.setChecked(settings.value("stream/rounded", false).toBool());
        form->addRow("Display &name", &name);
        form->addRow("Display &mode", &mode);
        description=Ui::note({});
        form->addRow("",description);
        form->addRow("",&primary);
        form->addRow("",&rounding);
        v->addLayout(form);
        v->addWidget(Ui::rule());
        v->addWidget(Ui::title("Application preparation commands",1));
        v->addWidget(Ui::note("In Sunshine, open Applications and edit an app. Paste Do and Undo into a preparation command pair. Use the connector to identify the capture target."));
        auto grid = new QGridLayout;
        command(grid,0,"Do",start);
        command(grid,1,"Undo",stop);
        command(grid,2,"Connector",output);
        v->addLayout(grid);
        notice=Ui::note({});
        v->addWidget(notice);
        v->addStretch();
        v->addWidget(Ui::rule());
        active=Ui::note({});
        v->addWidget(active);
        connect(&name,&QLineEdit::textChanged,this,[this]{updateCommands();});
        connect(&mode,&QComboBox::currentIndexChanged,this,[this]{updateCommands();});
        for(auto box:{&primary,&rounding})
            connect(box,&QCheckBox::toggled,this,[this]{
                settings.setValue("stream/primary",primary.isChecked());
                settings.setValue("stream/rounded",rounding.isChecked());
                updateCommands();
            });
        updateCommands();
    }
    void load(const Obj &state) {
        profiles = state.value("profiles").toObject();
        const auto chosen = mode.currentIndex()>0 ? mode.currentText() : QString();
        QSignalBlocker block(mode);
        mode.clear();
        mode.addItem("Match Moonlight");
        for(auto profile:profiles.keys())mode.addItem(QIcon::fromTheme("document-properties"),profile);
        if(profiles.contains(chosen))mode.setCurrentIndex(profiles.keys().indexOf(chosen)+1);
        inUse.clear();
        for(auto value:state.value("managed").toArray())inUse.append(value.toObject()["name"].toString());
        QStringList sessions;
        for(auto value:state.value("outputs").toArray()) {
            auto o=value.toObject();
            if(o["sunshine"].toBool()) sessions<<o["managed"].toString()+"    "+modeText(o);
        }
        Motion::setText(active, sessions.isEmpty()?"No active Sunshine displays. Each app needs a unique display name.":
                        "Sunshine displays    ·    " + sessions.join("    /    "));
        updateCommands();
    }
};
