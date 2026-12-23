#pragma once
#include <QtCore>
using Obj = QJsonObject;
using Rows = QList<Obj>;
inline QStringList rotations = {"none", "left", "inverted", "right"};
inline QString connector(QString name) { return "Virtual-Phantom-" + name; }
inline void check(bool ok, QString why) {
    if (!ok)
        throw why;
}
inline Obj defaults() {
    return {{"name", "Gaming"}, {"width", 1920},      {"height", 1080},  {"refresh", 60},
            {"scale", 1},       {"rotation", "none"}, {"primary", false}};
}
inline void validate(Obj c) {
    check(
        QRegularExpression("^[A-Za-z0-9][A-Za-z0-9 _-]{0,47}\\z").match(c["name"].toString()).hasMatch(),
        "Use 1–48 letters, digits, spaces, - or _, starting with a letter or digit.");
    int w = c["width"].toInt(), h = c["height"].toInt();
    check(w >= 320 && w <= 8192 && h >= 240 && h <= 8192 && w * h <= 33554432,
          "Use 320–8192 × 240–8192 pixels, up to 32 Mi pixels.");
    double r = c["refresh"].toDouble(), s = c["scale"].toDouble();
    check(r >= 24 && r <= 240 && qAbs(r * 1000 - qRound(r * 1000)) < 0.00001,
          "Use 24–240 Hz with up to three decimals.");
    check(s >= 1 && s <= 3 && s * 4 == int(s * 4), "Use 100–300% in 25% steps.");
    check(rotations.contains(c["rotation"].toString()), "Invalid rotation.");
    for (auto k : {"x", "y"})
        if (c.contains(k))
            check(c[k].toInt(32768) >= -32767 && c[k].toInt(32768) <= 32767, "Invalid position.");
    check(c.contains("x") == c.contains("y") && c["primary"].isBool(), "Specify both x and y.");
}
inline QRect geometryOf(Obj o) {
    QSize size(o["width"].toInt(), o["height"].toInt());
    if (rotations.indexOf(o["rotation"].toString()) % 2)
        size.transpose();
    return {{o["x"].toInt(), o["y"].toInt()}, size / o["scale"].toDouble(1)};
}
inline QString modeText(Obj o) {
    return QString("%1 × %2   %3 Hz")
        .arg(o["width"].toInt())
        .arg(o["height"].toInt())
        .arg(o["refresh"].toDouble());
}
inline QString compact(Obj o) {
    return QString::fromUtf8(QJsonDocument(o).toJson(QJsonDocument::Compact));
}
inline Obj parse(QByteArray b) { return QJsonDocument::fromJson(b).object(); }
int gui(int, char **);
