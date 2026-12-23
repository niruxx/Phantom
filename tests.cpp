#include "backend.h"
#include "timing.h"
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
        auto stats = statistics({0, 10000000, 20000000, 40000000}, 100);
        check(stats["estimatedMissedIntervals"].toInt() == 1 && stats["medianMs"].toDouble() == 10 &&
                  stats["p99DeviationMs"].toDouble() == 10 && stats["presentedHz"].toDouble() == 75,
              "Timing");
    } catch (QString reason) {
        fprintf(stderr, "%s\n", qPrintable(reason));
        return 1;
    }
}
