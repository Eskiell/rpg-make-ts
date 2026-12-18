#include "worldwire.h"
#include <QTcpServer>
#include <QtTest/QTest>
#include <QtWidgets>
#include <stdexcept>

using namespace rpg;

namespace {
class Browser final : public QObject {
    Q_OBJECT
  public:
    QUrl opened;
  public slots:
    void open(const QUrl &url) { opened = url; }
};

void require(bool condition, const char *message) {
    if (!condition)
        throw std::runtime_error(QString("Login screen: %1").arg(message).toStdString());
}

template <typename T> T *widget(QWidget *dialog, const char *name) {
    auto *control = dialog->findChild<T *>(name);
    require(control, name);
    return control;
}

void inspect(const Project &game, const std::function<void(QDialog *)> &test) {
    std::exception_ptr failure;
    QTimer guard;
    guard.setSingleShot(true);
    QObject::connect(&guard, &QTimer::timeout, [] {
        if (auto *window = QApplication::activeModalWidget())
            window->close();
    });
    guard.start(10000);
    QTimer::singleShot(0, &guard, [&] {
        auto *screen = qobject_cast<QDialog *>(QApplication::activeModalWidget());
        try {
            require(screen && screen->objectName() == "publishedGame", "missing login dialog");
            test(screen);
        } catch (...) {
            failure = std::current_exception();
            if (screen)
                screen->reject();
        }
    });
    playPublishedGame(nullptr, game);
    if (failure)
        std::rethrow_exception(failure);
    require(guard.isActive(), "timed out waiting for game");
}

void mobileLogin(Project game) {
    game.distribution.platform = "ios";
    inspect(game, [](QDialog *screen) {
        screen->resize(568, 320);
        QTest::qWait(20);
        require(screen->size() == QSize(568, 320), "landscape phone login size");
        for (auto id : {"characterName", "characterPassword", "playGame", "createAccount", "avatar3"}) {
            auto *field = widget<QWidget>(screen, id);
            require(field->height() >= 44 && field->visibleRegion().contains(field->rect().center()) &&
                        screen->rect().contains(QRect(field->mapTo(screen, QPoint()), field->size())),
                    "a mobile login control is clipped");
        }
        const auto path = qEnvironmentVariable("RPG_PREVIEWS");
        if (!path.isEmpty())
            require(screen->grab().save(path + "/mobile-login.png"), "saving mobile login preview");
        auto *user = widget<QLineEdit>(screen, "characterName");
        user->setText("Ada");
        QTest::keyClick(user, Qt::Key_Return);
        require(screen->focusWidget() == widget<QLineEdit>(screen, "characterPassword"), "mobile next field");
        screen->reject();
    });
}

void mobileOnline(Project game) {
    game.distribution.platform = "android";
    game.distribution.touch.action = "z";
    QTcpServer world;
    require(world.listen(QHostAddress::LocalHost), "mobile test world");
    OnlineOptions options;
    options.port = world.serverPort();
    options.name = "Ada";
    options.ticket = QString(64, 'a');
    std::exception_ptr failure;
    QTimer::singleShot(0, &world, [&] {
        auto *screen = qobject_cast<QDialog *>(QApplication::activeModalWidget());
        try {
            require(screen && screen->objectName() == "onlinePlay", "mobile online dialog");
            screen->resize(640, 340);
            require(QTest::qWaitFor([&] { return world.hasPendingConnections(); }, 3000),
                    "mobile world connection");
            auto *peer = world.nextPendingConnection();
            auto message = [&] {
                require(QTest::qWaitFor([&] { return peer->canReadLine(); }, 3000), "mobile world input");
                return QJsonDocument::fromJson(peer->readLine()).object();
            };
            peer->write(wire::encode(
                {{"type", "hello"}, {"protocol", wire::Protocol}, {"game", projectFingerprint(game)}}));
            require(message()["type"] == "join", "mobile world join");
            peer->write(wire::encode({{"type", "joined"}}) +
                        wire::encode({{"type", "frame"},
                                      {"draws", QJsonArray{QJsonArray{"map", game.startMap, 0, 0}}}}));
            auto *open = widget<QPushButton>(screen, "openChat");
            auto *canvas = widget<QWidget>(screen, "onlineCanvas");
            require(QTest::qWaitFor([&] { return open->text() == "Chat"; }, 3000), "mobile chat toggle");
            require(canvas->size() == screen->size() && open->isVisible(), "mobile online canvas");
            const auto path = qEnvironmentVariable("RPG_PREVIEWS");
            if (!path.isEmpty())
                require(screen->grab().save(path + "/mobile-online.png"), "saving mobile game preview");
            QTest::mousePress(canvas, Qt::LeftButton, {}, {590, 265});
            const auto action = message();
            require(action["pressed"].toArray() == QJsonArray{"z"} &&
                        action["held"].toArray() == QJsonArray{"z"},
                    "custom action did not reach the world");
            open->click();
            require(message()["held"].toArray().isEmpty(), "opening chat did not release touch input");
            QTest::mouseRelease(canvas, Qt::LeftButton, {}, {590, 265});
            auto *chat = widget<QLineEdit>(screen, "onlineChat");
            require(!canvas->isVisible() && chat->isVisible(), "mobile chat panel");
            chat->setText("Hi!");
            widget<QPushButton>(screen, "sendChat")->click();
            require(message()["text"] == "Hi!", "sending mobile chat");
            widget<QPushButton>(screen, "closeChat")->click();
            require(canvas->isVisible() && !chat->isVisible(), "return to the mobile game");
            open->click();
            widget<QPushButton>(screen, "leaveWorld")->click();
        } catch (...) {
            failure = std::current_exception();
            if (screen)
                screen->reject();
        }
    });
    playOnline(nullptr, game, options);
    if (failure)
        std::rethrow_exception(failure);
}
} // namespace

void loginScreenTest() {
    QTcpServer accounts, world;
    require(accounts.listen(QHostAddress::LocalHost) && world.listen(QHostAddress::LocalHost), "local ports");
    auto game = Project::sample();
    game.distribution.online = true;
    game.distribution.port = world.serverPort();
    game.distribution.accountUrl = QString("http://127.0.0.1:%1").arg(accounts.serverPort());
    mobileLogin(game);
    mobileOnline(game);

    auto custom = game;
    for (auto &section : custom.scripts)
        if (section.name == "LoginScreen")
            section.source.replace("customLayout = false", "customLayout = true");
    inspect(custom, [&](QDialog *screen) {
        const auto *user = widget<QLineEdit>(screen, "characterName");
        require(user->isVisible() && user->geometry() == QRect(64, 168, 304, 42), "custom coordinates");
        require(widget<QLineEdit>(screen, "characterPassword")->echoMode() == QLineEdit::Password,
                "masked password in custom layout");
        const auto output = qEnvironmentVariable("RPG_PREVIEWS");
        if (!output.isEmpty())
            screen->grab().save(QDir(output).filePath("custom-login.png"));
        screen->reject();
    });
    for (auto &section : custom.scripts)
        if (section.name == "LoginScreen")
            section.source = R"(class LoginScreen {
                static create() { return { title: "Lanterns", nameLabel: "Hero", playText: "Enter",
                    registerText: "Join us", panelPosition: "left", showAvatars: false }; }
            })";
    inspect(custom, [&](QDialog *screen) {
        require(widget<QLabel>(screen, "gameTitle")->text() == "Lanterns" &&
                    widget<QLabel>(screen, "nameLabel")->text() == "Hero" &&
                    widget<QPushButton>(screen, "playGame")->text() == "Enter" &&
                    !screen->findChild<QToolButton *>("avatar1"),
                "custom F11 layout");
        auto *create = widget<QPushButton>(screen, "createAccount");
        require(create->text() == "Join us", "registration label");
        Browser browser;
        QDesktopServices::setUrlHandler("http", &browser, "open");
        create->click();
        QDesktopServices::unsetUrlHandler("http");
        require(browser.opened == QUrl(game.distribution.accountUrl + "/register"), "registration address");
        screen->reject();
    });

    const QString ticket(64, 'b');
    QJsonObject join;
    QObject::connect(&world, &QTcpServer::newConnection, [&] {
        auto *socket = world.nextPendingConnection();
        socket->write(wire::encode(
            {{"type", "hello"}, {"protocol", wire::Protocol}, {"game", projectFingerprint(game)}}));
        QObject::connect(socket, &QTcpSocket::readyRead, socket, [&, socket] {
            if (!socket->canReadLine() || !join.isEmpty())
                return;
            join = QJsonDocument::fromJson(socket->readLine()).object();
            socket->write(wire::encode({{"type", "joined"}}) + wire::encode({{"type", "end"}}));
        });
    });
    inspect(game, [&](QDialog *screen) {
        require(screen->findChildren<QLineEdit *>().size() == 2 && !screen->findChild<QSpinBox *>() &&
                    !screen->findChild<QWidget *>("startServer") &&
                    !screen->findChild<QWidget *>("testTwoPlayers"),
                "editor controls in the published game");
        const auto path = qEnvironmentVariable("RPG_PREVIEWS");
        if (!path.isEmpty())
            require(screen->grab().save(path + "/game-login.png"), "saving preview");
        auto *user = widget<QLineEdit>(screen, "characterName");
        auto *password = widget<QLineEdit>(screen, "characterPassword");
        auto *play = widget<QPushButton>(screen, "playGame");
        require(password->echoMode() == QLineEdit::Password && !play->isEnabled(), "password field");
        user->setText("Ada");
        password->setText("test password");
        widget<QToolButton>(screen, "avatar3")->click();
        play->click();
        require(QTest::qWaitFor([&] { return accounts.hasPendingConnections(); }, 3000), "login connection");
        auto *socket = accounts.nextPendingConnection();
        QByteArray request;
        QJsonObject body;
        require(QTest::qWaitFor(
                    [&] {
                        request += socket->readAll();
                        const auto split = request.indexOf("\r\n\r\n");
                        if (split < 0)
                            return false;
                        body = QJsonDocument::fromJson(request.mid(split + 4)).object();
                        return !body.isEmpty();
                    },
                    3000),
                "login request");
        require(request.startsWith("POST /api/login HTTP/") &&
                    body == QJsonObject{{"name", "Ada"}, {"password", "test password"}},
                "login payload");
        const auto reply = wire::encode({{"ok", true}, {"name", "Ada"}, {"key", ticket}});
        socket->write("HTTP/1.1 200 OK\r\nContent-Type: application/json\r\nContent-Length: " +
                      QByteArray::number(reply.size()) + "\r\n\r\n" + reply);
        require(QTest::qWaitFor([&] { return password->text().isEmpty(); }, 3000), "password not cleared");
    });
    require(join["type"] == "join" && join["name"] == "Ada" && join["key"] == ticket &&
                join["graphic"] == 3 && !join.contains("password"),
            "expected ticket and avatar in world join");
}

#include "login.moc"
