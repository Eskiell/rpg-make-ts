#include "online.h"
#include <QtTest/QTest>
#include <QtWidgets>
#include <stdexcept>

using namespace rpg;

namespace {
void require(bool ok, const QString &message) {
    if (!ok)
        throw std::runtime_error(("Multiplayer GUI test failed: " + message).toStdString());
}
template <typename T> T *control(QWidget *parent, const QString &name) {
    auto *widget = parent->findChild<T *>(name);
    require(widget, "missing " + name);
    return widget;
}
void capture(QWidget *widget, const QString &name) {
    const auto path = qEnvironmentVariable("RPG_PREVIEWS");
    if (!path.isEmpty())
        require(widget->grab().save(path + "/" + name + ".png"), "cannot save " + name);
}

void checkLobby(QDialog *lobby) {
    require(lobby && lobby->objectName() == "multiplayerLobby", "lobby did not open");
    require(!control<QCheckBox>(lobby, "onlineLan")->isChecked(), "LAN enabled by default");
    auto *name = control<QLineEdit>(lobby, "onlineName");
    auto *test = control<QPushButton>(lobby, "testTwoPlayers");
    name->setText("Rowan");
    capture(lobby, "multiplayer-lobby");
    test->click();
    const auto games = lobby->findChildren<QDialog *>("onlinePlay");
    require(games.size() == 2, control<QLabel>(lobby, "serverStatus")->text());
    auto *first = games.first();
    auto *second = games.last();
    auto *firstCount = control<QLabel>(first, "onlineCount");
    auto *secondCount = control<QLabel>(second, "onlineCount");
    int otherX = -1;
    bool facingMira = false, fireflies = false;
    QObject observer;
    auto *client = first->findChild<WorldClient *>();
    require(client, "missing world client");
    QObject::connect(client, &WorldClient::frameReceived, &observer, [&](const Frame &frame) {
        for (const auto &value : frame.draws) {
            const auto row = value.toArray();
            if (row.at(0) == "text" && row.at(5) == "Player2")
                otherX = row.at(1).toInt();
            if (row.at(0) == "sprite" && row.at(1) == 3 && row.at(5) == 3)
                facingMira = true;
            if (row.at(0) == "map" && row.at(8) == "fireflies")
                fireflies = true;
        }
    });
    require(QTest::qWaitFor(
                [&] {
                    return firstCount->text() == "2 online" && secondCount->text() == "2 online" &&
                           otherX >= 0;
                },
                15000),
            "waiting for both players and the first shared frame");
    require(control<QLabel>(first, "onlineMap")->text() == "Willowbrook", "wrong map");
    const auto *players = control<QListWidget>(first, "playerList");
    require(players->count() == 2 && players->item(1)->text() == "Player2", "missing nearby player");

    auto *chat = control<QLineEdit>(second, "onlineChat");
    auto *canvas = control<QWidget>(second, "onlineCanvas");
    second->activateWindow();
    canvas->setFocus();
    const int initialX = otherX;
    QTest::keyPress(canvas, Qt::Key_Right);
    require(QTest::qWaitFor([&] { return otherX > initialX; }, 3000),
            "movement did not reach the other player");
    QTest::keyRelease(canvas, Qt::Key_Right);
    QTest::keyClick(canvas, Qt::Key_T);
    require(second->focusWidget() == chat, "T did not focus chat");
    QTest::keyClick(chat, Qt::Key_Escape);
    require(second->focusWidget() == canvas, "Esc did not return to the game");
    QTest::keyClick(canvas, Qt::Key_T);
    chat->setText("Meet me by the inn!");
    QTest::keyClick(chat, Qt::Key_Return);
    require(second->focusWidget() == canvas, "sending chat did not return to the game");
    auto *log = control<QPlainTextEdit>(first, "chatLog");
    require(QTest::qWaitFor([&] { return log->toPlainText().contains("Meet me by the inn!"); }, 3000),
            "missing chat message");
    // Player2 stands below Mira with Rowan close enough to light the lanterns together.
    require(QTest::qWaitFor([&] { return otherX == initialX + Tile; }, 3000), "step did not finish");
    QTest::keyClick(canvas, Qt::Key_Up);
    require(QTest::qWaitFor([&] { return facingMira; }, 3000), "did not turn toward Mira");
    require(!fireflies, "lanterns should start unlit");
    QTest::keyClick(canvas, Qt::Key_Space);
    require(QTest::qWaitFor([&] { return fireflies; }, 3000), "shared village event did not reach Rowan");
    if (!qEnvironmentVariableIsEmpty("RPG_PREVIEWS")) {
        QTest::qWait(800); // Let the initial map transition finish before capturing the game.
        capture(first, "multiplayer-game");
    }
    control<QPushButton>(second, "leaveWorld")->click();
    require(QTest::qWaitFor([&] { return firstCount->text() == "1 online"; }, 3000),
            "population did not drop after leaving");
    require(players->count() == 1, "nearby player remained after leaving");
}
} // namespace

void onlineGuiTests() {
    std::exception_ptr failure;
    bool ran = false;
    QTimer timer;
    timer.setSingleShot(true);
    QObject::connect(&timer, &QTimer::timeout, [&] {
        auto *lobby = qobject_cast<QDialog *>(QApplication::activeModalWidget());
        ran = true;
        try {
            checkLobby(lobby);
        } catch (...) {
            failure = std::current_exception();
        }
        if (lobby)
            lobby->reject();
        else
            QApplication::exit(1);
    });
    timer.start(0);
    multiplayerDialog(nullptr, Project::sample());
    require(ran, "lobby closed before test");
    if (failure)
        std::rethrow_exception(failure);
}
