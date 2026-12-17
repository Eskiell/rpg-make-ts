#include "dialogs.h"
#include <QtWidgets>

namespace rpg {
namespace {
class MapPreview final : public QWidget {
    const MapEffects &fx;
    QImage background, previous;
    QPoint origin;
    QTimer timer;
    QElapsedTimer clock;
    double seconds = 0;
    qint64 started = -1;
    bool playing = true;

    static QImage render(const Map &map, const Tiles &tiles, QPoint start, int graphic, QPoint &offset) {
        const QPoint focus =
            (map.bounds().contains(start) ? start : map.bounds().center()) * Tile + QPoint(16, 16);
        auto camera = [](int center, int extent, int width) {
            return extent < width ? (extent - width) / 2 : qBound(0, center - width / 2, extent - width);
        };
        offset = {camera(focus.x(), map.size.width() * Tile, 640),
                  camera(focus.y(), map.size.height() * Tile, 480)};
        QImage result(640, 480, QImage::Format_ARGB32_Premultiplied);
        result.fill(QColor("#14172b"));
        QPainter painter(&result);
        painter.translate(-offset);
        const QRect area(offset.x() / Tile, offset.y() / Tile, 22, 17);
        tiles.draw(painter, map, area, Tile, -1, false, Tiles::Pass::Below);
        tiles.events(painter, map, Tile, false, {-1, -1});
        if (map.bounds().contains(start))
            painter.drawImage(start * Tile, sprite(graphic));
        tiles.draw(painter, map, area, Tile, -1, false, Tiles::Pass::Above);
        painter.end();
        return result;
    }
    void paintEvent(QPaintEvent *) override {
        QPainter painter(this);
        painter.setWindow(0, 0, 640, 480);
        painter.setRenderHint(QPainter::SmoothPixmapTransform);
        if (started >= 0) {
            const double t = double(clock.elapsed() - started) / fx.duration;
            if (t < 1) {
                auto target = background;
                QPainter layer(&target);
                drawEffects(layer, fx, origin, seconds);
                layer.end();
                drawTransition(painter, previous, target, fx.transition, t);
                return;
            }
            started = -1;
        }
        painter.drawImage(0, 0, background);
        drawEffects(painter, fx, origin, seconds);
    }

  public:
    MapPreview(const Map &map, const Tiles &tiles, const Project &project, int id) : fx(map.effects) {
        setObjectName("mapPreview");
        setFixedSize(480, 360);
        background = render(map, tiles, id == project.startMap ? project.start : QPoint(-1, -1),
                            project.graphic, origin);
        previous = QImage(background.size(), background.format());
        previous.fill(Qt::black);
        for (auto it = project.maps.cbegin(); it != project.maps.cend(); ++it) {
            if (it.key() == id)
                continue;
            QPoint scroll;
            previous = render(it.value(), tiles, {-1, -1}, project.graphic, scroll);
            break;
        }
        clock.start();
        connect(&timer, &QTimer::timeout, this, [this] {
            if (playing)
                seconds = clock.elapsed() / 1000.;
            if (started >= 0 || (playing && (fx.fogOpacity || fx.particles != "none")))
                update();
        });
        timer.start(33);
    }
    void animate(bool enabled) { playing = enabled; }
    void previewEntry() {
        started = clock.elapsed();
        update();
    }
};
} // namespace

void addMapEffects(QFormLayout *settings, QHBoxLayout *body, Map &map, const Tiles &tiles,
                   const Project &project, int id) {
    auto &fx = map.effects;
    auto *preview = new MapPreview(map, tiles, project, id);
    auto *right = new QVBoxLayout;
    right->setContentsMargins(8, 0, 0, 0);
    body->addLayout(right);
    auto *bar = new QHBoxLayout;
    bar->addWidget(new QLabel("<b>Map preview</b>"));
    bar->addStretch();
    auto *animate = new QCheckBox("Animate");
    animate->setChecked(true);
    QObject::connect(animate, &QCheckBox::toggled, preview, &MapPreview::animate);
    bar->addWidget(animate);
    right->addLayout(bar);
    right->addWidget(preview);
    auto *hint = new QLabel("For custom fog, use a seamless PNG with transparency.");
    hint->setContentsMargins(0, 6, 0, 4);
    right->addWidget(hint);
    right->addStretch();
    auto spin = [preview](QString name, int &value, int low, int high, QString suffix = {}, int step = 1) {
        auto *box = new QSpinBox;
        box->setObjectName(name);
        box->setRange(low, high);
        box->setValue(value);
        box->setSingleStep(step);
        box->setSuffix(suffix);
        QObject::connect(box, &QSpinBox::valueChanged, preview, [preview, &value](int i) {
            value = i;
            preview->update();
        });
        return box;
    };
    auto group = [](QString title) {
        auto *form = new QFormLayout(new QGroupBox(title));
        form->setFieldGrowthPolicy(QFormLayout::AllNonFixedFieldsGrow);
        return form;
    };
    auto *fog = group("Fog");
    settings->addRow(fog->parentWidget());
    auto *opacity = spin("fogOpacity", fx.fogOpacity, 0, 100, "%", 5);
    opacity->setSpecialValueText("Off");
    auto *amount = new QSlider(Qt::Horizontal);
    amount->setRange(0, 100);
    amount->setValue(fx.fogOpacity);
    QObject::connect(amount, &QSlider::valueChanged, opacity, &QSpinBox::setValue);
    QObject::connect(opacity, &QSpinBox::valueChanged, amount, &QSlider::setValue);
    auto *fade = new QHBoxLayout;
    fade->addWidget(amount);
    fade->addWidget(opacity);
    fog->addRow("Opacity", fade);
    auto *source = new QHBoxLayout;
    auto *load = new QPushButton("Load PNG…");
    auto *reset = new QPushButton("Use mist");
    reset->setEnabled(!fx.fogTexture.isNull());
    source->addWidget(load);
    source->addWidget(reset);
    fog->addRow("Texture", source);
    QObject::connect(load, &QPushButton::clicked, preview, [=, &fx] {
        const auto path = QFileDialog::getOpenFileName(preview, "Fog texture", {}, "PNG images (*.png)");
        if (path.isEmpty())
            return;
        QFile file(path);
        auto image = file.open(QIODevice::ReadOnly) ? readFogTexture(file) : QImage();
        if (image.isNull()) {
            QMessageBox::warning(preview, "Fog texture", "Choose a PNG up to 2048 × 2048 pixels.");
            return;
        }
        fx.fogTexture = image;
        reset->setEnabled(true);
        if (!opacity->value())
            opacity->setValue(50);
        preview->update();
    });
    QObject::connect(reset, &QPushButton::clicked, preview, [=, &fx] {
        fx.fogTexture = {};
        reset->setEnabled(false);
        preview->update();
    });
    fog->addRow("Zoom", spin("fogZoom", fx.fogZoom, 25, 400, "%", 5));
    auto *drift = new QHBoxLayout;
    drift->addWidget(spin("fogX", fx.fogX, -200, 200));
    drift->addWidget(spin("fogY", fx.fogY, -200, 200));
    fog->addRow("X / Y (px/s)", drift);

    auto *particles = group("Particles");
    settings->addRow(particles->parentWidget());
    auto *kind = new QComboBox;
    kind->setObjectName("particles");
    kind->addItems({"None", "Rain", "Snow", "Fireflies", "Embers", "Leaves"});
    particles->addRow("Effect", kind);
    auto *count = spin("particleCount", fx.count, 0, MapEffects::MaxParticles, {}, 5);
    auto *wind = spin("wind", fx.wind, -200, 200, " px/s", 5);
    auto *speed = spin("speed", fx.speed, 0, 300, "%", 5);
    particles->addRow("Count", count);
    particles->addRow("Wind", wind);
    particles->addRow("Speed", speed);
    auto changeParticles = [=, &fx](int i) {
        fx.particles = MapEffects::Presets.at(i);
        for (auto *box : {count, wind, speed})
            box->setEnabled(i != 0);
        preview->update();
    };
    kind->setCurrentIndex(MapEffects::Presets.indexOf(fx.particles));
    changeParticles(kind->currentIndex());
    QObject::connect(kind, &QComboBox::currentIndexChanged, preview, changeParticles);

    auto *entry = group("Map entry transition");
    right->addWidget(entry->parentWidget());
    auto *options = new QHBoxLayout;
    auto *mode = new QComboBox;
    mode->setObjectName("transition");
    mode->addItems({"Instant", "Fade to black", "Fade to white", "Crossfade", "Wipe", "Iris"});
    auto *duration = spin("duration", fx.duration, 100, 5000, " ms", 100);
    auto *test = new QPushButton("Preview");
    test->setAutoDefault(false);
    test->setObjectName("transitionPreview");
    options->addWidget(mode, 1);
    options->addWidget(duration);
    options->addWidget(test);
    entry->addRow(options);
    auto changeTransition = [=, &fx](int i) {
        fx.transition = MapEffects::Transitions.at(i);
        duration->setEnabled(i != 0);
        test->setEnabled(i != 0);
        preview->update();
    };
    mode->setCurrentIndex(MapEffects::Transitions.indexOf(fx.transition));
    changeTransition(mode->currentIndex());
    QObject::connect(mode, &QComboBox::currentIndexChanged, preview, changeTransition);
    QObject::connect(test, &QPushButton::clicked, preview, &MapPreview::previewEntry);
}
} // namespace rpg
