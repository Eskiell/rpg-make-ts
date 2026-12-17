#include "play.h"
#include "dialogs.h"
#include <QElapsedTimer>
#include <QKeyEvent>
#include <QKeySequence>
#include <QTimer>

namespace rpg {
namespace {
int number(const QJsonValue &v, int low = -32768, int high = 32768) {
    return qRound(qBound(double(low), v.toDouble(), double(high)));
}
QRect rectangle(const QJsonArray &row) {
    return {number(row.at(1)), number(row.at(2)), number(row.at(3), 0), number(row.at(4), 0)};
}
void drawText(QPainter &p, const QJsonArray &row) {
    const auto rect = rectangle(row);
    auto font = p.font();
    int size = number(row.at(6), 1, 180);
    font.setPixelSize(size);
    const auto text = row.at(5).toString();
    int width = QFontMetrics(font).horizontalAdvance(text);
    if (width > rect.width())
        font.setPixelSize(qMax(1, size * rect.width() / width));
    p.setFont(font);
    p.setPen(QColor(row.at(8).toString()));
    auto align = row.at(7).toString();
    auto h = align == "left" ? Qt::AlignLeft : align == "right" ? Qt::AlignRight : Qt::AlignHCenter;
    p.drawText(rect, h | Qt::AlignVCenter, text);
}
void drawSprite(QPainter &p, const QJsonArray &row) {
    int size = number(row.at(4), 1, 2048);
    p.drawImage(QRect(number(row.at(2)), number(row.at(3)), size, size),
                sprite(number(row.at(1), 0, 6), number(row.at(5), 0, 3), number(row.at(6), 0, 2)));
}
} // namespace
void drawFrame(QPainter &p, const Project &project, const Tiles &tiles, const Frame &frame, double seconds) {
    const auto viewport = p.viewport().size();
    p.fillRect(QRect({}, viewport), QColor("#14172b"));
    for (int i = 0; i < frame.draws.size(); ++i) {
        auto row = frame.draws.at(i).toArray();
        auto type = row.at(0).toString();
        if (type == "map") {
            auto it = project.maps.constFind(row.at(1).toInt());
            if (it == project.maps.cend())
                continue;
            const QPoint origin(number(row.at(2)), number(row.at(3)));
            auto drawMap = [&](Tiles::Pass pass) {
                p.save();
                p.translate(-origin);
                tiles.draw(p, it.value(),
                           QRect(origin.x() / Tile, origin.y() / Tile, viewport.width() / Tile + 2,
                                 viewport.height() / Tile + 2),
                           Tile, -1, false, pass);
                p.restore();
            };
            drawMap(Tiles::Pass::Below);
            // Existing PHP projects emit map characters as consecutive sprites before any UI.
            while (i + 1 < frame.draws.size() && frame.draws.at(i + 1).toArray().at(0) == "sprite")
                drawSprite(p, frame.draws.at(++i).toArray());
            drawMap(Tiles::Pass::Above);
            auto fx = it->effects;
            // Older PHP sections send only the map and scroll coordinates.
            if (row.size() >= 12) {
                fx.fogOpacity = number(row.at(4), 0, 100);
                fx.fogZoom = number(row.at(5), 25, 400);
                fx.fogX = number(row.at(6), -200, 200);
                fx.fogY = number(row.at(7), -200, 200);
                fx.particles = row.at(8).toString();
                fx.count = number(row.at(9), 0, MapEffects::MaxParticles);
                fx.wind = number(row.at(10), -200, 200);
                fx.speed = number(row.at(11), 0, 300);
            }
            drawEffects(p, fx, origin, seconds);
        } else if (type == "sprite") {
            drawSprite(p, row);
        } else if (type == "rect") {
            QColor fill(row.at(5).toString());
            fill.setAlpha(number(row.at(6), 0, 255));
            int radius = number(row.at(7), 0, 1024);
            auto outline = row.at(8).toString();
            p.setPen(outline.isEmpty() ? QPen(Qt::NoPen) : QPen(QColor(outline), 2));
            p.setBrush(fill);
            p.drawRoundedRect(rectangle(row), radius, radius);
        } else if (type == "text")
            drawText(p, row);
    }
}

namespace {
class PlayWindow final : public QDialog {
    const Project &project;
    Tiles tiles;
    PhpSession php;
    QTimer timer;
    QElapsedTimer elapsed;
    int mapId = 0;
    QImage previous;
    QString transition;
    qint64 transitionStart = 0;
    int duration = 0;
    QStringList pressed, held;
    Frame frame;
    ScriptError scriptError;
    static QString keyName(QKeyEvent *e) {
        return QKeySequence(e->key()).toString(QKeySequence::PortableText).toLower();
    }
    void keyPressEvent(QKeyEvent *e) override {
        if (e->isAutoRepeat())
            return;
        if (scriptError) {
            reject();
            return;
        }
        auto key = keyName(e);
        held.removeAll(key);
        held.append(key);
        pressed.append(key);
    }
    void keyReleaseEvent(QKeyEvent *e) override {
        if (!e->isAutoRepeat())
            held.removeAll(keyName(e));
    }
    void focusOutEvent(QFocusEvent *e) override {
        held.clear();
        pressed.clear();
        QDialog::focusOutEvent(e);
    }
    QImage snapshot() const {
        QImage image(size(), QImage::Format_ARGB32_Premultiplied);
        QPainter painter(&image);
        drawFrame(painter, project, tiles, frame, elapsed.elapsed() / 1000.);
        painter.end();
        return image;
    }
    void enterMap(const Frame &next) {
        for (const auto &command : next.draws) {
            const auto row = command.toArray();
            if (row.at(0) != "map")
                continue;
            const int id = row.at(1).toInt();
            if (id == mapId || !project.maps.contains(id))
                return;
            const auto &fx = project.maps.constFind(id)->effects;
            transition = row.size() >= 14 ? row.at(12).toString() : fx.transition;
            duration = row.size() >= 14 ? number(row.at(13), 100, 5000) : fx.duration;
            if (transition != "instant" && MapEffects::Transitions.contains(transition)) {
                previous = snapshot();
                transitionStart = elapsed.elapsed();
            }
            mapId = id;
            return;
        }
    }
    void tick() {
        // Hold game logic and discard taps during the transition, keeping held movement keys.
        if (!previous.isNull()) {
            pressed.clear();
            if (elapsed.elapsed() - transitionStart < duration) {
                update();
                return;
            }
            previous = {};
        }
        Frame next;
        scriptError = php.frame(next, pressed, held);
        if (!scriptError && !next.finished)
            enterMap(next);
        frame = std::move(next);
        pressed.clear();
        if (scriptError || frame.finished)
            timer.stop();
        if (frame.finished) {
            accept();
            return;
        }
        update();
    }
    void paintEvent(QPaintEvent *) override {
        QPainter p(this);
        if (scriptError) {
            p.fillRect(rect(), QColor("#231b2f"));
            p.setPen(Qt::white);
            p.drawText(rect().adjusted(28, 28, -28, -55), Qt::AlignLeft | Qt::TextWordWrap,
                       "Script error\n\n" + scriptError.describe(project.scripts));
            p.drawText(rect().adjusted(28, 0, -28, -22), Qt::AlignBottom, "Press any key to return.");
            return;
        }
        if (!previous.isNull()) {
            const double progress = double(elapsed.elapsed() - transitionStart) / duration;
            drawTransition(p, previous, snapshot(), transition, progress);
        } else {
            drawFrame(p, project, tiles, frame, elapsed.elapsed() / 1000.0);
        }
    }

  public:
    ScriptError error() const { return scriptError; }
    PlayWindow(QWidget *parent, const Project &p) : QDialog(parent), project(p), tiles(p) {
        setWindowTitle(parent ? p.title + " — Playtest" : p.title);
        setObjectName("playtest");
        setFixedSize(640, 480);
        scriptError = php.start(project);
        if (scriptError)
            return;
        connect(&timer, &QTimer::timeout, this, &PlayWindow::tick);
        elapsed.start();
        timer.setTimerType(Qt::PreciseTimer);
        timer.start(16);
        QTimer::singleShot(0, this, &PlayWindow::tick);
    }
};
} // namespace
ScriptError playtest(QWidget *parent, const Project &project) {
    PlayWindow window(parent, project);
    window.exec();
    return window.error();
}
} // namespace rpg
