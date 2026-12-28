#include "canvas.h"
#include "editor.h"
#include "streamsetup.h"
class Window : public Ui::BlendedWindow {
    QWidget *rail = nullptr;
    QStackedWidget tabs;
    Motion::List navigation;
    Ui::GlyphButton *spinner = nullptr;
    bool opened = false;
    StreamSetup streaming;
    QLabel *selection, *readOnlyInfo;
    QToolButton *copyName;
    QPushButton *saveDisplay;
    // Pages must precede the member widgets they parent, so those are destroyed first.
    QWidget displays, profiles, diagnostics;
    QComboBox testOutput;
    Canvas canvas;
    Motion::List list, library;
    Editor editor{true};
    QLabel summary, detail;
    Motion::Status message;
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
    void showMeasurement() {
        const auto &result=measurement;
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
    }
    void run(QStringList args) {
        if (busy)
            return;
        refresh.stop();
        busy = true;
        tabs.setDisabled(true);
        spinner->setBusy(true);
        message.clear();
        // Most requests finish at once. Only slow ones need words.
        QTimer::singleShot(600, this, [this] {
            if (busy && message.text().isEmpty())
                message.setText("Contacting KWin…");
        });
        auto p = new QProcess(this);
        connect(p, &QProcess::errorOccurred, this, [this, p](QProcess::ProcessError e) {
            if (e == QProcess::FailedToStart) {
                busy = false;
                spinner->setBusy(false);
                tabs.setEnabled(true);
                message.setText(p->errorString());
                p->deleteLater();
            }
        });
        connect(p, &QProcess::finished, this, [this, p, args] {
            auto result = parse(p->readAllStandardOutput());
            p->deleteLater();
            busy = false;
            spinner->setBusy(false);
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
                showMeasurement();
                Motion::appear(&report);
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
                // The bar drains over the same 19 seconds as the countdown.
                QProgressBar left;
                left.setTextVisible(false);
                left.setRange(0, 19000);
                left.setValue(19000);
                if (auto grid = qobject_cast<QGridLayout *>(box.layout()))
                    grid->addWidget(&left, grid->rowCount(), 0, 1, grid->columnCount());
                QPropertyAnimation drain(&left, "value");
                drain.setDuration(19000);
                drain.setStartValue(19000);
                drain.setEndValue(0);
                drain.start();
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
        streaming.load(state);
        auto prev = wanted.isEmpty() ? canvas.selected : wanted;
        wanted.clear();
        items.clear();
        canvas.rows.clear();
        QSignalBlocker block(list);
        list.clear();
        auto heading = [&](QString s) {
            auto l = new QListWidgetItem(s, &list);
            l->setSizeHint({0, 34});
            l->setFlags(Qt::ItemIsEnabled);
            auto f = font();
            f.setBold(true);
            l->setFont(f);
        };
        auto row = [&](Obj o, QString label) {
            auto id = o["name"].toString();
            items[id] = o;
            auto icon = o["sunshine"].toBool() ? "network-connect" : o["enabled"].toBool() ? "video-display" : "video-display-off";
            auto l = new QListWidgetItem(QIcon::fromTheme(icon), label, &list);
            l->setSizeHint({0, 32});
            l->setToolTip(id + "    " + modeText(o));
            l->setData(Qt::UserRole, id);
            if (o["enabled"].toBool())
                canvas.rows << o;
            if (id == prev)
                list.setCurrentItem(l);
        };
        bool connected=false;
        for (auto v : state["outputs"].toArray()) {
            auto o = v.toObject();
            if (!o["name"].toString().startsWith("Virtual-") && !o.value("managed").isString())
                {
                    if (!connected) heading("Connected");
                    connected=true;
                    row(o, o["name"].toString());
                }
        }
        bool anyVirtual=false;
        for (auto v : state["outputs"].toArray()) {
            auto o = v.toObject();
            if (o["name"].toString().startsWith("Virtual-") || o.value("managed").isString())
                {
                    if(!anyVirtual) heading("Virtual displays");
                    anyVirtual=true;
                    row(o, o.value("managed").toString(o["name"].toString()));
                }
        }
        for (auto v : state["managed"].toArray()) {
            auto o = v.toObject();
            if (!o["active"].toBool()) {
                if(!anyVirtual) heading("Virtual displays");
                anyVirtual=true;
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
        auto previousProfile=library.currentItem()?library.currentItem()->text():QString();
        library.clear();
        for(auto profile:state["profiles"].toObject().keys()){
            auto item=new QListWidgetItem(QIcon::fromTheme("video-display"),profile,&library);
            item->setSizeHint({0,38});
            if(profile==previousProfile)library.setCurrentItem(item);
        }
        if(!library.currentItem()) library.setCurrentRow(0);
        library.setVisible(library.count()>0);
        if (library.count() == 0)
            detail.setText("Save a display configuration to reuse it here.");
        auto previousTest=testOutput.currentData().toString();
        testOutput.clear();
        report.setPlainText(state["backend"].toString() + "\n");
        for (auto v : state["outputs"].toArray()) {
            auto o = v.toObject();
            auto id = o["name"].toString();
            if(o["enabled"].toBool())testOutput.addItem(o.value("managed").toString(id),id);
            report.appendPlainText(id + (o["sunshine"].toBool() ? "    ·    Sunshine":"") +
                "\n" + modeText(o) + " configured" +
                (o.contains("node") ? "    ·    PipeWire node " + QString::number(o["node"].toInt()) : "") +
                (o.contains("requestedHz") ? "    ·    " + QString::number(o["requestedHz"].toDouble()) + " Hz requested" : "") + "\n");
        }
        testOutput.setCurrentIndex(qMax(0,testOutput.findData(previousTest.isEmpty()?canvas.selected:previousTest)));
        report.appendPlainText(
            "Capture, GPU acceleration, HDR, encoding and network latency are unverified.");
        if(!measurement.isEmpty()) showMeasurement();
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
        bool stream=current["sunshine"].toBool();
        auto friendly=current.value("managed").toString(id);
        Motion::setText(selection, id.isEmpty()?"No display selected":friendly);
        selection->setToolTip(id);
        Motion::setText(&summary, id.isEmpty()?QString():QString("%1    ·    %2% scale    ·    X %3   Y %4")
            .arg(modeText(current)).arg(current["scale"].toDouble()*100).arg(current["x"].toInt()).arg(current["y"].toInt()));
        Motion::reveal(copyName, !id.isEmpty());
        copyName->setToolTip("Copy connector name    " + id);
        auto canEdit=own&&live&&!stream;
        Motion::fold(&editor, canEdit);
        Motion::fold(readOnlyInfo, !canEdit);
        if (!canEdit) Motion::setText(readOnlyInfo, id.isEmpty()?"Add a virtual display to begin.":
            stream ? "Sunshine owns this display. The undo command releases it when the application ends.":
            !own ? "Managed outside Phantom. Use Plasma Display Configuration to change this output." :
            "Display disabled. Enable it to edit the layout.");
        Motion::reveal(toggle, own&&!stream);
        toggle->setText(live ? "Disable" : "Enable");
        Motion::reveal(remove, own);
        remove->setText(stream?"End display…":"Remove");
        Motion::reveal(saveDisplay, !id.isEmpty() && current["width"].toInt()>0);
        for (auto b : {apply, reset}) Motion::reveal(b, canEdit);
        if (canEdit) {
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
        else if (save && sender()==saveDisplay) {
            if(Motion::shown(&editor)) form.load(editor.value());
            else {
                auto c = defaults();
                for (auto k : {"width","height","scale","rotation","refresh"})
                    if(current.contains(k))c[k]=current[k];
                c["name"]=current.value("managed").toString("Moonlight");
                form.load(c);
            }
        }
        if (save && !copy && !profile.isEmpty())
            title.setReadOnly(true);
        auto info = new QLabel("KWin starts at 60 Hz. KWin may round custom rates by up to 0.25 Hz.");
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
                                    : "KWin starts at 60 Hz. KWin may round custom rates by up to 0.25 Hz.");
        };
        connect(&title, &QLineEdit::textChanged, &d, form.changed);
        form.refresh();
        d.resize(610, d.sizeHint().height());
        QTimer::singleShot(0, &d, [&] {
            Motion::appear(save ? static_cast<QWidget *>(&title) : &choices, 8, Motion::normal);
            Motion::appear(&form, 14, Motion::slow);
        });
        if (d.exec() != QDialog::Accepted)
            return;
        if (save)
            run({"profile", "save", title.text().trimmed(), compact(form.value())});
        else {
            wanted = connector(form.name.text());
            run({"create", compact(form.value()), "--preview"});
        }
    }
    bool isTitleBar(QPoint p) const override {
        return p.y() < (p.x() < rail->width() ? navigation.mapTo(this, QPoint()).y()
                                             : Ui::pageTop + Ui::controlSize + 8);
    }
    void tintSidebar() {
        auto colors = palette();
        for (auto role : {QPalette::Window, QPalette::Base})
            colors.setColor(role, Ui::sidebarColor(palette()));
        rail->setPalette(colors);
    }
    void changeEvent(QEvent *event) override {
        BlendedWindow::changeEvent(event);
        if (event->type() == QEvent::PaletteChange && rail)
            tintSidebar();
        if (event->type() == QEvent::ActivationChange && isActiveWindow() && loaded && !busy && !dirty &&
            message.text().isEmpty())
            refresh.start();
    }
    void showEvent(QShowEvent *event) override {
        BlendedWindow::showEvent(event);
        if (std::exchange(opened, true))
            return;
        QTimer::singleShot(0, this, [this] { Motion::appear(tabs.currentWidget(), 10, Motion::slow); });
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
        resize(1000,690);
        setMinimumSize(850,570);
        setWindowIcon(QIcon::fromTheme("phantom", QIcon(":/phantom.svg")));
        auto root=new Ui::Surface;
        setCentralWidget(root);
        auto outer=new QHBoxLayout(root);
        outer->setContentsMargins(0,0,0,0);
        outer->setSpacing(0);
        rail=new QWidget;
        root->rail=rail;
        tintSidebar();
        rail->setFixedWidth(256);
        auto side=new QVBoxLayout(rail);
        side->setContentsMargins(9,(Ui::windowButtons().left.isEmpty()?0:36)+16,9,9);
        side->setSpacing(8);
        auto brand=new QHBoxLayout;
        brand->setContentsMargins(9,0,5,8);
        brand->setSpacing(4);
        auto logo=new QLabel;
        logo->setPixmap(windowIcon().pixmap(QSize(32,32),devicePixelRatioF()));
        brand->addWidget(logo);
        brand->addSpacing(8);
        auto wordmark=Ui::title("Phantom");
        auto wordmarkFont=wordmark->font();
        wordmarkFont.setPixelSize(19);
        wordmark->setFont(wordmarkFont);
        brand->addWidget(wordmark);
        brand->addStretch();
        auto retry=new Ui::GlyphButton("refresh","Refresh outputs",Ui::controlSize);
        brand->addWidget(retry);
        spinner=retry;
        connect(retry,&QAbstractButton::clicked,this,[this]{run({"status"});});
        auto more=new Ui::GlyphButton("menu","Menu",Ui::controlSize);
        brand->addWidget(more);
        auto options = new QMenu(more);
        connect(more,&QAbstractButton::clicked,this,[=]{options->popup(more->mapToGlobal(QPoint(0,more->height()+4)));});
        side->addLayout(brand);
        auto pages=new QVBoxLayout;
        pages->setContentsMargins(0,0,0,0);
        pages->setSpacing(0);
        pages->addWidget(&tabs);
        message.setWordWrap(true);
        message.setContentsMargins(16,4,16,10);
        message.setTextFormat(Qt::PlainText);
        message.setSizePolicy(QSizePolicy::Ignored,QSizePolicy::Preferred);
        pages->addWidget(&message);
        outer->addWidget(rail);
        outer->addLayout(pages,1);
        for(auto view:{&navigation,&list}){
            view->setFrameShape(QFrame::NoFrame);
            view->setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
            view->setTextElideMode(Qt::ElideRight);
            view->setIconSize(QSize(20,20));
            view->setSpacing(1);
        }
        navigation.setAccessibleName("Pages");
        list.setAccessibleName("Outputs");
        auto addPage=[this](QString title,QString icon,QWidget *widget){
            auto item=new QListWidgetItem(QIcon::fromTheme(icon),title,&navigation);
            item->setSizeHint({0,qMax(36,fontMetrics().height()+16)});
            tabs.addWidget(widget);
        };
        addPage("Displays","video-display",&displays);
        addPage("Streaming","network-connect",&streaming);
        addPage("Profiles","document-properties",&profiles);
        addPage("Diagnostics","utilities-system-monitor",&diagnostics);
        navigation.setFixedHeight((navigation.item(0)->sizeHint().height()+2)*navigation.count()+2);
        side->addWidget(&navigation);
        side->addWidget(Ui::rule());
        side->addWidget(&list,1);
        connect(&navigation,&QListWidget::currentRowChanged,&tabs,&QStackedWidget::setCurrentIndex);
        connect(&tabs,&QStackedWidget::currentChanged,this,[this]{ Motion::appear(tabs.currentWidget(),10,Motion::slow); });
        navigation.setCurrentRow(0);
        connect(&list,&QListWidget::itemClicked,this,[this](QListWidgetItem *item){
            if(item->data(Qt::UserRole).isValid())navigation.setCurrentRow(0);
        });
        for(int i=0;i<navigation.count();++i) {
            auto shortcut=new QShortcut(QKeySequence(QString("Ctrl+%1").arg(i+1)),this);
            connect(shortcut,&QShortcut::activated,this,[this,i]{ navigation.setCurrentRow(i); });
        }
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
        addActions(options->actions()); // Keeps the shortcuts active while the menu is closed.
        addWindowControls();
        navigation.setFocus();
        auto v = Ui::page(&displays);
        auto button = [this](QBoxLayout *l, QString label, auto action) {
            auto b = new QPushButton(label);
            l->addWidget(b);
            connect(b, &QPushButton::clicked, this, action);
            return b;
        };
        auto bar=Ui::heading(v,"Display layout");
        auto identify=Ui::tool("view-visible","Identify",true);
        bar->addWidget(identify);
        connect(identify,&QToolButton::clicked,this,[this] {
            for (auto screen : QGuiApplication::screens()) {
                auto l = new QLabel(screen->name(), nullptr, Qt::FramelessWindowHint);
                l->setScreen(screen);
                l->setMargin(25);
                l->setAlignment(Qt::AlignCenter);
                l->showFullScreen();
                QTimer::singleShot(2500, l, &QObject::deleteLater);
            }
        });
        add = button(bar, "Add display…", [this] { dialog(); });
        add->setIcon(QIcon::fromTheme("list-add"));
        v->addWidget(&canvas,1);
        auto selected=new QHBoxLayout;
        selection=Ui::title({},1);
        selection->setSizePolicy(QSizePolicy::Preferred,QSizePolicy::Preferred);
        selection->setMinimumWidth(0);
        selection->setWordWrap(true);
        copyName=Ui::tool("edit-copy","Copy connector name");
        connect(copyName,&QToolButton::clicked,this,[this]{
            QApplication::clipboard()->setText(canvas.selected);
            QToolTip::showText(copyName->mapToGlobal(QPoint(0,copyName->height())),"Connector copied", copyName);
        });
        selected->addWidget(selection);
        selected->addWidget(copyName);
        selected->addStretch();
        selected->addWidget(&summary);
        v->addLayout(selected);
        readOnlyInfo=Ui::note({});
        v->addWidget(readOnlyInfo);
        v->addWidget(&editor);
        v->addWidget(Ui::rule());
        editor.name.setReadOnly(true);
        editor.name.setToolTip("Connector names are fixed for the lifetime of a stream.");
        auto bottom = new QHBoxLayout;
        v->addLayout(bottom);
        remove = button(bottom, "Remove", [this] {
            if (current["sunshine"].toBool() && QMessageBox::question(this,"End Sunshine display","Removing the display can interrupt capture. Continue?",QMessageBox::Yes|QMessageBox::Cancel,QMessageBox::Cancel)!=QMessageBox::Yes)return;
            run({"remove", current["managed"].toString()});
        });
        remove->setIcon(QIcon::fromTheme("list-remove"));
        toggle = button(bottom, "", [this] {
            run({current["enabled"].toBool() ? "disable" : "enable", current["managed"].toString()});
        });
        saveDisplay=button(bottom, "Save profile…", [this] { dialog({}, true); });
        saveDisplay->setIcon(QIcon::fromTheme("document-save-as"));
        bottom->addStretch();
        reset = button(bottom, "Revert", [this] { select(canvas.selected); });
        apply =
            button(bottom, "Apply", [this] { run({"update", compact(editor.value()), "--preview"}); });
        apply->setDefault(true);
        apply->setIcon(QIcon::fromTheme("dialog-ok-apply"));
        reset->setIcon(QIcon::fromTheme("edit-undo"));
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
            if (!Motion::shown(&editor)) return;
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
        auto lib = Ui::page(&profiles);
        auto profilesHeading=Ui::heading(lib,"Display profiles");
        button(profilesHeading,"New profile…",[this]{dialog({},true);})->setIcon(QIcon::fromTheme("list-add"));
        lib->addWidget(Ui::rule());
        lib->addWidget(Ui::note("Save a fixed mode for a game or client. Select it in Streaming to generate Sunshine commands."));
        lib->addWidget(&library,1);
        detail.setWordWrap(true);
        detail.setTextFormat(Qt::PlainText);
        lib->addWidget(&detail);
        auto actions = new QHBoxLayout;
        lib->addLayout(actions);
        auto profile = [this] {
            return library.currentItem() ? library.currentItem()->text() : QString();
        };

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
            auto c=state["profiles"].toObject()[n].toObject();
            Motion::setText(&detail, c["name"].toString()+"    ·    "+modeText(c)+QString("    ·    %1% scale    ·    ").arg(c["scale"].toDouble()*100) + (c["primary"].toBool()?"Primary":"Secondary"));
        });
        for (auto b : {edit, dup, del, activate})
            b->setEnabled(false);
        auto diag = Ui::page(&diagnostics);
        auto tools = Ui::heading(diag,"Diagnostics");
        button(tools,"Refresh",[this]{run({"status"});})->setIcon(QIcon::fromTheme("view-refresh"));
        diag->addWidget(Ui::rule());
        auto bench=new QHBoxLayout;
        testOutput.setAccessibleName("Test display");
        testOutput.setSizeAdjustPolicy(QComboBox::AdjustToMinimumContentsLengthWithIcon);
        bench->addWidget(&testOutput,1);
        diag->addLayout(bench);
        report.setReadOnly(true);
        diag->addWidget(&report,1);
        button(bench, "Measure presentation…", [this] {
            auto id=testOutput.currentData().toString();
            if (id.isEmpty()) {
                message.setText("Select an active output under Displays.");
                return;
            }
            if (QMessageBox::question(this, "Presentation feedback",
                                      "Show a fullscreen test for 4.5 seconds on " + id +
                                          "?") == QMessageBox::Yes)
                run({"measure", id});
        });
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
    ~Window() override {
        // A request may still be running. Its result must not reach a half-destroyed window.
        for (auto p : findChildren<QProcess *>())
            p->disconnect(this);
        // Pages leave the stack one by one here, which must not start a transition.
        tabs.disconnect(this);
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
