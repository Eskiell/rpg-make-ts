#include "art.h"
#include <QDir>
#include <QPainterPath>

int main(int argc, char **argv) {
    if (argc != 2)
        return 1;
    QDir output(QString::fromLocal8Bit(argv[1]));
    if (!output.mkpath("."))
        return 1;
    QImage image(1024, 1024, QImage::Format_ARGB32_Premultiplied);
    image.fill(Qt::transparent);
    QPainter p(&image);
    p.setRenderHint(QPainter::Antialiasing);
    QPainterPath shape;
    shape.addRoundedRect(QRect(88, 88, 848, 848), 190, 190);
    p.setClipPath(shape);
    QLinearGradient sky(0, 88, 0, 760);
    sky.setColorAt(0, QColor("#306ab4"));
    sky.setColorAt(0.65, QColor("#97e3ff"));
    sky.setColorAt(.66, QColor("#9dd35a"));
    sky.setColorAt(1, QColor("#458248"));
    p.fillPath(shape, sky);
    auto atlas = rpg::villageTiles();
    for (int x : {-85, 690})
        p.drawImage(QRect(x, 298, 408, 612), atlas, QRect(0, 128, 64, 96));
    p.drawImage(QRect(160, 142, 704, 704), atlas, QRect(0, 224, 160, 160));
    for (int x : {115, 240, 671, 796})
        p.drawImage(QRect(x, 745, 145, 145), atlas, QRect(32, 64, 32, 32));
    p.setPen(QPen(QColor(255, 255, 255, 90), 20));
    p.drawPath(shape);
    p.end();
    for (int size : {16, 32, 128, 256, 512})
        for (int scale : {1, 2}) {
            auto filename = QString("icon_%1x%1%2.png").arg(size).arg(scale == 2 ? "@2x" : "");
            auto icon = image.scaledToWidth(size * scale, Qt::SmoothTransformation);
            if (!icon.save(output.filePath(filename)))
                return 1;
        }
    return 0;
}
