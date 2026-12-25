#include "backend.h"
#include "timing.h"
#include "streaming.h"
int main() {
    try {
        auto c = defaults();
        validate(c);
        c["rotation"] = "left";
        c["scale"] = 1.5;
        c["x"] = -720;
        c["y"] = 20;
        check(geometryOf(c) == QRect(-720, 20, 720, 1280), "Geometry");
        check(parse(compact(c).toUtf8()) == c, "Serialization");
        for (auto k : {"width", "height", "name", "scale", "rotation", "refresh", "x", "primary"}) {
            auto bad = c;
            bad[k] = 99999;
            bool rejected = false;
            try {
                validate(bad);
            } catch (QString) {
                rejected = true;
            }
            check(rejected, k);
        }
        auto o = c;
        o["enabled"] = true;
        check(matches(o, c), "Readback");
        o["refresh"] = 59.94;
        check(!matches(o, c), "Rate substitution");
        QProcessEnvironment env;
        env.insert("SUNSHINE_APP_ID", "123");
        env.insert("SUNSHINE_CLIENT_NAME", "Handheld");
        env.insert("SUNSHINE_CLIENT_WIDTH", "1280");
        env.insert("SUNSHINE_CLIENT_HEIGHT", "800");
        env.insert("SUNSHINE_CLIENT_FPS", "90");
        auto req = streamRequest({"start", "Deck", "--primary", "--allow-rounded-hz"}, env);
        auto mode = req["config"].toObject();
        check(mode["width"] == 1280 && mode["height"] == 800 && mode["refresh"] == 90 &&
              mode["primary"].toBool() && req["allowRounded"].toBool(), "Sunshine mode");
        check(!compact(req).contains("Handheld") &&
              streamRequest({"stop", "Deck"}, env)["owner"] == req["owner"], "Hook ownership");
        check(withinRounding(144, 143.878) && withinRounding(144, 143.75) &&
              !withinRounding(144, 144.251) && !withinRounding(144, 120), "Rounding limit");
        for (auto k : {"APP_ID","CLIENT_NAME","CLIENT_WIDTH","CLIENT_HEIGHT","CLIENT_FPS","CLIENT_HDR"}) {
            auto bad = env;
            bad.insert(QString("SUNSHINE_") + k, QString(k) == "CLIENT_HDR" ? "true" : "");
            bool refused = false;
            try { streamRequest({"start", "Test"}, bad); } catch(QString) { refused = true; }
            check(refused, k);
        }
        auto stats = statistics({0, 10000000, 20000000, 40000000}, 100);
        check(stats["estimatedMissedIntervals"].toInt() == 1 && stats["medianMs"].toDouble() == 10 &&
                  stats["p99DeviationMs"].toDouble() == 10 && stats["presentedHz"].toDouble() == 75,
              "Timing");
    } catch (QString reason) {
        fprintf(stderr, "%s\n", qPrintable(reason));
        return 1;
    }
}
