#include "art.h"
#include <QPainterPath>
#include <QRandomGenerator>
#include <cmath>

namespace rpg {
namespace {
// A periodic noise field lets the mist scroll across texture edges without a seam.
QImage mist() {
    constexpr int size = 512;
    QImage texture(size, size, QImage::Format_ARGB32_Premultiplied);
    QRandomGenerator random(6127);
    std::array<double, 64 * 64> noise;
    for (auto &value : noise)
        value = random.generateDouble();
    auto smooth = [](double t) { return t * t * (3 - 2 * t); };
    auto sample = [&](double x, double y, int period) {
        const int ix = int(x), iy = int(y);
        auto at = [&](int u, int v) { return noise[(v % period) * 64 + u % period]; };
        const double a = smooth(x - ix), b = smooth(y - iy);
        return std::lerp(std::lerp(at(ix, iy), at(ix + 1, iy), a),
                         std::lerp(at(ix, iy + 1), at(ix + 1, iy + 1), a), b);
    };
    for (int y = 0; y < size; ++y) {
        auto *line = reinterpret_cast<QRgb *>(texture.scanLine(y));
        for (int x = 0; x < size; ++x) {
            double density = 0, weight = 0.52;
            for (int n = 4; n <= 64; n *= 2) {
                density += weight * sample(double(x * n) / size, double(y * n) / size, n);
                weight *= 0.55;
            }
            int alpha = qRound(245 * smooth(qBound(0., (density - .2) * 1.45, 1.)));
            line[x] = qPremultiply(qRgba(224, 238, 251, alpha));
        }
    }
    return texture;
}

struct Particle {
    double x, y, depth, phase;
};
const auto &particles() {
    static const auto seeds = [] {
        QRandomGenerator random(3107);
        std::array<Particle, MapEffects::MaxParticles> result;
        for (auto &seed : result)
            seed = {random.generateDouble(), random.generateDouble(), .45 + .55 * random.generateDouble(),
                    6.283 * random.generateDouble()};
        return result;
    }();
    return seeds;
}

double wrap(double value, int extent) {
    const auto period = extent + 48;
    return value - period * std::floor(value / period) - 24;
}

void drawParticles(QPainter &p, const MapEffects &fx, QRect bounds, QPoint scroll, double seconds) {
    const auto &kind = fx.particles;
    if (kind == "none" || !fx.count)
        return;
    const double t = seconds * fx.speed / 100.;
    const bool rain = kind == "rain", snow = kind == "snow", leaves = kind == "leaves";
    const bool embers = kind == "embers", flies = kind == "fireflies";
    if (!rain && !snow && !leaves && !embers && !flies)
        return;

    p.setRenderHint(QPainter::Antialiasing);
    const double fall = rain ? 420 : snow ? 56 : leaves ? 74 : embers ? -65 : 0;
    for (int i = 0; i < qMin(fx.count, MapEffects::MaxParticles); ++i) {
        const auto &seed = particles()[i];
        const double z = seed.depth;
        const double phase = seed.phase + t * (.8 + z);
        double x = seed.x * (bounds.width() + 48) + (fx.wind * t - scroll.x()) * z;
        double y = seed.y * (bounds.height() + 48) + (fall * t - scroll.y()) * z;
        if (!rain)
            x += (snow ? 10 : 20) * std::sin(phase) + 6 * std::sin(phase * .41);
        if (flies)
            y += 16 * std::cos(phase * .71) + 8 * std::sin(phase * 1.3);
        const QPointF at(wrap(x, bounds.width()), wrap(y, bounds.height()));
        if (rain) {
            p.setPen(QPen(QColor(193, 227, 255, qRound(186 * z)), .6 + z, Qt::SolidLine, Qt::RoundCap));
            p.drawLine(at, at - QPointF(fx.wind, fall) * (.033 * z));
        } else if (snow) {
            p.setPen(Qt::NoPen);
            p.setBrush(QColor(246, 251, 255, qRound(250 * z)));
            p.drawEllipse(at, 2.5 * z, 2.5 * z);
        } else if (leaves) {
            p.save();
            p.translate(at);
            p.rotate(58 * std::sin(phase * 1.45) + 20);
            p.scale(z, z * (.2 + .8 * std::abs(std::cos(phase * 2))));
            p.setPen(QPen(QColor("#854321"), .8));
            p.setBrush(i % 2 ? QColor("#e88032") : QColor("#f8bc45"));
            p.drawEllipse(QRectF(-5, -2, 10, 4));
            p.drawLine(-5, 0, -1, 0);
            p.restore();
        } else {
            const double pulse = .6 + .4 * std::sin(phase * 1.7);
            const double radius = (embers ? 7 : 11) * z;
            QColor glow = embers ? QColor("#ff7227") : QColor("#efff55");
            QRadialGradient halo(at, radius);
            glow.setAlphaF(.78 * pulse);
            halo.setColorAt(0, glow);
            glow.setAlpha(0);
            halo.setColorAt(1, glow);
            p.setPen(Qt::NoPen);
            p.setBrush(halo);
            p.drawEllipse(at, radius, radius);
            p.setBrush(QColor(255, 255, 194, qRound(255 * pulse)));
            p.drawEllipse(at, 2 * z, 2 * z);
        }
    }
}
} // namespace

void drawEffects(QPainter &p, const MapEffects &fx, QPoint scroll, double seconds) {
    if (fx.fogOpacity == 0 && fx.particles == "none")
        return;
    p.save();
    const auto bounds = p.window();
    if (fx.fogOpacity > 0) {
        static const QImage builtIn = mist();
        QBrush fog(fx.fogTexture.isNull() ? builtIn : fx.fogTexture);
        const double scale = fx.fogZoom / 100.;
        QTransform transform;
        transform.translate(seconds * fx.fogX - scroll.x() * .7, seconds * fx.fogY - scroll.y() * .7);
        transform.scale(scale, scale);
        fog.setTransform(transform);
        p.setRenderHint(QPainter::SmoothPixmapTransform);
        p.setOpacity(fx.fogOpacity / 100.);
        p.fillRect(bounds, fog);
        p.setOpacity(1.);
    }
    drawParticles(p, fx, bounds, scroll, seconds);
    p.restore();
}

void drawTransition(QPainter &p, const QImage &from, const QImage &to, const QString &type, double progress) {
    p.save();
    const double t = qBound(0., progress, 1.);
    const auto rect = to.rect();
    if (type == "fade" || type == "white") {
        p.drawImage(0, 0, t < .5 ? from : to);
        p.setOpacity(1. - std::abs(2 * t - 1.));
        p.fillRect(rect, type == "white" ? Qt::white : Qt::black);
    } else {
        p.drawImage(0, 0, from);
        if (type == "crossfade") {
            p.setOpacity(t);
        } else if (type == "wipe") {
            p.setClipRect(0, 0, qRound(rect.width() * t), rect.height());
        } else if (type == "iris") {
            const auto radius = .5 * std::hypot(rect.width(), rect.height()) * t;
            QPainterPath circle;
            circle.addEllipse(QRectF(rect).center(), radius, radius);
            p.setClipPath(circle);
        }
        p.drawImage(0, 0, to);
    }
    p.restore();
}
} // namespace rpg
