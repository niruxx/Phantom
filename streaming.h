#pragma once
#include "model.h"

// The session service can outlive many Sunshine launches. Capture each request
// in the CLI, before crossing the local socket. Keep client names out of logs.
inline Obj streamRequest(QStringList args, const QProcessEnvironment &env) {
    const auto action = args.value(0);
    const auto name = args.value(1);
    check((action == "start" || action == "stop") && !name.isEmpty(),
          "Use stream start NAME or stream stop NAME.");
    auto c = defaults();
    c["name"] = name;
    validate(c);
    auto app = env.value("SUNSHINE_APP_ID");
    auto client = env.value("SUNSHINE_CLIENT_NAME");
    check(!app.isEmpty() && !client.isEmpty(),
          "Run this hook from Sunshine with SUNSHINE_APP_ID and SUNSHINE_CLIENT_NAME.");
    auto identity = QJsonDocument(QJsonArray{app, client}).toJson(QJsonDocument::Compact);
    auto owner = QCryptographicHash::hash(identity, QCryptographicHash::Sha256).toHex();
    Obj req{{"action", action}, {"name", name}, {"owner", QString::fromLatin1(owner)}};
    args = args.mid(2);
    if (action == "stop") {
        check(args.isEmpty(), "stream stop takes only a display name.");
        return req;
    }
    check(env.value("SUNSHINE_CLIENT_HDR").toLower() != "true" && env.value("SUNSHINE_CLIENT_HDR") != "1",
          "HDR streaming is unavailable. Disable HDR in Moonlight.");
    if (args.value(0) == "--profile") {
        check(args.size() == 2 && !args[1].isEmpty(), "Supply one profile name without other options.");
        req["profile"] = args[1];
        return req;
    }
    c["primary"] = args.removeOne("--primary");
    req["allowRounded"] = args.removeOne("--allow-rounded-hz");
    check(args.isEmpty(), "Invalid stream option. See phantom --help.");
    for (auto field : {"width", "height", "fps"}) {
        auto key = "SUNSHINE_CLIENT_" + QString(field).toUpper();
        bool ok = false;
        auto value = env.value(key).toDouble(&ok);
        check(ok && std::isfinite(value), "Missing or invalid " + key + ".");
        c[QString(field) == "fps" ? "refresh" : field] = value;
    }
    validate(c);
    req["config"] = c;
    return req;
}

inline bool withinRounding(double requested, double offered) {
    return offered > 0 && qAbs(qRound(requested * 1000) - qRound(offered * 1000)) <= 250;
}
