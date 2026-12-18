#include "touch.h"
#include "dialogs.h"
#include "play.h"
#include <QApplication>
#include <QDir>
#include <QTimer>
#include <QtTest/QTest>
#include <stdexcept>

using namespace rpg;

#define CHECK(expr)                                                                                          \
    do {                                                                                                     \
        if (!(expr))                                                                                         \
            throw std::runtime_error("Touch controls check failed: " #expr);                                 \
    } while (false)

void touchTests() {
    auto game = Project::sample();
    const QString hints = "{confirm} / {cancel} / {menu}";
    CHECK(touchPrompt(hints, {}) == "A / B / Bag");
    TouchSettings remapped;
    remapped.action = "i";
    remapped.cancel = "z";
    remapped.menu = "x";
    CHECK(touchPrompt(hints, remapped) == "B / M / A");
    remapped.menu = "r";
    CHECK(touchPrompt(hints, remapped) == "B / Cancel / A");
    QWidget canvas;
    canvas.resize(640, 340);
    canvas.show();
    CHECK(QTest::qWaitForWindowExposed(&canvas));
    {
        TouchControls desktop(&canvas, game);
        CHECK(!canvas.testAttribute(Qt::WA_AcceptTouchEvents));
        QTest::mouseClick(&canvas, Qt::LeftButton, {}, {590, 265});
        CHECK(desktop.takePressed().isEmpty());
    }

    game.distribution.platform = "android";
    // At unit scale and 16 points of padding the joystick is centered at (82, 258).
    const QPoint right(127, 258), up(82, 214), action(590, 265), back(523, 295), bag(526, 221);
    {
        TouchControls controls(&canvas, game);
        CHECK(canvas.testAttribute(Qt::WA_AcceptTouchEvents));
        auto *device = QTest::createTouchDevice();
        auto fingers = QTest::touchEvent(&canvas, device, false);
        fingers.press(0, right).commit();
        CHECK(controls.takePressed() == QStringList{"right"});
        CHECK(controls.held() == QStringList{"right"});
        fingers.stationary(0).press(1, action).commit();
        CHECK(controls.takePressed() == QStringList{"space"});
        CHECK(controls.held().contains("right") && controls.held().contains("space"));
        fingers.move(0, up).stationary(1).commit();
        CHECK(controls.takePressed() == QStringList{"up"});
        fingers.stationary(0).move(1, back).commit();
        CHECK(controls.takePressed().isEmpty() && controls.held() == QStringList{"up"});
        fingers.move(0, {82, 258}).release(1, back).commit();
        CHECK(controls.held().isEmpty());
        fingers.move(0, right).commit();
        QTouchEvent cancel(QEvent::TouchCancel, device);
        QApplication::sendEvent(&canvas, &cancel);
        CHECK(controls.held().isEmpty() && controls.takePressed().isEmpty());
        fingers.release(0, right).commit();
        QTest::mouseClick(&canvas, Qt::LeftButton, {}, bag);
        CHECK(controls.takePressed() == QStringList{"i"});
        CHECK(controls.held().isEmpty() && controls.takePressed().isEmpty());
        QTest::mousePress(&canvas, Qt::LeftButton, {}, back);
        CHECK(controls.held() == QStringList{"esc"});
        canvas.resize(844, 390);
        CHECK(controls.held().isEmpty() && controls.takePressed().isEmpty());
        QTest::mouseRelease(&canvas, Qt::LeftButton, {}, back);
    }
    game.distribution.platform = "ios";
    auto &settings = game.distribution.touch;
    settings.leftHanded = settings.dpad = true;
    settings.action = "z";
    settings.cancel = "x";
    settings.menu = "m";
    settings.inset = 24;
    settings.size = 125;
    canvas.resize(640, 340);
    TouchControls mirrored(&canvas, game);
    const auto click = [&](QPoint at) {
        QTest::mouseClick(&canvas, Qt::LeftButton, {}, at);
        return mirrored.takePressed();
    };
    CHECK(click({66, 242}) == QStringList{"z"});
    CHECK(click({150, 280}) == QStringList{"x"});
    CHECK(click({146, 187}) == QStringList{"m"});
    CHECK(click({480, 234}) == QStringList{"left"});
    CHECK(click({320, 170}).isEmpty());

    // Keep the game at 4:3 with letterboxing, and share the exact overlay with the editor.
    QImage frame(canvas.size(), QImage::Format_ARGB32);
    FrameRenderer renderer(game);
    QPainter painter(&frame);
    mirrored.paint(painter, renderer);
    painter.end();
    CHECK(frame.pixelColor(80, 30) == QColor("#101b31"));
    CHECK(frame.pixelColor(100, 30) == QColor("#14172b"));
    CHECK(frame.pixelColor(540, 30) == QColor("#14172b"));
    CHECK(frame.pixelColor(560, 30) == QColor("#101b31"));
    QImage preview(canvas.size(), QImage::Format_ARGB32);
    preview.fill(QColor("#101b31"));
    painter.begin(&preview);
    drawTouchControls(painter, preview.rect(), settings);
    painter.end();
    CHECK(frame.copy(0, 0, 90, 340) == preview.copy(0, 0, 90, 340));
    canvas.hide();

    // Exercise the full input path from the B button through Input.CANCEL to the end of the game.
    settings = {};
    bool clicked = false, timedOut = false;
    QTimer timeout;
    timeout.setSingleShot(true);
    QObject::connect(&timeout, &QTimer::timeout, [&] {
        timedOut = true;
        if (auto *window = QApplication::activeModalWidget())
            window->close();
    });
    timeout.start(4000);
    QTimer::singleShot(120, &timeout, [&] {
        auto *window = QApplication::activeModalWidget();
        if (!window || window->objectName() != "playtest")
            return;
        const auto path = qEnvironmentVariable("RPG_PREVIEWS");
        if (!path.isEmpty())
            window->grab().save(QDir(path).filePath("mobile-playtest.png"));
        window->resize(640, 340);
        QTest::mouseClick(window, Qt::LeftButton, {}, back);
        clicked = true;
    });
    CHECK(!playtest(nullptr, game));
    CHECK(clicked && !timedOut);
}
