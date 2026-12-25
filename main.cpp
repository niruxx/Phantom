#include "manager.h"
#include "streaming.h"
#include "timing.h"
#include <QLocalServer>
#include <QLocalSocket>
static QString endpoint() {
    auto key = QCryptographicHash::hash(qgetenv("WAYLAND_DISPLAY"), QCryptographicHash::Sha256)
                   .toHex()
                   .left(16);
    return QStandardPaths::writableLocation(QStandardPaths::RuntimeLocation) + "/phantom-" + key;
}
static int serve() {
    QLockFile lock(endpoint() + ".lock");
    if (!lock.tryLock())
        return 1;
    Manager m;
    if (!m.cast.d)
        return 1;
    QLocalServer server;
    server.setSocketOptions(QLocalServer::UserAccessOption);
    QLocalServer::removeServer(endpoint());
    if (!server.listen(endpoint()))
        return 1;
    if (m.cast.d) {
        auto notifier = new QSocketNotifier(wl_display_get_fd(m.cast.d), QSocketNotifier::Read, &server);
        QObject::connect(notifier, &QSocketNotifier::activated, [&] {
            try {
                m.poll();
            } catch (QString) {
                qApp->quit();
            }
        });
    }
    QObject::connect(&server, &QLocalServer::newConnection, [&] {
        auto s = server.nextPendingConnection();
        QObject::connect(s, &QLocalSocket::disconnected, s, &QObject::deleteLater);
        QObject::connect(s, &QLocalSocket::readyRead, s, [&, s] {
            if (!s->canReadLine())
                return;
            auto a = QJsonDocument::fromJson(s->readLine()).array().toVariantList();
            QStringList args;
            for (auto v : a)
                args << v.toString();
            Obj out;
            try {
                check(!args.isEmpty(), "Empty request.");
                out = m.run(args);
                out["ok"] = true;
            } catch (QString e) {
                out["error"] = e;
            }
            s->write(compact(out).toUtf8() + "\n");
            s->disconnectFromServer();
        });
    });
    return QCoreApplication::exec();
}
static Obj request(QStringList args) {
    check(!qEnvironmentVariableIsEmpty("WAYLAND_DISPLAY"), "Run Phantom from a Plasma Wayland session.");
    QLocalSocket socket;
    for (int i = 0; i < 60; i++) {
        socket.connectToServer(endpoint());
        if (socket.waitForConnected(200))
            break;
        if (!i) {
            QProcess child;
            child.setProgram(QCoreApplication::applicationFilePath());
            child.setArguments({"--service"});
            auto env = QProcessEnvironment::systemEnvironment();
            for (const auto &key : env.keys())
                if (key.startsWith("SUNSHINE_"))
                    env.remove(key);
            child.setProcessEnvironment(env);
            child.setStandardOutputFile(QProcess::nullDevice());
            child.setStandardErrorFile(QProcess::nullDevice());
            child.setStandardInputFile(QProcess::nullDevice());
            check(child.startDetached(), "Cannot launch Phantom service.");
        }
        QThread::msleep(50);
    }
    check(socket.state() == QLocalSocket::ConnectedState, "Session service unavailable.");
    socket.write(QJsonDocument(QJsonArray::fromStringList(args)).toJson(QJsonDocument::Compact) + "\n");
    while (!socket.canReadLine())
        check(socket.waitForReadyRead(30000),
              "Service disconnected or timed out. Check phantom status.");
    return parse(socket.readLine());
}
int main(int argc, char **argv) {
    if (argc == 1 || QString(argv[1]) == "--gui")
        return gui(argc, argv);
    QCoreApplication app(argc, argv);
    auto a = app.arguments().mid(1);
    if (a.first() == "--service")
        return serve();
    if (a.first() == "--help") {
        puts("phantom [status|list] [--json]\nphantom create|update [--name Gaming --width 1920 "
             "--height 1080 --refresh 60 --scale 1 --rotation none --x 0 --y 0 --primary] "
             "[--preview]\nphantom remove|enable|disable NAME\nphantom profile activate NAME | profile "
             "deactivate | profile save NAME JSON | profile delete NAME\nphantom restore | confirm | "
             "revert | stop\nphantom measure CONNECTOR\n"
             "phantom stream start NAME [--primary] [--allow-rounded-hz] | --profile PROFILE\n"
             "phantom stream stop NAME");
        return 0;
    }
    bool json = a.removeAll("--json");
    Obj r;
    try {
        check(!a.isEmpty(), "Missing command.");
        if (a.first() == "stream") {
            auto hook = streamRequest(a.mid(1), QProcessEnvironment::systemEnvironment());
            r = request({"stream", compact(hook)});
        } else if (a.first() == "measure") {
            auto o = findOutput(discover(), a.value(1));
            check(o["enabled"].toBool(), "Specify an active connector.");
            r = probe(a.value(1), o["refresh"].toDouble());
            json = true;
        } else
            r = request(a);
    } catch (QString e) {
        r["error"] = e;
    }
    if (json)
        puts(qPrintable(compact(r)));
    else if (r.contains("error"))
        fprintf(stderr, "%s\n", qPrintable(r["error"].toString()));
    else if (r.contains("connector")) {
        puts(qPrintable(r["connector"].toString() + "   " + modeText(r)));
        if (r.contains("requestedHz"))
            fprintf(stderr, "Requested %.3f Hz, applied %.3f Hz with --allow-rounded-hz.\n",
                    r["requestedHz"].toDouble(), r["refresh"].toDouble());
    } else if (r.contains("outputs")) {
        puts(qPrintable(r["backend"].toString()));
        if (!r["warning"].toString().isEmpty())
            fprintf(stderr, "%s\n", qPrintable(r["warning"].toString()));
        for (auto v : r["managed"].toArray())
            if (!v.toObject()["active"].toBool())
                puts(qPrintable(v.toObject()["name"].toString() + "   disabled"));
        for (auto v : r["outputs"].toArray()) {
            auto o = v.toObject();
            puts(qPrintable(o["name"].toString() + "   " + modeText(o) +
                            (o["sunshine"].toBool() ? "   Sunshine" : o["managed"].isString() ? "   managed" : "")));
        }
    } else
        puts("OK");
    return r["ok"].toBool() ? 0 : 1;
}
