#include "dialogs.h"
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
void checkBattleWindows(QDialog *lobby) {
    require(lobby, "missing battle lobby");
    control<QLineEdit>(lobby, "onlineName")->setText("Rowan");
    control<QPushButton>(lobby, "testTwoPlayers")->click();
    const auto games = lobby->findChildren<QDialog *>("onlinePlay");
    require(games.size() == 2, "battle preview did not open");
    QObject observer;
    QStringList text[2];
    for (int i = 0; i < 2; ++i) {
        auto *client = games[i]->findChild<WorldClient *>();
        require(client, "missing battle client");
        QObject::connect(client, &WorldClient::frameReceived, &observer, [&, i](const Frame &frame) {
            text[i].clear();
            for (const auto &value : frame.draws) {
                const auto row = value.toArray();
                if (row.at(0) == "text")
                    text[i].append(row.at(5).toString());
            }
        });
    }
    require(QTest::qWaitFor([&] { return !text[0].isEmpty() && !text[1].isEmpty(); }, 5000),
            "waiting for the trail");
    for (int i = 0; i < 2; ++i) {
        auto *canvas = control<QWidget>(games[i], "onlineCanvas");
        games[i]->activateWindow();
        QTest::keyPress(canvas, Qt::Key_Right);
        require(QTest::qWaitFor([&] { return text[i].contains("Forest slime"); }, 3000),
                "walk into the slime");
        QTest::keyRelease(canvas, Qt::Key_Right);
    }
    auto bothSee = [&](const QString &line) {
        return QTest::qWaitFor([&] { return text[0].contains(line) && text[1].contains(line); }, 3000);
    };
    require(bothSee("Party (2)"), "missing battle participants");
    QTest::keyClick(control<QWidget>(games[1], "onlineCanvas"), Qt::Key_Return);
    require(bothSee("HP 20 / 32"), "shared health bar did not update");
    capture(games[0], "shared-battle");
    QTest::keyClick(control<QWidget>(games[0], "onlineCanvas"), Qt::Key_I);
    require(QTest::qWaitFor([&] { return text[0].contains("Inventory"); }, 3000), "missing inventory");
    QTest::keyClick(control<QWidget>(games[1], "onlineCanvas"), Qt::Key_Return);
    require(bothSee("HP 8 / 32"), "inventory hid shared health");
}

void runLobby(const Project &project, void (*check)(QDialog *)) {
    std::exception_ptr failure;
    bool ran = false;
    QTimer timer;
    timer.setSingleShot(true);
    QObject::connect(&timer, &QTimer::timeout, [&] {
        auto *lobby = qobject_cast<QDialog *>(QApplication::activeModalWidget());
        ran = true;
        try {
            check(lobby);
        } catch (...) {
            failure = std::current_exception();
        }
        if (lobby)
            lobby->reject();
        else
            QApplication::exit(1);
    });
    timer.start(0);
    multiplayerDialog(nullptr, project);
    require(ran, "lobby closed before test");
    if (failure)
        std::rethrow_exception(failure);
}
} // namespace

void onlineGuiTests() {
    auto game = Project::sample();
    runLobby(game, checkLobby);
    game.startMap = 3;
    game.start = {8, 9};
    game.maps[3].effects.transition = "instant";
    runLobby(game, checkBattleWindows);

    auto event = game.maps[3].events.value(game.maps[3].key({9, 9}));
    bool checked = false;
    QTimer::singleShot(0, [&] {
        auto *dialog = qobject_cast<QDialog *>(QApplication::activeModalWidget());
        if (!dialog)
            return;
        for (auto *button : dialog->findChildren<QPushButton *>()) {
            if (button->text() != "Edit…")
                continue;
            QTimer::singleShot(0, dialog, [&] {
                auto *command = qobject_cast<QDialog *>(QApplication::activeModalWidget());
                if (!command)
                    return;
                if (auto *box = command->findChild<QCheckBox *>("sharedBattle")) {
                    checked = box->isVisible() && box->isChecked();
                    box->click();
                }
                command->accept();
            });
            button->click();
            break;
        }
        dialog->accept();
    });
    require(eventDialog(nullptr, game, 3, event) && checked && !event.commands.first().enabled,
            "battle sharing toggle was not saved");
}
