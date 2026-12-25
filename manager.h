#pragma once
#include "backend.h"
#include "streaming.h"
struct Manager {
    Cast cast;
    QMap<QString, Obj> saved;
    QSettings settings{QSettings::IniFormat, QSettings::UserScope, "Phantom", "profiles"};
    Obj profiles = parse(settings.value("profiles").toByteArray());
    QString lastError;
    Rows baseline;
    QTimer deadline;
    std::function<void()> undo;
    Manager() {
        cast.init();
        deadline.setSingleShot(true);
        QObject::connect(&deadline, &QTimer::timeout, [this] {
            try {
                rollback();
            } catch (QString e) {
                lastError = e;
            }
        });
    }
    void finishPreview() {
        for (auto n : cast.leases.keys())
            if (cast.leases[n]->releaseAfterPreview)
                release(n);
    }
    void rollback() {
        deadline.stop();
        if (auto f = std::exchange(undo, {}))
            f();
        finishPreview();
    }
    void poll() {
        cast.pump(0);
        for (auto n : cast.leases.keys())
            if (!cast.leases[n]->error.isEmpty()) {
                lastError = n + ": " + cast.leases[n]->error;
                closeLease(n);
            }
    }
    bool isStream(const QString &n) const {
        auto lease = cast.leases.value(n);
        return lease && !lease->streamOwner.isEmpty();
    }
    void closeLease(const QString &n) {
        if (isStream(n))
            saved.remove(n);
        cast.close(n);
    }
    void remove(QString n) {
        closeLease(n);
        for (int i = 0; i < 12; i++) {
            if (findOutput(discover(), connector(n)).isEmpty())
                return;
            cast.pump(50);
        }
        throw QString("KWin still reports " + connector(n) + ". Check Display Configuration.");
    }
    Obj configure(Obj c, const Rows &before, bool allowRounded = false) {
        auto n = c["name"].toString(), id = connector(n), prefix = "output." + id + ".";
        auto rows = discover();
        auto o = findOutput(rows, id);
        check(!o.isEmpty(), "KScreen did not publish " + id + ". Check KWin version.");
        auto mode = modeId(o, c);
        if (mode.isEmpty()) {
            auto nearest = [&]() {
                double best = 0;
                for (auto v : o["modes"].toArray()) {
                    auto m = v.toObject();
                    auto size = m["size"].toObject();
                    double r = m["refreshRate"].toDouble();
                    if (size["width"] == c["width"] && size["height"] == c["height"] &&
                        qAbs(r - c["refresh"].toDouble()) < qAbs(best - c["refresh"].toDouble()))
                        best = r;
                }
                return best;
            };
            // CVT rounding is not idempotent. Try the nominal rate first for saved
            // fractional presets, but accept only a match to the user's exact request.
            int wanted = qRound(c["refresh"].toDouble() * 1000);
            int nominal = qRound(c["refresh"].toDouble()) * 1000;
            if (qAbs(nearest() - wanted / 1000.) > 0.25 || nearest() == 60) {
                QList<int> candidates{wanted};
                if (nominal != wanted && qAbs(nominal - wanted) < 250)
                    candidates.prepend(nominal);
                for (int rate : candidates) {
                    doctor({prefix + QString("addCustomMode.%1.%2.%3.reduced")
                                         .arg(c["width"].toInt())
                                         .arg(c["height"].toInt())
                                         .arg(rate)});
                    o = findOutput(discover(), id);
                    mode = modeId(o, c);
                    if (!mode.isEmpty())
                        break;
                }
            }
            check(nearest() > 0, "KScreen did not expose any mode of this size.");
            if (mode.isEmpty() && allowRounded && withinRounding(c["refresh"].toDouble(), nearest())) {
                c["requestedHz"] = c["refresh"];
                c["refresh"] = qRound(nearest() * 1000) / 1000.;
                mode = modeId(o, c);
            }
            check(!mode.isEmpty(), QString("Exact mode unavailable. KScreen offers %1 Hz at this size. "
                                           "Enter the reported rate explicitly.")
                                       .arg(nearest(), 0, 'f', 3));
        }
        int right = 0;
        QString anchor;
        QPoint origin;
        for (auto row : before)
            if (row["enabled"].toBool() && row["name"] != id) {
                right = qMax(right, geometryOf(row).right() + 1);
                if (anchor.isEmpty()) {
                    anchor = row["name"].toString();
                    origin = geometryOf(row).topLeft();
                }
            }
        QPoint target = c.contains("x") ? geometryOf(c).topLeft() : QPoint(right, 0);
        QStringList args = {prefix + "mode." + mode,
                            prefix + "scale." + QString::number(c["scale"].toDouble()),
                            prefix + "rotation." + c["rotation"].toString(),
                            prefix + QString("position.%1,%2").arg(target.x()).arg(target.y())};
        if (c["primary"].toBool())
            args << prefix + "priority.1";
        else if (o["primary"].toBool() && rows.size() > 1)
            args << prefix + "priority." + QString::number(rows.size());
        // KScreen expects the top left of the bounding rectangle at zero.
        QPoint minimum = target;
        for (auto row : before)
            if (row["enabled"].toBool() && row["name"] != id)
                minimum =
                    QPoint(qMin(minimum.x(), row["x"].toInt()), qMin(minimum.y(), row["y"].toInt()));
        QPoint shift = -minimum;
        {
            args
                << prefix +
                       QString("position.%1,%2").arg(target.x() + shift.x()).arg(target.y() + shift.y());
            for (auto row : rows)
                if (row["enabled"].toBool() && row["name"] != id) {
                    auto prior = findOutput(before, row["name"].toString());
                    check(!prior.isEmpty(), "Monitor connected during operation. Retry.");
                    auto pos = geometryOf(prior).topLeft() + shift;
                    if (pos == geometryOf(row).topLeft())
                        continue;
                    args << QString("output.%1.position.%2,%3")
                                .arg(row["id"].toInt())
                                .arg(pos.x())
                                .arg(pos.y());
                }
        }
        doctor(args);
        rows = discover();
        o = findOutput(rows, id);
        check(matches(o, c), "KScreen did not apply " + modeText(c) + ". Reported " + modeText(o) +
                                 ", scale " + QString::number(o["scale"].toDouble()) + ", " +
                                 o["rotation"].toString() + ".");
        auto ref = findOutput(rows, anchor);
        check(anchor.isEmpty() ||
                  (!ref.isEmpty() &&
                   geometryOf(o).topLeft() - geometryOf(ref).topLeft() == target - origin),
              "KWin adjusted placement. Try an adjacent position.");
        c["x"] = o["x"];
        c["y"] = o["y"];
        return c;
    }
    void start(Obj c, bool edit = false, bool allowRounded = false) {
        validate(c);
        auto n = c["name"].toString();
        auto before = discover();
        bool live = cast.leases.contains(n);
        check(!isStream(n), "Sunshine is using this output. End the session first.");
        check(!live || edit, "Already active. Use update or remove first.");
        if (!live) {
            check(findOutput(before, connector(n)).isEmpty(),
                  "Connector already exists outside Phantom.");
            if (cast.leases.isEmpty())
                baseline = before;
        }
        auto previous = saved.value(n);
        bool resize = live && (previous["width"] != c["width"] || previous["height"] != c["height"]);
        try {
            if (resize)
                remove(n);
            if (!live || resize)
                cast.open(c);
            saved[n] = configure(c, before, allowRounded);
        } catch (QString e) {
            if (live) {
                try {
                    if (resize) {
                        if (cast.leases.contains(n))
                            remove(n);
                        cast.open(previous);
                    }
                    configure(previous, before);
                } catch (QString reason) {
                    e += " Rollback failed. " + reason;
                }
            } else if (cast.leases.contains(n))
                remove(n);
            try {
                restoreLayout(before);
            } catch (QString reason) {
                e += " Restore failed. " + reason;
            }
            throw e;
        }
    }
    // Never replay modes or power settings. On hotplug leave the new layout to KWin.
    void restoreLayout(const Rows &snapshot) {
        if (snapshot.isEmpty())
            return;
        auto now = discover();
        QStringList args;
        auto unchanged = [](Obj a, Obj b) {
            for (auto k : {"enabled", "width", "height", "scale", "rotation", "refresh"})
                if (a.value(k) != b.value(k))
                    return false;
            return !b.isEmpty();
        };
        check(now.size() == snapshot.size(), "Output set changed. Check the layout in System Settings.");
        for (auto old : snapshot) {
            auto o = findOutput(now, old["name"].toString());
            check(unchanged(old, o), "Monitor configuration changed externally. Check System Settings.");
            if (!o["enabled"].toBool())
                continue;
            auto prefix = QString("output.%1.").arg(o["id"].toInt());
            if (old["primary"].toBool() && !o["primary"].toBool())
                args << prefix + "priority.1";
            if (geometryOf(old) != geometryOf(o))
                args << prefix + QString("position.%1,%2").arg(old["x"].toInt()).arg(old["y"].toInt());
        }
        if (args.isEmpty())
            return;
        doctor(args);
        now = discover();
        for (auto old : snapshot)
            if (old["enabled"].toBool()) {
                auto o = findOutput(now, old["name"].toString());
                check(geometryOf(old) == geometryOf(o) && old["primary"] == o["primary"],
                      "Restore incomplete. Check System Settings.");
            }
    }
    void restore() {
        for (auto n : cast.leases.keys())
            remove(n);
        restoreLayout(std::exchange(baseline, {}));
    }
    void release(const QString &n) {
        if (!cast.leases.contains(n))
            return;
        if (cast.leases.size() == 1)
            restore();
        else
            remove(n);
    }
    Obj stream(const Obj &req) {
        auto n = req.value("name").toString();
        auto owner = req.value("owner").toString();
        check(!n.isEmpty() && !owner.isEmpty(), "Invalid Sunshine request.");
        if (req.value("action") == "stop") {
            // Undo may be called twice, or after an operator removed the output.
            if (!isStream(n))
                return {{"released", false}};
            auto lease = cast.leases[n];
            check(lease->streamOwner == owner, "Another Sunshine app or client owns this output.");
            if (undo) {
                lease->releaseAfterPreview = true;
                return {{"deferred", true}};
            }
            release(n);
            return {{"released", true}};
        }
        check(req.value("action") == "start" && !undo, "Finish the layout preview before starting a stream.");
        check(!saved.contains(n), "Display name in use. Choose a unique Sunshine display name.");
        auto c = req.contains("profile") ? profiles.value(req.value("profile").toString()).toObject()
                                         : req.value("config").toObject();
        check(!c.isEmpty(), "Unknown display profile.");
        c["name"] = n;
        start(c, false, req.value("allowRounded").toBool());
        cast.leases[n]->streamOwner = owner;
        auto result = saved[n];
        result["connector"] = connector(n);
        return result;
    }
    Obj status() {
        QJsonArray outputs, managed;
        for (auto o : discover()) {
            o.remove("modes");
            o.remove("iccProfilePath");
            for (auto n : cast.leases.keys())
                if (o["name"] == connector(n)) {
                    o["managed"] = n;
                    if (isStream(n)) {
                        o["sunshine"] = true;
                        if (saved[n].contains("requestedHz"))
                            o["requestedHz"] = saved[n]["requestedHz"];
                    }
                    o["node"] = int(cast.leases[n]->node);
                }
            outputs.append(o);
        }
        for (auto n : saved.keys()) {
            auto c = saved[n];
            c["active"] = cast.leases.contains(n);
            managed.append(c);
        }
        return {{"outputs", outputs},
                {"managed", managed},
                {"profiles", profiles},
                {"backend", cast.manager ? "KWin • Wayland / PipeWire" : "Screencast unavailable"},
                {"warning", std::exchange(lastError, {})},
                {"pending", deadline.isActive()}};
    }
    Obj run(QStringList a) {
        poll();
        bool timed = a.removeAll("--preview");
        check(!a.isEmpty(), "Missing command.");
        auto op = a.takeFirst();
        auto n = a.value(0);
        if (op == "list" || op == "status")
            return status();
        if (op == "stop") {
            check(!undo && cast.leases.isEmpty(),
                  "Remove active displays and finish previews before stopping.");
            QTimer::singleShot(50, qApp, &QCoreApplication::quit);
            return {};
        }
        if (op == "confirm") {
            deadline.stop();
            undo = {};
            finishPreview();
            return {};
        }
        if (op == "revert") {
            rollback();
            return {};
        }
        if (op == "stream")
            return stream(parse(n.toUtf8()));
        check(!undo, "Confirm or revert the current preview first.");
        if (op == "restore")
            check(a.isEmpty(), "restore takes no arguments.");
        if (op == "restore" || (a == QStringList{"deactivate"} && op == "profile")) {
            restore();
            return {};
        }
        if (op == "profile") {
            auto action = n;
            n = a.value(1);
            auto c = profiles[n].toObject();
            check(!n.trimmed().isEmpty() && n.size() <= 80, "Specify a profile name.");
            if (action == "activate") {
                check(!c.isEmpty(), "Unknown profile.");
                a = {compact(c)};
                n = a.first();
                op = "create";
            } else {
                if (action == "save") {
                    c = parse(a.value(2).toUtf8());
                    validate(c);
                    profiles[n] = c;
                } else if (action == "delete") {
                    check(profiles.contains(n), "Unknown profile.");
                    profiles.remove(n);
                } else
                    throw QString("Use profile save, delete, activate or deactivate.");
                settings.setValue("profiles", compact(profiles).toUtf8());
                settings.sync();
                check(settings.status() == QSettings::NoError, "Cannot save profiles.");
                return {};
            }
        }
        if (op == "disable-all") {
            restore();
            return {};
        }
        if (op == "remove" || op == "disable" || op == "enable") {
            check(a.size() == 1 && saved.contains(n), "Unknown managed display.");
            if (op == "enable")
                start(saved[n]);
            else {
                release(n);
                if (op == "remove")
                    saved.remove(n);
            }
            return {};
        }
        check(op == "create" || op == "update", "Unknown command. See phantom --help.");
        Obj c = defaults();
        if (a.size() == 1 && n.startsWith("{"))
            c = parse(n.toUtf8());
        else
            while (!a.isEmpty()) {
                auto key = a.takeFirst();
                check(key.startsWith("--"), "Expected option.");
                key.remove(0, 2);
                if (key == "primary") {
                    c[key] = true;
                    continue;
                }
                check((c.contains(key) || key == "x" || key == "y") && !a.isEmpty(),
                      "Invalid option --" + key);
                auto v = a.takeFirst();
                if (key == "name" || key == "rotation")
                    c[key] = v;
                else {
                    bool ok;
                    c[key] = v.toDouble(&ok);
                    check(ok, "Expected number for " + key);
                }
            }
        validate(c);
        n = c["name"].toString();
        auto old = saved.value(n);
        bool live = cast.leases.contains(n);
        check(op == "create" || live, "Enable the display first.");
        auto snapshot = timed ? discover() : Rows{};
        start(c, op == "update");
        if (timed) {
            undo = [=, this] {
                if (live)
                    start(old, true);
                else {
                    if (cast.leases.contains(n))
                        remove(n);
                    if (old.isEmpty())
                        saved.remove(n);
                    else
                        saved[n] = old;
                }
                restoreLayout(snapshot);
            };
            deadline.start(20000);
        }
        return saved[n];
    }
};
