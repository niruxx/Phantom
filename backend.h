#pragma once
#include "cast.h"
#include "model.h"
#include <poll.h>
using Stream = zkde_screencast_stream_unstable_v1;
struct Lease {
    Stream *stream = nullptr;
    QString error;
    QString streamOwner;
    bool releaseAfterPreview = false;
    uint node = 0;
    static inline const zkde_screencast_stream_unstable_v1_listener listener = {
        [](void *p, Stream *) { static_cast<Lease *>(p)->error = "KWin closed the stream."; },
        [](void *p, Stream *, uint n) { static_cast<Lease *>(p)->node = n; },
        [](void *p, Stream *, const char *e) { static_cast<Lease *>(p)->error = QString::fromUtf8(e); },
        nullptr};
};
struct Cast {
    wl_display *d = nullptr;
    zkde_screencast_unstable_v1 *manager = nullptr;
    QMap<QString, Lease *> leases;
    void pump(int ms) {
        if (!d)
            return;
        wl_display_flush(d);
        pollfd f{wl_display_get_fd(d), POLLIN, 0};
        if (poll(&f, 1, ms) > 0 && wl_display_dispatch(d) < 0) {
            QCoreApplication::quit();
            throw QString("Wayland disconnected. Restart Phantom.");
        }
    }
    void init() {
        d = wl_display_connect(nullptr);
        if (!d)
            return;
        auto reg = wl_display_get_registry(d);
        static const wl_registry_listener listener = {
            [](void *p, wl_registry *r, uint id, const char *iface, uint v) {
                if (!strcmp(iface, zkde_screencast_unstable_v1_interface.name) && v >= 4)
                    static_cast<Cast *>(p)->manager = static_cast<zkde_screencast_unstable_v1 *>(
                        wl_registry_bind(r, id, &zkde_screencast_unstable_v1_interface, 4));
            },
            [](void *, wl_registry *, uint) {}};
        wl_registry_add_listener(reg, &listener, this);
        wl_display_roundtrip(d);
        wl_registry_destroy(reg);
    }
    void close(QString name) {
        if (auto l = leases.take(name)) {
            zkde_screencast_stream_unstable_v1_close(l->stream);
            delete l;
            wl_display_flush(d);
        }
    }
    void open(Obj c) {
        check(manager,
              "KWin screencast v4 unavailable. Check Wayland session and desktop entry permissions.");
        auto n = c["name"].toString();
        auto l = new Lease;
        leases[n] = l;
        l->stream = zkde_screencast_unstable_v1_stream_virtual_output_with_description(
            manager, ("Phantom-" + n).toUtf8(), n.toUtf8(), c["width"].toInt(), c["height"].toInt(),
            wl_fixed_from_int(1), 2);
        zkde_screencast_stream_unstable_v1_add_listener(l->stream, &Lease::listener, l);
        QDeadlineTimer deadline(4000);
        while (!l->node && l->error.isEmpty() && !deadline.hasExpired())
            pump(50);
        check(l->error.isEmpty(), l->error);
        check(l->node, "No PipeWire node from KWin. Check PipeWire and KWin screencast support.");
    }
};
inline QByteArray doctor(QStringList args) {
    QProcess p;
    p.start("kscreen-doctor", args);
    check(p.waitForFinished(4500), "kscreen-doctor unavailable or timed out.");
    check(p.exitStatus() == QProcess::NormalExit && !p.exitCode(),
          "KScreen rejected configuration. " + QString::fromUtf8(p.readAllStandardError()).left(500));
    return p.readAllStandardOutput();
}
inline Rows discover() {
    auto doc = parse(doctor({"-j"}));
    check(doc["outputs"].isArray(), "Invalid KScreen response.");
    Rows rows;
    for (auto item : doc["outputs"].toArray()) {
        auto o = item.toObject();
        auto pos = o["pos"].toObject();
        if (!o.contains("enabled"))
            o["enabled"] = o["connected"];
        o["x"] = pos["x"];
        o["y"] = pos["y"];
        o["rotation"] =
            rotations.value(QList<int>{1, 2, 4, 8}.indexOf(o["rotation"].toInt()), "flipped");
        o["primary"] = o["priority"].toInt() == 1;
        for (auto v : o["modes"].toArray()) {
            auto m = v.toObject();
            if (m["id"] != o["currentModeId"])
                continue;
            auto size = m["size"].toObject();
            o["width"] = size["width"];
            o["height"] = size["height"];
            o["refresh"] = m["refreshRate"];
        }
        rows << o;
    }
    if (rows.size() == 1)
        rows.first()["primary"] = true;
    return rows;
}
inline Obj findOutput(const Rows &rows, QString id) {
    Obj found;
    for (auto o : rows)
        if (o["name"].toString() == id) {
            check(found.isEmpty(), "Ambiguous connector " + id);
            found = o;
        }
    return found;
}
inline QString modeId(Obj o, Obj c) {
    for (auto v : o["modes"].toArray()) {
        auto m = v.toObject();
        auto s = m["size"].toObject();
        if (s["width"] == c["width"] && s["height"] == c["height"] &&
            qAbs(m["refreshRate"].toDouble() - c["refresh"].toDouble()) < 0.0005)
            return m["id"].toString();
    }
    return {};
}
inline bool matches(Obj o, Obj c) {
    return !o.isEmpty() && o["enabled"].toBool() && o["width"] == c["width"] &&
           o["height"] == c["height"] &&
           qAbs(o["refresh"].toDouble() - c["refresh"].toDouble()) < 0.0005 &&
           o["scale"] == c["scale"] && o["rotation"] == c["rotation"] &&
           (!c["primary"].toBool() || o["primary"].toBool());
}
