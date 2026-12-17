#include "editor.h"
#include <QApplication>
#include <QStyleFactory>

namespace rpg {
void styleEditor() {
    QApplication::setStyle("Fusion");
    QPalette colors(QColor("#f1f0eb"));
    colors.setColor(QPalette::Highlight, QColor("#3268b6"));
    colors.setColor(QPalette::HighlightedText, Qt::white);
    colors.setColor(QPalette::Base, Qt::white);
    colors.setColor(QPalette::Text, QColor("#151922"));
    colors.setColor(QPalette::WindowText, QColor("#171a20"));
    QApplication::setPalette(colors);
    qApp->setStyleSheet(R"(
        QMenuBar { padding: 1px 3px; border-bottom: 1px solid #c6c5bd; }
        QMenuBar::item { padding: 4px 8px; background: transparent; }
        QMenuBar::item:selected, QMenu::item:selected { background: #3268b6; color: white; }
        QToolBar { padding: 2px 5px; spacing: 1px; border-top: 1px solid white; border-bottom: 1px solid #aaa99f; }
        QToolBar::separator { width: 2px; margin: 2px 4px; background: #c0bfb7; }
        QToolButton { border: 1px solid transparent; padding: 3px; border-radius: 2px; }
        QToolButton:checked { background: #d4e5fa; border: 1px solid #7b95ba; }
        QToolButton:hover { background: #e3effc; border: 1px solid #618ec5; }
        QToolButton:pressed { background: #b6ccee; }
        QTreeWidget::item { min-height: 21px; }
        QTreeWidget::item:selected { color: white; background: #316ac5; }
        QScrollArea#workspace { background: #81858a; }
        QStatusBar QLabel { padding: 2px 6px; }
        QStatusBar::item { border: 1px solid #cecfc7; }
        QGroupBox { margin-top: 9px; padding-top: 9px; }
        QGroupBox::title { subcontrol-origin: margin; left: 9px; padding: 0px 4px; }
    )");
}
QIcon icon(QString name) {
    QPixmap pix(48, 48);
    pix.setDevicePixelRatio(2);
    pix.fill(Qt::transparent);
    QPainter p(&pix);
    p.setRenderHint(QPainter::Antialiasing);
    auto pen = [&](int c, double w = 1.) {
        p.setPen(QPen(QColor::fromRgb(c), w, Qt::SolidLine, Qt::RoundCap, Qt::RoundJoin));
    };
    auto color = [&](int c, int light = 140) {
        QLinearGradient g(4, 2, 14, 22);
        g.setColorAt(0, QColor::fromRgb(c).lighter(light));
        g.setColorAt(1, QColor::fromRgb(c));
        p.setBrush(g);
    };
    auto box = [&](int x, int y, int w, int h, int c) {
        color(c);
        p.drawRect(x, y, w, h);
    };
    auto poly = [&](QPolygon pts, int c) {
        color(c);
        p.drawPolygon(pts);
    };
    auto page = [&](int x, int y) {
        pen(0x486385);
        box(x, y, 12, 15, 0xc8e3fc);
        pen(0x6e98bf);
        for (int j : {5, 8, 11})
            p.drawLine(x + 3, y + j, x + 9, y + j);
    };
    pen(0x42526b);
    if (name == "new") {
        box(4, 2, 15, 20, 0xd2eaff);
        poly({{13, 2}, {19, 8}, {13, 8}}, 0x9ac1f3);
        pen(0x4b932d, 2.5);
        p.drawLine(12, 16, 21, 16);
        p.drawLine(16, 12, 16, 20);
    } else if (name == "map") {
        box(3, 3, 18, 18, 0xb7d7fc);
        poly({{4, 18}, {11, 8}, {14, 13}, {17, 10}, {20, 18}}, 0x70ae52);
    } else if (name == "open" || name == "project" || name == "resources") {
        pen(0x966c23);
        poly({{2, 19}, {2, 5}, {4, 3}, {10, 3}, {12, 6}, {20, 6}, {20, 19}}, 0xe4a246);
        poly({{2, 20}, {5, 9}, {23, 9}, {20, 20}}, 0xffc44f);
        if (name == "resources") {
            pen(0x396792);
            box(10, 11, 12, 10, 0x9bd7fc);
            poly({{11, 20}, {15, 14}, {17, 17}, {19, 16}, {22, 20}}, 0x5eaf3e);
        }
    } else if (name == "scripts") {
        pen(0x456188);
        box(3, 2, 17, 20, 0xd0e6ff);
        pen(0x264f8b, 1.7);
        p.drawLine(8, 6, 5, 9);
        p.drawLine(5, 9, 8, 12);
        p.drawLine(15, 6, 18, 9);
        p.drawLine(18, 9, 15, 12);
        p.drawLine(13, 5, 10, 13);
        pen(0x852334);
        poly({{11, 17}, {14, 14}, {20, 14}, {23, 17}, {17, 23}}, 0xd42c3c);
        pen(0xffc6a8);
        p.drawLine(14, 16, 18, 16);
    } else if (name == "save") {
        pen(0x2f467a);
        box(3, 2, 18, 20, 0x426fb2);
        box(6, 2, 12, 7, 0xcdd6e2);
        box(14, 3, 2, 5, 0x415875);
        box(6, 12, 12, 10, 0xe1f1ff);
        pen(0x94a2b6);
        p.drawLine(8, 15, 15, 15);
        p.drawLine(8, 18, 15, 18);
    } else if (name == "cut") {
        pen(0x6b7887, 2);
        p.drawLine(6, 3, 16, 17);
        p.drawLine(18, 3, 8, 17);
        pen(0x3862ad, 2);
        p.drawEllipse(3, 15, 6, 6);
        p.drawEllipse(15, 15, 6, 6);
    } else if (name == "copy") {
        page(2, 2);
        page(10, 7);
    } else if (name == "paste") {
        pen(0x855122);
        box(3, 4, 14, 17, 0xc77f3d);
        box(6, 2, 8, 4, 0xffd35c);
        page(10, 7);
    } else if (name == "delete") {
        pen(0xad2927, 4);
        p.drawLine(5, 5, 19, 19);
        p.drawLine(19, 5, 5, 19);
        pen(0xfe6d4e, 1.6);
        p.drawLine(5, 4, 19, 18);
        p.drawLine(19, 4, 5, 18);
    } else if (name == "undo" || name == "redo") {
        if (name == "redo") {
            p.translate(24, 0);
            p.scale(-1, 1);
        }
        pen(0x326299);
        poly({{2, 10},
              {10, 3},
              {10, 7},
              {16, 7},
              {20, 10},
              {22, 15},
              {20, 21},
              {18, 16},
              {15, 13},
              {10, 13},
              {10, 17}},
             0x377ebd);
    } else if (name == "events") {
        p.drawImage(QRect(1, 1, 22, 22), sprite(1));
    } else if (name.startsWith("layer")) {
        const int index = name.mid(5).toInt();
        for (int j = 0; j < TileLayerCount; ++j) {
            const int y = 18 - j * 3;
            pen(j == index ? 0x174b8a : 0x69748b);
            poly({{1, y}, {9, y - 4}, {17, y}, {9, y + 4}}, j == index ? 0x1676d4 : 0xd5dae2);
        }
        p.setPen(Qt::NoPen);
        p.setBrush(QColor("#235c9e"));
        p.drawRoundedRect(12, 9, 12, 14, 3, 3);
        QFont font = p.font();
        font.setBold(true);
        font.setPixelSize(12);
        p.setFont(font);
        p.setPen(Qt::white);
        p.drawText(QRect(12, 9, 12, 14), Qt::AlignCenter, QString::number(index + 1));
    } else if (name == "Pencil") {
        pen(0x865127);
        poly({{2, 22}, {4, 15}, {16, 3}, {21, 8}, {9, 20}}, 0xffa523);
        poly({{2, 22}, {4, 15}, {9, 20}}, 0xffda84);
        poly({{16, 3}, {18, 1}, {23, 6}, {21, 8}}, 0xef6864);
        pen(0x4c3b31, 2);
        p.drawLine(3, 21, 4, 20);
    } else if (name == "Rectangle" || name == "Ellipse" || name == "Select") {
        pen(0x315499, 1.4);
        color(0x79b7fa);
        if (name == "Select") {
            p.setPen(QPen(Qt::black, 1, Qt::DashLine));
            p.setBrush(Qt::NoBrush);
        }
        if (name == "Ellipse")
            p.drawEllipse(2, 5, 20, 15);
        else
            p.drawRect(3, 5, 18, 14);
    } else if (name == "Flood Fill") {
        poly({{2, 13}, {12, 3}, {21, 12}, {11, 22}}, 0x93a7bf);
        pen(0x2666ad);
        poly({{3, 13}, {20, 12}, {11, 21}}, 0x3d94eb);
        pen(0x464c51, 1.5);
        p.drawLine(6, 3, 11, 11);
        pen(0x3772cb, 3);
        p.drawLine(21, 15, 21, 20);
    } else if (name == "Eraser") {
        poly({{2, 15}, {14, 3}, {22, 11}, {12, 21}, {8, 21}}, 0xeb8295);
        poly({{2, 15}, {7, 10}, {15, 18}, {12, 21}, {8, 21}}, 0xfff2dc);
    } else if (name.startsWith("1/")) {
        pen(0x202638);
        QFont f = p.font();
        f.setPixelSize(14);
        f.setBold(true);
        p.setFont(f);
        p.drawText(0, 0, 24, 24, Qt::AlignCenter, name);
    } else if (name == "db") {
        for (int y : {14, 9, 4}) {
            pen(0x3b5980);
            box(3, y, 18, 5, 0x548dc2);
            color(0x84bee8);
            p.drawEllipse(3, y - 2, 18, 6);
        }
    } else if (name == "collisions") {
        pen(0x9e2338, 1.3);
        p.setBrush(QColor("#fbded8"));
        p.drawRoundedRect(2, 2, 20, 20, 3, 3);
        pen(0xbd3540, 2.8);
        p.drawLine(7, 7, 17, 17);
        p.drawLine(17, 7, 7, 17);
    } else if (name == "prefabs") {
        pen(0x28547c);
        poly({{2, 7}, {12, 2}, {22, 7}, {12, 12}}, 0x7ec2ef);
        poly({{2, 7}, {12, 12}, {12, 22}, {2, 17}}, 0x478bce);
        poly({{12, 12}, {22, 7}, {22, 17}, {12, 22}}, 0x2763a9);
    } else if (name == "online") {
        p.drawImage(QRect(0, 2, 18, 18), sprite(1));
        p.drawImage(QRect(7, 5, 18, 18), sprite(2));
    } else if (name == "play") {
        pen(0x276436);
        poly({{5, 2}, {22, 12}, {5, 22}}, 0x3caa36);
    }
    p.end();
    return QIcon(pix);
}
} // namespace rpg
