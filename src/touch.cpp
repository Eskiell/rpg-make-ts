#include "touch.h"
#include "play.h"
#include <QGuiApplication>
#include <QMouseEvent>
#include <QTouchEvent>
#include <QWidget>
#include <QWindow>
#include <algorithm>
#include <cmath>
#include <utility>

namespace rpg {
namespace {
enum Control { Pad, Action, Cancel, Menu };
constexpr int MouseId = -1;

// The editor preview, painting and hit testing all use the same logical coordinates.
struct Layout {
    qreal scale;
    std::array<QPointF, 4> centers;
    static constexpr std::array<qreal, 4> radii{66, 34, 29, 25};

    Layout(QRect area, const TouchSettings &settings) {
        const qreal gap = qMin<qreal>(settings.inset, qMin(area.width(), area.height()) * .14);
        const QRectF inner = QRectF(area).adjusted(gap, gap, -gap, -gap);
        scale = qMin(1.25, qMin(area.width() / 640., area.height() / 340.)) * settings.size / 100.;
        scale = qMin(scale, qMin(inner.width() / 280., inner.height() / 132.));
        const auto at = [&](qreal x, qreal y, bool left) {
            return QPointF(left != settings.leftHanded ? inner.left() + x * scale : inner.right() - x * scale,
                           inner.bottom() - y * scale);
        };
        centers = {at(66, 66, true), at(34, 59, false), at(101, 29, false), at(98, 103, false)};
    }

    int hit(QPointF position) const {
        for (int i = Pad; i <= Menu; ++i)
            if (QLineF(centers[i], position).length() <= scale * radii[i])
                return i;
        return -1;
    }
};

QString direction(QPointF offset) {
    if (std::hypot(offset.x(), offset.y()) < 14.)
        return {};
    if (qAbs(offset.x()) > qAbs(offset.y()))
        return offset.x() > 0 ? "right" : "left";
    return offset.y() > 0 ? "down" : "up";
}

void drawPad(QPainter &p, bool dpad, QPointF stick) {
    const QColor edge("#ebf3ff"), active("#7df6db"), base("#13243f");
    const auto key = direction(stick);
    if (!dpad) {
        p.setBrush(base);
        p.setPen(QPen(edge, 2));
        p.drawEllipse(QPointF(), 65, 65);
    }
    for (const auto &dir : {"up", "right", "down", "left"}) {
        if (dpad) {
            p.setPen(QPen(dir == key ? active : edge, 2));
            p.setBrush(dir == key ? QColor("#1b766b") : base);
            p.drawRoundedRect(QRectF(-20, -65, 40, 44), 8, 8);
        }
        p.setPen(QPen(dir == key ? active : edge, 4, Qt::SolidLine, Qt::RoundCap, Qt::RoundJoin));
        p.drawPolyline(QPolygonF{{-8, -43}, {0, -51}, {8, -43}});
        p.rotate(90);
    }
    if (dpad) {
        p.setPen(Qt::NoPen);
        p.setBrush(base);
        p.drawRoundedRect(QRectF(-18, -18, 36, 36), 6, 6);
    } else {
        const auto travel = qMax(1., std::hypot(stick.x(), stick.y()) / 31.);
        p.setPen(QPen(edge, 2));
        p.setBrush(key.isEmpty() ? QColor("#51698a") : active);
        p.drawEllipse(stick / travel, 26, 26);
    }
}

void drawOverlay(QPainter &p, const QRect &area, const TouchSettings &settings,
                 const QHash<int, int> &contacts, QPointF stick) {
    if (area.isEmpty())
        return;
    const Layout layout(area, settings);
    p.save();
    p.setRenderHint(QPainter::Antialiasing);
    p.setOpacity(settings.opacity / 100.);
    for (int i = Pad; i <= Menu; ++i) {
        p.save();
        p.translate(layout.centers[i]);
        p.scale(layout.scale, layout.scale);
        if (i == Pad) {
            drawPad(p, settings.dpad, stick);
        } else {
            const bool down = std::find(contacts.cbegin(), contacts.cend(), i) != contacts.cend();
            const auto radius = layout.radii[i] - 1.5;
            const QColor accent(i == Action ? "#7df6db" : i == Cancel ? "#ffbb94" : "#abcaff");
            const QColor base("#13243f");
            p.setPen(QPen(accent, 3));
            p.setBrush(down ? accent : base);
            p.drawEllipse(QPointF(), radius, radius);
            p.setPen(QPen(down ? base : accent, 3));
            if (i == Menu && settings.menu == "i") {
                p.setBrush(Qt::NoBrush);
                p.drawRoundedRect(QRectF(-11, -7, 22, 18), 4, 4);
                p.drawArc(QRectF(-5, -13, 10, 12), 0, 180 * 16);
                p.drawLine(-7, 2, 7, 2);
            } else {
                auto font = p.font();
                font.setBold(true);
                font.setPixelSize(i == Action ? 28 : 23);
                p.setFont(font);
                p.drawText(QRectF(-30, -30, 60, 60), Qt::AlignCenter,
                           i == Action   ? "A"
                           : i == Cancel ? "B"
                                         : "M");
            }
        }
        p.restore();
    }
    p.restore();
}
} // namespace

bool isMobile(const Project &project) {
    return mobilePlatform(project.distribution.platform);
}

QString touchPrompt(QString text, const TouchSettings &settings) {
    // Match the starter Input bindings, including aliases for confirm and cancel.
    const auto label = [&](const QStringList &keys, QString fallback) -> QString {
        if (keys.contains(settings.action))
            return "A";
        if (keys.contains(settings.cancel))
            return "B";
        if (keys.contains(settings.menu))
            return settings.menu == "i" ? "Bag" : "M";
        return fallback;
    };
    text.replace("{confirm}", label({"return", "enter", "space", "z"}, "Confirm"));
    text.replace("{cancel}", label({"esc", "x"}, "Cancel"));
    text.replace("{menu}", label({"i"}, "Menu"));
    return text;
}

void drawTouchControls(QPainter &painter, const QRect &area, const TouchSettings &settings) {
    drawOverlay(painter, area, settings, {}, {});
}

TouchControls::TouchControls(QWidget *view, const Project &project)
    : canvas(isMobile(project) ? view : nullptr), settings(project.distribution.touch) {
    if (!canvas)
        return;
    canvas->setAttribute(Qt::WA_AcceptTouchEvents);
    canvas->installEventFilter(this);
    connect(qGuiApp, &QGuiApplication::applicationStateChanged, this, [this](Qt::ApplicationState state) {
        if (state != Qt::ApplicationActive)
            clear();
    });
}

QRect TouchControls::safeArea() const {
    auto area = canvas->contentsRect();
#if QT_VERSION >= QT_VERSION_CHECK(6, 9, 0)
    // Window insets are relative to the entire screen, not a child gameplay canvas.
    const auto top = canvas->window();
    if (const auto window = top->windowHandle()) {
        auto safe = top->rect().marginsRemoved(window->safeAreaMargins());
        area &= safe.translated(-canvas->mapTo(top, QPoint()));
    }
#endif
    return area;
}

void TouchControls::paint(QPainter &p, const FrameRenderer &renderer) const {
    if (!canvas) {
        renderer.paint(p);
        return;
    }
    p.fillRect(canvas->rect(), QColor("#101b31"));
    const auto area = safeArea();
    if (area.isEmpty())
        return;
    QRect game({}, QSize(640, 480).scaled(area.size(), Qt::KeepAspectRatio));
    game.moveCenter(area.center());
    p.save();
    p.setWindow(0, 0, 640, 480);
    p.setViewport(game);
    p.setClipRect(p.window());
    renderer.paint(p);
    p.restore();
    drawOverlay(p, area, settings, contacts, stick);
}

QStringList TouchControls::takePressed() {
    return std::exchange(pressed, {});
}

QStringList TouchControls::held() const {
    QStringList keys;
    for (const int control : contacts) {
        const auto key = control == Pad      ? direction(stick)
                         : control == Action ? settings.action
                         : control == Cancel ? settings.cancel
                                             : settings.menu;
        if (!key.isEmpty() && !keys.contains(key))
            keys.append(key);
    }
    return keys;
}

void TouchControls::clear() {
    contacts.clear();
    pressed.clear();
    stick = {};
    if (canvas)
        canvas->update();
}

void TouchControls::release(int id) {
    if (contacts.value(id, -1) == Pad)
        stick = {};
    contacts.remove(id);
}

void TouchControls::point(int id, QPointF position, bool begin) {
    const auto area = safeArea();
    if (area.isEmpty())
        return;
    const Layout layout(area, settings);
    const auto previous = held();
    if (begin) {
        const int control = layout.hit(position);
        if (control < 0 ||
            (control == Pad && std::find(contacts.cbegin(), contacts.cend(), Pad) != contacts.cend()))
            return;
        contacts.insert(id, control);
    }
    // Capture only the control where this finger started. Sliding off A must never trigger B.
    const int control = contacts.value(id, -1);
    if (control == Pad)
        stick = (position - layout.centers[Pad]) / layout.scale;
    else if (control >= 0 && layout.hit(position) != control)
        release(id);
    for (const auto &key : held())
        if (!previous.contains(key) && !pressed.contains(key))
            pressed.append(key);
}

bool TouchControls::eventFilter(QObject *, QEvent *event) {
    switch (event->type()) {
    case QEvent::TouchBegin:
    case QEvent::TouchUpdate:
    case QEvent::TouchEnd:
        for (const auto &pt : static_cast<QTouchEvent *>(event)->points()) {
            if (pt.state() == QEventPoint::Released)
                release(pt.id());
            else if (pt.state() != QEventPoint::Stationary)
                point(pt.id(), pt.position(), pt.state() == QEventPoint::Pressed);
        }
        break;
    case QEvent::MouseButtonDblClick:
    case QEvent::MouseButtonPress:
    case QEvent::MouseMove:
    case QEvent::MouseButtonRelease: {
        // Allow playtesting on a desktop without a touchscreen.
        const auto mouse = static_cast<QMouseEvent *>(event);
        if (mouse->source() != Qt::MouseEventNotSynthesized ||
            (mouse->button() != Qt::LeftButton && !(mouse->buttons() & Qt::LeftButton)))
            return false;
        if (event->type() == QEvent::MouseButtonRelease)
            release(MouseId);
        else
            point(MouseId, mouse->position(), event->type() != QEvent::MouseMove);
        break;
    }
    case QEvent::TouchCancel:
        clear();
        break;
    case QEvent::Hide:
    case QEvent::Resize:
    case QEvent::WindowDeactivate:
    case QEvent::FocusOut:
#if QT_VERSION >= QT_VERSION_CHECK(6, 9, 0)
    case QEvent::SafeAreaMarginsChange:
#endif
        clear();
        return false;
    default:
        return false;
    }
    canvas->update();
    event->accept();
    return true;
}
} // namespace rpg
