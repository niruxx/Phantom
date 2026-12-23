#include "canvas.h"
#include "editor.h"
class Window : public QMainWindow {
    QTabWidget tabs;
    QWidget displays, profiles, diagnostics;
    Canvas canvas;
    QListWidget list, library;
    Editor editor;
    QLabel summary, message, detail;
    QPlainTextEdit report;
    QSystemTrayIcon tray;
    QMenu menu;
    QAction *trayOption;
    QPushButton *apply, *remove, *toggle, *reset, *add;
    Obj state, current, measurement;
    QMap<QString, Obj> items;
    bool busy = false, dirty = false;
    QTimer refresh;
    bool loaded = false;
    QString wanted;
    Obj measurementWithoutSamples() {
        auto m = measurement;
        m.remove("intervalsMs");
        return m;
    }
    void run(QStringList args) {
        if (busy)
            return;
        refresh.stop();
        busy = true;
        tabs.setDisabled(true);
        message.setText("Contacting KWin…");
        auto p = new QProcess(this);
        connect(p, &QProcess::errorOccurred, this, [this, p](QProcess::ProcessError e) {
            if (e == QProcess::FailedToStart) {
                busy = false;
                tabs.setEnabled(true);
                message.setText(p->errorString());
                p->deleteLater();
            }
        });
        connect(p, &QProcess::finished, this, [this, p, args] {
            auto result = parse(p->readAllStandardOutput());
            p->deleteLater();
            busy = false;
            tabs.setEnabled(true);
            message.clear();
            if (!result["ok"].toBool()) {
                wanted.clear();
                refresh.stop();
                message.setText(result["error"].toString("Service unavailable."));
                return;
            }
            if (args.first() == "measure") {
                measurement = result;
                report.appendPlainText(
                    QString("\n%1   •   %2 Hz presented   /   %3 Hz configured\nMedian %4 ms    P95 / "
                            "P99 deviation %5 / %6 ms\nEstimated missed intervals %7    Discarded %8")
                        .arg(result["output"].toString())
                        .arg(result["presentedHz"].toDouble(), 0, 'f', 3)
                        .arg(result["configuredHz"].toDouble())
                        .arg(result["medianMs"].toDouble(), 0, 'f', 3)
                        .arg(result["p95DeviationMs"].toDouble(), 0, 'f', 3)
                        .arg(result["p99DeviationMs"].toDouble(), 0, 'f', 3)
                        .arg(result["estimatedMissedIntervals"].toInt())
                        .arg(result["discarded"].toInt()));
                return;
            }
            if (args.first() == "status") {
                state = result;
                populate();
                return;
            }
            if (args.contains("--preview")) {
                QMessageBox box(QMessageBox::Question, "Display preview", "",
                                QMessageBox::Yes | QMessageBox::Cancel, this);
                box.button(QMessageBox::Yes)->setText("Keep changes");
                box.button(QMessageBox::Cancel)->setText("Revert");
                int remaining = 18;
                QTimer timer;
                auto tick = [&] {
                    box.setText(QString("Keep this layout? Reverting in %1 seconds.").arg(remaining--));
                    if (remaining < 0)
                        box.reject();
                };
                connect(&timer, &QTimer::timeout, &box, tick);
                tick();
                timer.start(1000);
                run({box.exec() == QMessageBox::Yes ? "confirm" : "revert"});
                return;
            }
            run({"status"});
        });
        args << "--json";
        p->start(QCoreApplication::applicationFilePath(), args);
    }
    void populate() {
        loaded = true;
        auto prev = wanted.isEmpty() ? canvas.selected : wanted;
        wanted.clear();
        items.clear();
        canvas.rows.clear();
        QSignalBlocker block(list);
        list.clear();
        auto heading = [&](QString s) {
            auto l = new QListWidgetItem(s, &list);
            l->setFlags(Qt::ItemIsEnabled);
            auto f = font();
            f.setBold(true);
            l->setFont(f);
        };
        auto row = [&](Obj o, QString label) {
            auto id = o["name"].toString();
            items[id] = o;
            auto l = new QListWidgetItem(QIcon::fromTheme("video-display"), label, &list);
            l->setData(Qt::UserRole, id);
            if (o["enabled"].toBool())
                canvas.rows << o;
            if (id == prev)
                list.setCurrentItem(l);
        };
        heading("Connected");
        for (auto v : state["outputs"].toArray()) {
            auto o = v.toObject();
            if (!o["name"].toString().startsWith("Virtual-") && !o.value("managed").isString())
                row(o, o["name"].toString());
        }
        heading("Virtual");
        for (auto v : state["outputs"].toArray()) {
            auto o = v.toObject();
            if (o["name"].toString().startsWith("Virtual-") || o.value("managed").isString())
                row(o, o.value("managed").toString(o["name"].toString()));
        }
        for (auto v : state["managed"].toArray()) {
            auto o = v.toObject();
            if (!o["active"].toBool()) {
                auto n = o["name"].toString();
                o["managed"] = n;
                o["name"] = connector(n);
                row(o, n + " (off)");
            }
        }
        if (!list.currentItem())
            for (int i = 0; i < list.count(); i++) {
                auto id = list.item(i)->data(Qt::UserRole).toString();
                if (items.value(id).value("managed").isString()) {
                    list.setCurrentRow(i);
                    break;
                }
            }
        if (!list.currentItem())
            for (int i = 0; i < list.count(); i++)
                if (list.item(i)->data(Qt::UserRole).isValid()) {
                    list.setCurrentRow(i);
                    break;
                }
        select(list.currentItem() ? list.currentItem()->data(Qt::UserRole).toString() : QString());
        library.clear();
        library.addItems(state["profiles"].toObject().keys());
        library.setCurrentRow(0);
        if (library.count() == 0)
            detail.setText("Save a display configuration to reuse it here.");
        report.setPlainText(state["backend"].toString() + "\n\n");
        for (auto v : state["outputs"].toArray()) {
            auto o = v.toObject();
            report.appendPlainText(
                o["name"].toString() + "   " + modeText(o) + " configured   " +
                (o.contains("node") ? "PipeWire node " + QString::number(o["node"].toInt()) : "") +
                "\n");
        }
        if (!measurement.isEmpty())
            report.appendPlainText("Last presentation test\n" + compact(measurementWithoutSamples()) +
                                   "\n");
        report.appendPlainText(
            "Capture, GPU acceleration, HDR, encoding and network latency are unverified.");
        message.setText(state["warning"].toString());
        menu.clear();
        menu.addAction("Open Phantom", [this] {
            showNormal();
            raise();
            activateWindow();
        });
        menu.addAction("Add display…", [this] { dialog(); });
        for (auto n : state["profiles"].toObject().keys())
            menu.addAction("Activate " + n, [this, n] { run({"profile", "activate", n}); });
        menu.addAction("Disable managed displays", [this] { run({"disable-all"}); });
        menu.addAction("Restore desktop", [this] { run({"restore"}); });
        menu.addSeparator();
        menu.addAction("Quit manager (keep outputs)", [] { qApp->quit(); });
    }
    void select(QString id) {
        for (auto &o : canvas.rows)
            o = items.value(o["name"].toString());
        canvas.selected = id;
        canvas.update();
        for (int i = 0; i < list.count(); i++)
            if (list.item(i)->data(Qt::UserRole) == id) {
                QSignalBlocker b(list);
                list.setCurrentRow(i);
            }
        current = items.value(id);
        bool own = current.value("managed").isString(), live = current["enabled"].toBool();
        summary.setText(id.isEmpty() ? "No output selected"
                                     : QString("%1    ·    %2    ·    %3%    ·    X %4   Y %5")
                                           .arg(id, modeText(current))
                                           .arg(current["scale"].toDouble() * 100)
                                           .arg(current["x"].toInt())
                                           .arg(current["y"].toInt()));
        editor.setVisible(own && live);
        toggle->setVisible(own);
        toggle->setText(live ? "Disable" : "Enable");
        remove->setVisible(own);
        for (auto b : {apply, reset})
            b->setVisible(own && live);
        if (own && live) {
            auto c = current;
            c["name"] = c["managed"];
            editor.load(c);
        }
        dirty = false;
        apply->setEnabled(false);
        reset->setEnabled(false);
    }
    void dialog(QString profile = {}, bool save = false, bool copy = false) {
        QDialog d(this);
        d.setWindowTitle(save ? "Display profile" : "Add virtual display");
        auto layout = new QVBoxLayout(&d);
        QComboBox choices;
        choices.addItem("New configuration");
        choices.addItems(state["profiles"].toObject().keys());
        QLineEdit title;
        title.setPlaceholderText("Profile name");
        title.setText(copy ? profile + " copy" : profile);
        Editor form;
        layout->addWidget(save ? static_cast<QWidget *>(&title) : &choices);
        layout->addWidget(&form);
        auto load = [&] {
            form.load(state["profiles"].toObject().value(choices.currentText()).toObject(defaults()));
        };
        connect(&choices, &QComboBox::currentIndexChanged, &d, load);
        if (!profile.isEmpty())
            choices.setCurrentText(profile);
        else if (save && editor.isVisible())
            form.load(editor.value());
        if (save && !copy && !profile.isEmpty())
            title.setReadOnly(true);
        auto info = new QLabel("KWin starts at 60 Hz. Custom modes require exact readback.");
        layout->addWidget(info);
        QDialogButtonBox buttons(QDialogButtonBox::Cancel);
        auto ok = buttons.addButton(save ? "Save profile" : "Create", QDialogButtonBox::AcceptRole);
        layout->addWidget(&buttons);
        connect(&buttons, &QDialogButtonBox::accepted, &d, &QDialog::accept);
        connect(&buttons, &QDialogButtonBox::rejected, &d, &QDialog::reject);
        form.changed = [&] {
            bool duplicate = save && (profile.isEmpty() || copy) &&
                             state["profiles"].toObject().contains(title.text().trimmed());
            ok->setEnabled(form.error.text().isEmpty() && (!save || !title.text().trimmed().isEmpty()) &&
                           !duplicate);
            info->setText(duplicate ? "Profile already exists."
                                    : "KWin starts at 60 Hz. Custom modes require exact readback.");
        };
        connect(&title, &QLineEdit::textChanged, &d, form.changed);
        form.refresh();
        d.resize(610, d.sizeHint().height());
        if (d.exec() != QDialog::Accepted)
            return;
        if (save)
            run({"profile", "save", title.text().trimmed(), compact(form.value())});
        else {
            wanted = connector(form.name.text());
            run({"create", compact(form.value()), "--preview"});
        }
    }
    void changeEvent(QEvent *event) override {
        QMainWindow::changeEvent(event);
        if (event->type() == QEvent::ActivationChange && isActiveWindow() && loaded && !busy && !dirty &&
            message.text().isEmpty())
            refresh.start();
    }
    void closeEvent(QCloseEvent *e) override {
        if (tray.isVisible()) {
            hide();
            e->ignore();
        }
    }

  public:
    Window() {
        setWindowTitle("Phantom");
        resize(950, 650);
        setMinimumSize(730, 560);
        setWindowIcon(QIcon::fromTheme("phantom", QIcon(":/phantom.svg")));
        auto root = new QWidget;
        setCentralWidget(root);
        auto layout = new QVBoxLayout(root);
        layout->addWidget(&tabs);
        layout->addWidget(&message);
        message.setWordWrap(true);
        message.setTextFormat(Qt::PlainText);
        tabs.addTab(&displays, "&Displays");
        tabs.addTab(&profiles, "&Profiles");
        tabs.addTab(&diagnostics, "D&iagnostics");
        auto more = new QToolButton;
        more->setIcon(QIcon::fromTheme("application-menu"));
        more->setText("Menu  ");
        more->setPopupMode(QToolButton::InstantPopup);
        auto options = new QMenu(more);
        more->setMenu(options);
        tabs.setCornerWidget(more);
        options->addAction("Refresh", QKeySequence::Refresh, [this] { run({"status"}); });
        options->addAction("Restore desktop", [this] { run({"restore"}); });
        trayOption = options->addAction("Close to system tray");
        trayOption->setCheckable(true);
        trayOption->setEnabled(QSystemTrayIcon::isSystemTrayAvailable());
        tray.setIcon(windowIcon());
        tray.setToolTip("Phantom");
        tray.setContextMenu(&menu);
        connect(&tray, &QSystemTrayIcon::activated, [this](auto reason) {
            if (reason == QSystemTrayIcon::Trigger)
                showNormal();
        });
        connect(trayOption, &QAction::toggled, [this](bool on) {
            tray.setVisible(on);
            QSettings().setValue("tray", on);
        });
        trayOption->setChecked(trayOption->isEnabled() && QSettings().value("tray").toBool());
        options->addAction("Quit manager (keep outputs)", QKeySequence::Quit, [] { qApp->quit(); });
        auto v = new QVBoxLayout(&displays);
        auto top = new QHBoxLayout;
        v->addLayout(top, 1);
        top->addWidget(&list);
        top->addWidget(&canvas, 1);
        list.setFixedWidth(184);
        list.setSpacing(3);
        auto button = [this](QBoxLayout *l, QString label, auto action) {
            auto b = new QPushButton(label);
            l->addWidget(b);
            connect(b, &QPushButton::clicked, this, action);
            return b;
        };
        auto bar = new QHBoxLayout;
        v->addLayout(bar);
        add = button(bar, "Add display…", [this] { dialog(); });
        add->setIcon(QIcon::fromTheme("list-add"));
        bar->addStretch();
        button(bar, "Identify", [this] {
            for (auto screen : QGuiApplication::screens()) {
                auto l = new QLabel(screen->name(), nullptr, Qt::FramelessWindowHint);
                l->setScreen(screen);
                l->setMargin(25);
                l->setAlignment(Qt::AlignCenter);
                l->showFullScreen();
                QTimer::singleShot(2500, l, &QObject::deleteLater);
            }
        });
        v->addWidget(&summary);
        v->addWidget(&editor);
        editor.name.setReadOnly(true);
        editor.name.setToolTip("Connector names are fixed for the lifetime of a stream.");
        auto bottom = new QHBoxLayout;
        v->addLayout(bottom);
        remove = button(bottom, "Remove", [this] { run({"remove", current["managed"].toString()}); });
        toggle = button(bottom, "", [this] {
            run({current["enabled"].toBool() ? "disable" : "enable", current["managed"].toString()});
        });
        button(bottom, "Save profile…", [this] { dialog({}, true); });
        bottom->addStretch();
        reset = button(bottom, "Revert", [this] { select(canvas.selected); });
        apply =
            button(bottom, "Apply", [this] { run({"update", compact(editor.value()), "--preview"}); });
        apply->setDefault(true);
        connect(&list, &QListWidget::currentItemChanged, [this](auto l) {
            if (l && l->data(Qt::UserRole).isValid())
                select(l->data(Qt::UserRole).toString());
        });
        canvas.select = [this](QString id) { select(id); };
        canvas.moveDisplay = [this](QPoint p) {
            editor.place.setCurrentIndex(1);
            editor.x.setValue(p.x());
            editor.y.setValue(p.y());
        };
        editor.changed = [this] {
            dirty = true;
            apply->setEnabled(editor.error.text().isEmpty());
            reset->setEnabled(true);
            if (apply->isEnabled())
                for (auto &o : canvas.rows)
                    if (o["name"] == canvas.selected) {
                        auto c = editor.value();
                        for (auto k : c.keys())
                            if (k != "name")
                                o[k] = c[k];
                    }
            canvas.update();
        };
        auto lib = new QVBoxLayout(&profiles);
        lib->addWidget(&library);
        lib->addWidget(&detail);
        auto actions = new QHBoxLayout;
        lib->addLayout(actions);
        auto profile = [this] {
            return library.currentItem() ? library.currentItem()->text() : QString();
        };
        button(actions, "New…", [this] { dialog({}, true); });
        auto edit = button(actions, "Edit…", [=, this] { dialog(profile(), true); });
        auto dup = button(actions, "Duplicate…", [=, this] { dialog(profile(), true, true); });
        auto del = button(actions, "Delete", [=, this] {
            if (QMessageBox::question(this, "Profiles", "Delete this profile?") == QMessageBox::Yes)
                run({"profile", "delete", profile()});
        });
        actions->addStretch();
        auto activate = button(actions, "Activate",
                               [=, this] { run({"profile", "activate", profile(), "--preview"}); });
        connect(&library, &QListWidget::currentTextChanged, [=, this](QString n) {
            for (auto b : {edit, dup, del, activate})
                b->setEnabled(!n.isEmpty());
            detail.setText(modeText(state["profiles"].toObject()[n].toObject()));
        });
        for (auto b : {edit, dup, del, activate})
            b->setEnabled(false);
        auto diag = new QVBoxLayout(&diagnostics);
        report.setReadOnly(true);
        diag->addWidget(&report);
        auto tools = new QHBoxLayout;
        diag->addLayout(tools);
        button(tools, "Refresh", [this] { run({"status"}); });
        button(tools, "Measure selected output…", [this] {
            if (!current["enabled"].toBool()) {
                message.setText("Select an active output under Displays.");
                return;
            }
            if (QMessageBox::question(this, "Presentation feedback",
                                      "Show a fullscreen test for 4.5 seconds on " + canvas.selected +
                                          "?") == QMessageBox::Yes)
                run({"measure", canvas.selected});
        });
        tools->addStretch();
        button(tools, "Export JSON…", [this] {
            auto path = QFileDialog::getSaveFileName(this, "Diagnostics", "phantom.json");
            if (path.isEmpty())
                return;
            auto data = state;
            data["presentation"] = measurement;
            QSaveFile f(path);
            if (!f.open(QIODevice::WriteOnly) || f.write(QJsonDocument(data).toJson()) < 0 ||
                !f.commit())
                message.setText(f.errorString());
        });
        refresh.setSingleShot(true);
        refresh.setInterval(500);
        connect(&refresh, &QTimer::timeout, [this] {
            if (!busy && !dirty && !QApplication::activeModalWidget())
                run({"status"});
        });
        connect(qApp, &QGuiApplication::screenAdded, this, [this] { refresh.start(); });
        connect(qApp, &QGuiApplication::screenRemoved, this, [this] { refresh.start(); });
        run({"status"});
    }
};
int gui(int argc, char **argv) {
    QApplication app(argc, argv);
    app.setOrganizationName("Phantom");
    app.setApplicationName("Phantom");
    app.setDesktopFileName("org.phantom.Displays");
    Window w;
    w.show();
    return app.exec();
}
