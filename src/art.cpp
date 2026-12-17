#include "art.h"
#include <cmath>
#include <random>

namespace rpg {
namespace {
using Ink = unsigned;
struct PixelArt {
    QImage sheet{Columns * Tile, BuiltinRows *Tile, QImage::Format_ARGB32_Premultiplied};
    QPainter p{&sheet};
    std::mt19937 rng{721};
    int rnd(int n) { return int(rng() % n); }
    void at(int id) {
        p.resetTransform();
        p.translate(Tiles::source(id).topLeft());
        int w = 1, h = 1;
        if (id >= 32 && id <= 38) {
            w = 2;
            h = 3;
        }
        if (id == 56 || id == 96) {
            w = h = 5;
        }
        if (id == 61 || id == 101 || id == 117) {
            w = h = 2;
        }
        if (id == 63 || id == 103)
            h = 2;
        p.setClipRect(0, 0, w * 32, h * 32, Qt::ReplaceClip);
    }
    void box(int x, int y, int w, int h, Ink ink) { p.fillRect(x, y, w, h, QColor::fromRgb(ink)); }
    void line(int x, int y, int u, int v, Ink ink) {
        p.setPen(QColor::fromRgb(ink));
        p.drawLine(x, y, u, v);
    }
    void oval(int x, int y, int w, int h, Ink ink) {
        p.setPen(Qt::NoPen);
        p.setBrush(QColor::fromRgb(ink));
        p.drawEllipse(x, y, w, h);
    }
    void shadow(int x, int y, int w, int h) {
        p.setPen(Qt::NoPen);
        p.setBrush(QColor(24, 47, 53, 93));
        p.drawEllipse(x, y, w, h);
    }
    void frame(int x, int y, int w, int h, Ink edge, Ink fill) {
        box(x, y, w, h, edge);
        box(x + 1, y + 1, w - 2, h - 2, fill);
    }
    void rock(int x, int y, int w, int h) {
        shadow(x, y + h - 4, w, 6);
        for (int j = 0; j < h; ++j) {
            int inset = qMax(0, (h / 3 - j) / 2) + qMax(0, j - h + 4);
            box(x + inset, y + j, w - inset * 2, 1, 0x414456);
            if (j > 0 && j < h - 1) {
                box(x + inset + 1, y + j, w - inset * 2 - 2, 1, j < h * 2 / 3 ? 0x959599 : 0x646877);
                line(x + w * 2 / 3 + j / 5, y + j, x + w - inset - 2, y + j, 0x55586d);
            }
        }
        box(x + w / 4, y + 1, w / 3, 2, 0xd9d3bc);
        line(x + 2, y + h / 2, x + w / 4, y + 2, 0xcccabe);
    }
    using Leaves = std::array<Ink, 6>;
    static constexpr Leaves green = {0x203e39, 0x28553e, 0x37713c, 0x57923e, 0x86b640, 0xbada58};
    static constexpr Leaves blue = {0x1d3940, 0x224b43, 0x28634d, 0x348153, 0x589e53, 0x99c761};
    static constexpr Leaves gold = {0x533c32, 0x8c4826, 0xb56329, 0xd98c38, 0xf4b844, 0xffdf76};
    void tuft(int x, int y, int r, const Leaves &pal) {
        for (int i = 0; i < 5; ++i) {
            int d = r - i;
            oval(x - r + i / 2, y - r + i / 3, 2 * d + 1, 2 * d + 1, pal[i]);
        }
        for (int i = 0; i < r * r / 2; ++i) {
            int u = rnd(2 * r) - r, v = rnd(2 * r) - r;
            if (u * u + v * v > r * r)
                continue;
            int k = qBound(1, 3 - (2 * v + u) / r + rnd(3) - 1, 5);
            box(x + u, y + v, 2 + rnd(2), 1 + rnd(2), pal[k]);
            if (k > 1)
                box(x + u - 1, y + v + 1, 2, 1, pal[k - 1]);
        }
    }
    void tree(int id, const Leaves &pal, bool pine, bool fruit) {
        at(id);
        shadow(3, 76, 60, 19);
        shadow(12, 81, 40, 12);
        for (int j = 0; j < 33; ++j) {
            int w = 6 + qMax(0, j - 25);
            box(32 - w, 57 + j, w * 2, 1, 0x3b302c);
            box(33 - w, 57 + j, w, 1, 0x8b5333);
            box(34 - w, 57 + j, 2, 1, 0xc48948);
            box(35, 57 + j, w - 5, 1, 0x5d3a2a);
        }
        for (int k = -1; k <= 1; k += 2)
            for (int i = 0; i < 4; ++i)
                line(31 + i, 77, 31 + i + k * 17, 59, i == 2 ? 0xa76a39 : 0x493126);
        if (pine) {
            for (int j = 0; j < 5; ++j) {
                int w = 28 - j * 5, y = 72 - j * 13;
                for (int x = -w; x <= w; x += 6)
                    tuft(30 + x * 9 / 10, y - abs(x) / 3, 5, pal);
                for (int i = 0; i < 19; ++i) {
                    int d = w * (21 - i) / 21;
                    box(32 - d, y - i - 3, 2 * d, 1, pal[1 + i / 6]);
                    for (int x = -d; x < d; x += 3)
                        box(32 + x, y - i - 5 + rnd(5), 2, 3, pal[qBound(1, 3 - x / 8 + rnd(2), 5)]);
                }
            }
        } else {
            oval(4, 14, 56, 61, pal[0]);
            for (auto center : {QPoint(32, 65),
                                {19, 61},
                                {45, 60},
                                {12, 51},
                                {52, 48},
                                {33, 49},
                                {21, 43},
                                {43, 35},
                                {13, 33},
                                {30, 30},
                                {21, 22},
                                {36, 14}})
                tuft(center.x(), center.y(), 11 + rnd(2), pal);
            if (fruit)
                for (auto f : {QPoint(14, 48), {42, 22}, {38, 50}, {26, 31}, {49, 55}, {21, 62}, {35, 13}}) {
                    oval(f.x(), f.y(), 5, 6, 0x742933);
                    box(f.x(), f.y(), 4, 4, 0xe43929);
                    box(f.x() + 1, f.y(), 2, 1, 0xffb852);
                }
        }
    }
    void flowers(int x, int y, Ink c) {
        line(x, y, x + 1, y + 5, 0x357344);
        line(x - 3, y + 2, x, y + 5, 0x447a37);
        box(x - 2, y, 5, 2, 0x714545);
        box(x - 1, y - 2, 3, 5, c);
        box(x - 2, y - 1, 5, 2, c);
        box(x, y, 2, 1, 0xffb12f);
    }
    void ground() {
        static const Ink base[] = {0, 0x90be5b, 0x72a94f, 0xe4bd7d, 0x4ba7c1, 0xbcb3a1, 0xf1d493, 0xb5794b};
        static const Ink lo[] = {0, 0x81b251, 0x60994d, 0xd9ac71, 0x4398b7, 0x8e857a, 0xe2bf80, 0x76412d};
        static const Ink hi[] = {0, 0xa4ca63, 0x8cba54, 0xf0d094, 0x73c9d2, 0xe4deca, 0xf8e1a5, 0xe6ab66};
        for (int i = 1; i <= 7; ++i) {
            at(i);
            box(0, 0, 32, 32, base[i]);
            for (int n = 0; n < 130; ++n) {
                int x = rnd(31), y = rnd(32);
                box(x, y, 1 + rnd(2), 1, rnd(3) ? lo[i] : hi[i]);
            }
            if (i <= 2)
                for (int n = 0; n < 8; ++n) {
                    int x = rnd(27) + 2, y = rnd(28) + 2;
                    line(x - 1, y - 1, x, y + 1, lo[i]);
                    box(x + 1, y - 1, 1, 2, hi[i]);
                }
            if (i == 4)
                for (int j = 0; j < 5; ++j) {
                    int x = rnd(21), y = rnd(29) + 1;
                    box(x, y, 7, 1, 0x85d6dc);
                    box(x + 5, y - 1, 5, 1, 0xb0e2d6);
                    box(x + 3, y + 1, 6, 1, 0x3d96b6);
                }
            if (i == 5 || i == 7)
                for (int y = 0; y < 32; y += 8) {
                    box(0, y, 32, 1, lo[i]);
                    box(0, y + 1, 32, 1, hi[i]);
                    if (i == 5)
                        for (int x = (y / 8 % 2) * 8; x < 32; x += 16) {
                            box(x, y, 1, 8, lo[i]);
                            box(x + 1, y + 1, 1, 6, hi[i]);
                            box(x + 1, y + 7, 1, 1, lo[i]);
                        }
                }
        }
        at(8);
        for (int i = 0; i < 45; ++i) {
            int x = rnd(26) + 3, y = rnd(24) + 6;
            line(x - 2, y - 3, x, y, 0x539440);
            line(x + 2, y - 5, x + 1, y, 0x6ea43c);
            box(x, y - 3, 1, 2, 0xd4df63);
        }
        for (int i = 9; i < 13; ++i) {
            at(i);
            for (int n = 0; n < 8; ++n)
                flowers(4 + rnd(23), 3 + rnd(22),
                        i == 9    ? 0xfffbe7
                        : i == 10 ? 0xff687b
                        : i == 11 ? 0xbeb4ff
                                  : 0xffea53);
        }
        at(13);
        for (int x : {4, 14, 20}) {
            int y = 4 + rnd(12);
            box(x + 3, y + 4, 4, 7, 0x795040);
            box(x + 3, y + 5, 3, 5, 0xffefa9);
            oval(x, y, 10, 7, 0x89343a);
            oval(x + 1, y, 8, 5, 0xf55735);
            box(x + 2, y + 2, 2, 1, 0xffffff);
        }
        at(14);
        rock(2, 17, 9, 7);
        rock(13, 8, 6, 5);
        rock(23, 22, 6, 5);
        at(15);
        for (auto a : {QPoint(2, 3), {15, 12}, {1, 19}}) {
            oval(a.x(), a.y() + 2, 15, 8, 0x226356);
            oval(a.x(), a.y(), 14, 8, 0x74b44c);
            box(a.x() + 3, a.y() + 1, 6, 1, 0xc5da61);
        }
        flowers(21, 11, 0xffabd9);
    }
    void wood(int x, int y, int w, int h) {
        frame(x, y, w, h, 0x4b332d, 0xa96739);
        box(x + 1, y + 1, w - 2, 1, 0xf2bf74);
        box(x + 1, y + 2, 1, h - 3, 0xd99751);
        box(x + w - 3, y + 2, 2, h - 3, 0x7b462d);
        box(x + 1, y + h - 2, w - 2, 1, 0x734330);
    }
    void objects() {
        for (int i : {16, 17}) {
            at(i);
            shadow(1, 18, 31, 12);
            tuft(10, 18, 9, green);
            tuft(21, 16, 9, green);
            tuft(13, 11, 8, green);
            if (i == 17)
                for (int x : {5, 9, 15, 20, 25})
                    flowers(x, 7 + rnd(12), 0xff5455);
        }
        at(18);
        rock(3, 8, 26, 21);
        rock(17, 17, 14, 13);
        at(19);
        shadow(1, 22, 30, 9);
        wood(6, 9, 20, 19);
        oval(4, 5, 24, 13, 0x54362c);
        oval(6, 6, 20, 10, 0xf1c46d);
        oval(10, 8, 12, 6, 0xbd7639);
        oval(12, 9, 7, 4, 0xe8af59);
        at(20);
        shadow(2, 23, 29, 8);
        wood(5, 6, 22, 22);
        for (int x = 9; x < 26; x += 5)
            box(x, 9, 1, 18, 0x81442e);
        for (int y : {10, 21}) {
            frame(4, y, 24, 4, 0x343447, 0x7c8392);
            box(7, y + 1, 7, 1, 0xc7d3cf);
        }
        oval(5, 2, 22, 9, 0x583528);
        oval(6, 3, 20, 7, 0xe3ac66);
        oval(8, 4, 16, 5, 0x975934);
        at(21);
        shadow(1, 23, 31, 8);
        wood(2, 3, 28, 26);
        frame(5, 7, 22, 18, 0x593726, 0x905932);
        for (int n = 0; n < 4; ++n)
            line(5, 21 + n, 25, 7 + n, n == 0 ? 0xffcf85 : 0xd69352);
        at(22);
        shadow(4, 24, 24, 7);
        wood(12, 4, 7, 25);
        wood(2, 3, 28, 15);
        box(7, 9, 17, 2, 0x59342d);
        line(19, 7, 24, 10, 0x55302b);
        line(24, 10, 19, 13, 0x55302b);
        at(23);
        shadow(2, 22, 29, 9);
        wood(2, 7, 28, 21);
        frame(2, 5, 28, 12, 0x4a2732, 0xa93c2a);
        box(4, 7, 24, 2, 0xf27842);
        box(3, 15, 25, 2, 0x471f30);
        for (int x : {5, 23})
            frame(x, 5, 4, 22, 0x623223, 0xffc34e);
        frame(12, 13, 8, 8, 0x5e3325, 0xffdc63);
        box(15, 15, 2, 4, 0x462b30);
        at(24);
        shadow(0, 22, 32, 8);
        wood(-5, 7, 42, 6);
        wood(-5, 17, 42, 6);
        wood(12, 3, 8, 24);
        at(25);
        shadow(7, 23, 20, 8);
        wood(11, 3, 10, 25);
        wood(10, 2, 12, 7);
        at(26);
        wood(13, -4, 7, 40);
        wood(11, 7, 10, 17);
        wood(10, 6, 12, 7);
        at(27);
        box(0, 4, 32, 26, 0x4d4950);
        for (int y = 6; y < 30; y += 8)
            for (int x = 0; x < 32; x += 16)
                frame(x, y, 16, 8, 0x69636a, y == 6 ? 0xc4bca8 : 0x928c87);
        for (int id = 28; id <= 30; ++id) {
            at(id);
            for (int x = 0; x < 32; x += 8) {
                wood(x, -4, 8, 40);
                box(x + 3, 6, 2, 2, 0x6b4232);
                box(x + 3, 25, 2, 2, 0x6b4232);
            }
            if (id != 29) {
                int y = id == 28 ? 0 : 19;
                wood(-5, y + 2, 42, 8);
                wood(12, y, 8, 13);
            }
        }
        at(31);
        for (int y = 0; y < 32; y += 8) {
            box(0, y, 32, 8, 0x64595b);
            box(0, y, 32, 5, 0xc9bb9f);
            box(0, y, 32, 1, 0xffedc4);
        }
        tree(32, green, false, false);
        tree(34, blue, true, false);
        tree(36, green, false, true);
        tree(38, gold, false, false);
    }
    void window(int x, int y) {
        wood(x, y, 25, 31);
        frame(x + 3, y + 3, 19, 23, 0x3d2c3a, 0x50758b);
        for (int j : {4, 15})
            for (int i : {4, 13}) {
                box(x + i, y + j, 7, 8, 0x8ec4cc);
                line(x + i, y + j + 7, x + i + 6, y + j, 0xfff7ce);
            }
        box(x + 11, y + 2, 3, 25, 0x57332c);
        box(x + 2, y + 13, 20, 2, 0x57332c);
        wood(x - 2, y + 25, 29, 6);
    }
    void house(int id, bool red) {
        at(id);
        shadow(8, 137, 151, 23);
        box(9, 61, 142, 91, 0x402c30);
        box(12, 63, 136, 86, 0xefca8d);
        for (int y = 72; y < 150; y += 6) {
            box(13, y, 135, 1, 0xd59962);
            box(13, y + 1, 135, 1, 0xffe3a4);
        }
        for (int x : {11, 53, 100, 142})
            wood(x, 73, 7, 78);
        wood(10, 83, 140, 8);
        wood(10, 135, 140, 7);
        for (int x = 11; x < 147; x += 14)
            frame(x, 142, 13, 9, 0x655352, 0xa79075);
        for (int x : {23, 112}) {
            window(x, 99);
            wood(x - 2, 127, 30, 10);
            for (int i = 0; i < 5; ++i)
                tuft(x + i * 5 + 2, 127, 5, green);
            for (int i = 0; i < 5; ++i)
                flowers(x + i * 5 + 3, 122 + rnd(4), i % 2 ? 0xff5e68 : 0xffffdc);
        }
        wood(62, 94, 36, 58);
        frame(66, 99, 28, 53, 0x402430, 0x633734);
        for (int x = 68; x < 94; x += 5)
            wood(x, 101, 5, 49);
        frame(72, 105, 16, 14, 0x432b2e, 0xffcd65);
        box(79, 105, 2, 13, 0x562e2a);
        box(72, 111, 16, 2, 0x562e2a);
        for (int y : {121, 141})
            box(68, y, 11, 3, 0x352d38);
        oval(86, 126, 5, 5, 0x402433);
        oval(86, 126, 4, 4, 0xffd24a);
        frame(61, 150, 38, 6, 0x67505a, 0xcbb89b);
        frame(57, 155, 46, 5, 0x67505a, 0xdbc8ac);
        const Ink roof = red ? 0xbb4c36 : 0x456692, dark = red ? 0x713036 : 0x33395c,
                  sun = red ? 0xf9864a : 0x79acc4, mid = red ? 0xe9653c : 0x6184ac;
        for (int y = 14; y < 84; ++y) {
            int x = (83 - y) / 5;
            box(x, y, 160 - 2 * x, 1, 0x4b2b30);
            box(x + 2, y, 156 - 2 * x, 1,
                (y % 8 == 0)   ? dark
                : (y % 8 == 1) ? sun
                : (y % 8 <= 4) ? mid
                               : roof);
            for (int j = 16 - (y / 8 % 2) * 6; j < 158 - x; j += 12)
                if (j > x + 1) {
                    box(j, y, 1, 1, dark);
                    if (y % 8 > 1)
                        box(j + 1, y, 1, 1, sun);
                }
        }
        wood(11, 11, 138, 7);
        box(13, 11, 134, 3, sun);
        wood(0, 80, 160, 7);
        for (int x : {4, 146})
            wood(x, 84, 10, 8);
        for (int j = 0; j < 4; ++j)
            frame(116, j * 8 + 4, 19, 9, 0x603d36, 0xb17c62);
        frame(113, 1, 25, 8, 0x553039, 0xe6bf8c);
        for (int i = 0; i < 32; ++i) {
            box(80 - i, 28 + i, 1 + 2 * i, 1, 0xffd895);
            box(80 - i, 59 + i, 1 + 2 * i, 1, 0xf2be78);
            box(80 - i, 58, 1 + 2 * i, 27, 0xeec185);
        }
        for (int d : {-1, 1}) {
            wood(77 + 22 * d, 57, 7, 32);
            for (int n = 0; n < 13; ++n)
                line(80, 21 + n, 80 + d * 35, 53 + n,
                     n == 0 || n == 12 ? 0x472937
                     : n < 3           ? sun
                     : n < 8           ? mid
                                       : dark);
        }
        wood(76, 36, 8, 48);
        wood(54, 81, 52, 8);
        window(68, 51);
    }
    void extras() {
        at(61);
        shadow(1, 46, 62, 17);
        oval(5, 28, 54, 34, 0x53494a);
        for (int j = 0; j < 3; ++j)
            for (int i = 0; i < 5; ++i)
                frame(6 + i * 10, 32 + j * 8 + (i == 0 || i == 4 ? 0 : 4), 11, 9, 0x695c54, 0xb1a48e);
        oval(5, 25, 53, 20, 0x594e4c);
        oval(6, 25, 51, 18, 0xe8d6af);
        oval(11, 27, 41, 12, 0x3f4a59);
        oval(15, 32, 34, 6, 0x5eadbb);
        wood(9, 12, 6, 26);
        wood(49, 12, 6, 26);
        wood(12, 20, 39, 5);
        box(33, 23, 1, 11, 0x573731);
        for (int i = 0; i < 17; ++i)
            box(11 - i / 2, 1 + i, 42 + i, 1, i % 4 ? 0xb95237 : 0x782f34);
        wood(2, 17, 60, 5);
        at(63);
        shadow(7, 56, 21, 7);
        frame(13, 14, 6, 46, 0x303144, 0x636271);
        frame(9, 53, 14, 8, 0x3e3443, 0x655a57);
        frame(8, 7, 16, 20, 0x382c36, 0xf6a240);
        box(10, 9, 11, 14, 0xffec8d);
        box(15, 7, 2, 19, 0x734839);
        box(7, 24, 18, 3, 0x3b3140);
        for (int i = 0; i <= 7; ++i)
            box(15 - i, 2 + i, 2 + 2 * i, 1, 0x3b3443);
        for (int i : {77, 78, 79}) {
            at(i);
            box(0, 0, 32, 32, 0x935739);
            for (int x : {0, 16})
                for (int y : {0, 16}) {
                    oval(x, y, 16, 16, 0xb37746);
                    tuft(x + 7, y + 7, 6, green);
                    if (i == 78)
                        oval(x + 4, y + 5, 8, 7, 0xff6331);
                    if (i == 79)
                        flowers(x + 8, y + 4, 0xffdb5b);
                }
        }
        for (int id : {85, 86, 87, 133, 134, 135, 136, 137, 138}) {
            at(id);
            Ink base = id == 85    ? 0x473949
                       : id == 86  ? 0xa34b41
                       : id == 87  ? 0x5a7594
                       : id < 136  ? 0xd7bc88
                       : id == 136 ? 0x714136
                       : id == 137 ? 0x7f8798
                                   : 0xe4d7af;
            box(0, 0, 32, 32, base);
            for (int j = 0; j < 32; j += 8) {
                box(0, j, 32, 1, QColor::fromRgb(base).darker(125).rgb());
                box(0, j + 1, 32, 1, QColor::fromRgb(base).lighter(115).rgb());
            }
            if (id == 86 || id == 87)
                for (int n = 0; n < 4; ++n)
                    line(n * 8, 0, n * 8 + 7, 7, 0xe6c480);
        }
        at(93);
        window(3, 0);
        at(94);
        wood(2, 3, 28, 28);
        wood(6, 7, 20, 9);
        wood(6, 17, 20, 9);
        at(95);
        wood(5, 1, 22, 29);
        box(6, 5, 20, 16, 0xb73f38);
        wood(4, 17, 24, 6);
        at(101);
        wood(0, 0, 64, 60);
        for (int y = 3; y < 59; y += 18) {
            box(4, y, 56, 15, 0x452a30);
            for (int x = 5; x < 59; x += 5) {
                box(x, y + 2, 4, 13, (x + y) % 3 == 0 ? 0x518388 : x % 2 ? 0xab5741 : 0xc18d50);
                box(x, y + 4, 4, 1, 0xf3cc81);
            }
        }
        at(103);
        wood(0, 0, 32, 64);
        frame(2, 4, 28, 20, 0x916951, 0xffefc6);
        frame(1, 21, 30, 39, 0x623343, 0x93505c);
        box(2, 22, 28, 6, 0xfecb95);
        at(117);
        wood(1, 4, 7, 56);
        wood(56, 4, 7, 56);
        wood(0, 1, 64, 45);
        wood(1, 44, 62, 7);
        for (int x : {13, 51}) {
            oval(x - 9, 16, 18, 14, 0x693f34);
            oval(x - 9, 15, 17, 12, 0xffe4b0);
        }
        at(119);
        wood(3, 6, 26, 26);
        frame(5, 10, 22, 19, 0x5c312d, 0xb6413e);
        at(127);
        wood(3, 0, 26, 24);
        wood(3, 23, 6, 8);
        wood(23, 23, 6, 8);
        for (int i = 139; i <= 143; ++i) {
            at(i);
            wood(7, 18, 18, 13);
            tuft(15, 12, 10, i % 2 ? blue : green);
            flowers(12, 9, (i % 2) ? 0xffdb7b : 0xff7594);
            if (i >= 141)
                flowers(20, 13, 0xffedc7);
        }
    }
    QImage generate() {
        p.setCompositionMode(QPainter::CompositionMode_Source);
        p.fillRect(sheet.rect(), Qt::transparent);
        p.setCompositionMode(QPainter::CompositionMode_SourceOver);
        ground();
        objects();
        house(56, true);
        house(96, false);
        extras();
        p.end();
        return sheet;
    }
};
} // namespace
QImage villageTiles() {
    static const QImage tiles = PixelArt().generate();
    return tiles;
}

QImage sprite(int graphic, int direction, int step) {
    if (graphic == 4 || graphic == 5)
        return villageTiles().copy(Tiles::source(graphic == 4 ? 23 : 22));
    QImage result(32, 32, QImage::Format_ARGB32_Premultiplied);
    result.fill(Qt::transparent);
    if (!graphic)
        return result;
    QPainter p(&result);
    p.setPen(Qt::NoPen);
    p.setBrush(QColor(23, 30, 36, 92));
    p.drawEllipse(3, 25, 27, 7);
    if (graphic == 6) {
        p.setBrush(QColor(43, 46, 92));
        p.drawEllipse(1, 7, 30, 23);
        p.setBrush(QColor(77, 147, 213));
        p.drawEllipse(3, 8, 26, 19);
        p.fillRect(9, 10, 7, 3, QColor(149, 239, 255));
        for (int x : {10, 20})
            p.fillRect(x, 17, 3, 5, QColor(20, 34, 68));
        return result;
    }
    static const char *rows[] = {
        "     ######     ", "   ##hHhhhH##   ", "  #hHHHhhhhhh#  ", " #hHHhhhHhhhhh# ",
        " #hhHhhhHhhshh# ", " #hhhsshhhhshs# ", " #hssffssfffs#  ", " #sf#ffcff#ff#  ",
        "  #f#ffcff#ff#  ", "  #cffffffffc#  ", "   ##cccccc##   ", "  #bBbyyyyBbB#  ",
        "  #BBbbyybbBB#  ", "  #ff#bbbb#ff#  ", "   ##w####w##   ", "    ##    ##    "};
    Ink colors[] = {0x352639,
                    graphic == 2   ? 0xf2ae4fU
                    : graphic == 1 ? 0xb95337U
                                   : 0x654477U,
                    graphic == 2   ? 0xffe68cU
                    : graphic == 1 ? 0xff9250U
                                   : 0xc88bbbU,
                    graphic == 2 ? 0x995335U : 0x682f3bU,
                    0xffdaa0,
                    0xe9a06f,
                    graphic == 2   ? 0x376198U
                    : graphic == 1 ? 0xb63e45U
                                   : 0x41804eU,
                    graphic == 2   ? 0x78bdd8U
                    : graphic == 1 ? 0xf67354U
                                   : 0x92c763U,
                    0xffdf68,
                    0x854e37};
    const QByteArray keys = "#hHsfcbByw";
    for (int y = 0; y < 16; ++y)
        for (int x = 0; x < 16; ++x) {
            char c = rows[y][x];
            if (direction == 3 && y >= 6 && y <= 10 && x >= 3 && x <= 12)
                c = y == 10 ? 's' : 'h';
            if (direction == 1 && y >= 7 && y <= 8 && x == 10)
                c = 'f';
            if (direction == 2 && y >= 7 && y <= 8 && x == 4)
                c = 'f';
            auto index = keys.indexOf(c);
            if (index >= 0)
                p.fillRect(2 * x, y * 2 - (step && y >= 14 && (x < 8) == (step == 1) ? 2 : 0), 2, 2,
                           QColor::fromRgb(colors[index]));
        }
    return result;
}
} // namespace rpg
