#include "editor.h"
#include "online.h"
#include "package.h"
#include <QtTest/QTest>
#include <QtWidgets>
#include <stdexcept>

using namespace rpg;
namespace {
#define CHECK(expr)                                                                                          \
    do {                                                                                                     \
        if (!(expr))                                                                                         \
            throw std::runtime_error("Export check failed: " #expr);                                         \
    } while (false)

QByteArray read(const QString &path) {
    QFile input(path);
    CHECK(input.open(QFile::ReadOnly));
    return input.readAll();
}

void screenshot(QDialog *dialog, const QString &name) {
    QTest::qWait(60);
    const auto path = qEnvironmentVariable("RPG_PREVIEWS");
    if (!path.isEmpty())
        CHECK(dialog->grab().save(QDir(path).filePath(name + ".png")));
}
} // namespace

void exportTests() {
    QTemporaryDir folder;
    CHECK(folder.isValid());
    Project game = Project::sample();
    QString error;
    const auto path = folder.filePath("Release");
    auto &d = game.distribution;
    CHECK(exportRelease(game, folder.filePath("Offline"), error));
    const auto offline = loadProject(folder.filePath("Offline/Client/Game.rpgw"), error);
    CHECK(offline && !offline->distribution.online);
    CHECK(!read(folder.filePath("Offline/Client/Game.rpgw")).contains("accountUrl"));
    CHECK(!QFile::exists(folder.filePath("Offline/Server")));
    CHECK(!QFile::exists(folder.filePath("Offline/Client.zip")));
    CHECK(!exportRelease(game, folder.filePath("Offline"), error));
    d.online = d.includeServer = true;
    d.host = "https://invalid.example";
    CHECK(!exportRelease(game, path, error));
    d.host = "games.example.org";
    d.accountUrl = "http://accounts.example.org";
    CHECK(!exportRelease(game, path, error));
    d.accountUrl = "https://accounts.example.org";
    d.platform = "missing-platform";
    CHECK(!exportRelease(game, path, error));
    CHECK(!QFile::exists(path));
    d.platform.clear();
    d.port = 44001;
    // Previously saved projects can still have automatic compression turned on.
    const auto oldPath = folder.filePath("Legacy.rpgw");
    CHECK(saveProject(game, oldPath, error));
    auto json = QJsonDocument::fromJson(read(oldPath)).object();
    auto settings = json["distribution"].toObject();
    settings["zip"] = true;
    settings.remove("touch");
    json["distribution"] = settings;
    QFile oldProject(oldPath);
    CHECK(oldProject.open(QFile::WriteOnly));
    CHECK(oldProject.write(QJsonDocument(json).toJson()) > 0);
    oldProject.close();
    const auto legacy = loadProject(oldPath, error);
    CHECK(legacy && legacy->distribution == d);
    CHECK(exportRelease(*legacy, path, error));
    CHECK(!QFile::exists(path + "/Client.zip"));
    CHECK(!QFile::exists(path + "/Server.zip"));
    CHECK(read(path + "/Client/Game.rpgw") == read(path + "/Server/server/project/Game.rpgw"));
    CHECK(read(path + "/Server/server/compose.yaml").contains("RPG_GAME_PORT:-44001"));
    CHECK(QFileInfo(path + "/Server/server/manage.sh").isExecutable());
    CHECK(QFile::exists(path + "/Server/server/web/register.html"));
    CHECK(!QFile::exists(path + "/Server/server/.env"));
    const auto client = loadProject(path + "/Client/Game.rpgw", error);
    CHECK(client && client->distribution.online && client->distribution.host == d.host &&
          client->distribution.port == d.port && client->distribution.accountUrl == d.accountUrl);
    CHECK(projectFingerprint(*client) == projectFingerprint(game));

    auto mobile = game;
    auto &release = mobile.distribution;
    release.platform = "ios";
    release.appId = "bad id)";
    const auto ios = folder.filePath("iPhone");
    CHECK(!exportRelease(mobile, ios, error) && !QFile::exists(ios));
    release.appId = "games.example.willow";
    release.touch = {true, true, 120, 60, 32, "z", "x", "m"};
    CHECK(exportRelease(mobile, ios, error));
    const auto iosProject = loadProject(ios + "/Client/Game.rpgw", error);
    CHECK(iosProject && iosProject->distribution.touch == release.touch);
    CHECK(iosProject->distribution.appId == release.appId && iosProject->distribution.platform == "ios");
    CHECK(projectFingerprint(*iosProject) == projectFingerprint(game));
    CHECK(read(ios + "/Client/Game.rpgw") == read(ios + "/Server/server/project/Game.rpgw"));
    CHECK(read(ios + "/Client/GameConfig.cmake").contains("set(RPG_APP_ID games.example.willow)"));
    CHECK(read(ios + "/Client/Info.plist.in").contains("UIInterfaceOrientationLandscapeLeft"));
    CHECK(QImage(ios + "/Client/Icon.png").size() == QSize(1024, 1024));
    CHECK(!QFile::exists(ios + "/Client/src/worldserver.cpp") && !QFile::exists(ios + "/Client/server"));
    release.platform = "android";
    release.online = release.includeServer = false;
    release.touch.menu = release.touch.action;
    const auto android = folder.filePath("Android");
    CHECK(!exportRelease(mobile, android, error) && !QFile::exists(android));
    release.touch.menu = "i";
    mobile.title = "Valley ]=] ${TITLE} & friends";
    CHECK(exportRelease(mobile, android, error));
    const auto config = read(android + "/Client/GameConfig.cmake");
    CHECK(config.contains("set(RPG_GAME_TITLE [==[Valley ]=] ${TITLE} & friends]==])"));
    CHECK(config.contains("set(RPG_PLATFORM android)") && config.contains("set(RPG_ONLINE OFF)"));
    CHECK(!QFile::exists(android + "/Server"));
    for (auto file : {"CMakeLists.txt", "AndroidManifest.xml.in", "src/touch.cpp", "scripts/Main.ts",
                      "vendor/quickjs.tar.xz", "Scripts.json", "README.md"})
        CHECK(!read(android + "/Client/" + file).isEmpty());
    const auto compiled = QJsonDocument::fromJson(read(android + "/Client/Scripts.json")).object();
    CHECK(!compiled.isEmpty() && !QFile::exists(android + "/Client/vendor/typescript.tgz"));
    for (const auto &section : mobile.scripts) {
        if (!section.enabled)
            continue;
        auto id = QCryptographicHash::hash(section.source.toUtf8(), QCryptographicHash::Sha256).toHex();
        CHECK(compiled[QString::fromLatin1(id)].toObject()["code"].isString());
    }

    Editor editor;
    const auto action = editor.findChild<QAction *>("exportGame");
    CHECK(action);
    std::exception_ptr failure;
    QTimer::singleShot(0, &editor, [&] {
        auto *dialog = qobject_cast<QDialog *>(QApplication::activeModalWidget());
        try {
            CHECK(dialog && dialog->objectName() == "exportGameDialog");
            auto *platform = dialog->findChild<QComboBox *>("clientPlatform");
            auto *submit = dialog->findChild<QPushButton *>("exportNow");
            auto *server = dialog->findChild<QCheckBox *>("includeServer");
            auto *online = dialog->findChild<QPushButton *>("onlineMode");
            auto *host = dialog->findChild<QLineEdit *>("serverHost");
            auto *url = dialog->findChild<QLineEdit *>("accountUrl");
            auto *output = dialog->findChild<QLineEdit *>("exportFolder");
            CHECK(platform && submit && server && online && host && url && output);
            CHECK(!dialog->findChild<QCheckBox *>("zipExport"));
            CHECK(platform->findData("macos-arm64") >= 0);
            CHECK(platform->findData("macos-x86_64") == -1);
            CHECK(platform->currentIndex() >= 0 && !server->isVisible() && !host->isVisible());
            output->setText(folder.filePath("New"));
            CHECK(submit->isEnabled());
            screenshot(dialog, "export-offline");
            const int desktop = platform->currentIndex();
            auto *appId = dialog->findChild<QLineEdit *>("mobileAppId");
            auto *controls = dialog->findChild<QPushButton *>("touchControls");
            CHECK(appId && controls && !controls->isVisible());
            platform->setCurrentIndex(platform->findData("ios"));
            CHECK(controls->isVisible() && appId->isVisible() && submit->isEnabled());
            appId->setText("my game");
            CHECK(!submit->isEnabled());
            appId->setText("studio.example.willow");
            platform->setCurrentIndex(platform->findData("android"));
            CHECK(controls->isVisible() && submit->isEnabled());
            screenshot(dialog, "export-mobile");
            platform->setCurrentIndex(desktop);
            CHECK(!controls->isVisible());
            online->click();
            CHECK(server->isVisible() && host->isVisible());
            host->setText("host:42");
            CHECK(!submit->isEnabled());
            host->setText("game.example.org");
            url->setText("https://accounts.example.org");
            CHECK(submit->isEnabled());
            output->setText(path);
            CHECK(!submit->isEnabled());
            output->setText(QDir::home().filePath("Desktop/Willow Vale Release"));
            screenshot(dialog, "export-game");
        } catch (...) {
            failure = std::current_exception();
        }
        if (dialog)
            dialog->reject();
    });
    action->trigger();
    if (failure)
        std::rethrow_exception(failure);
    CHECK(!editor.document().distribution.online);

    auto *editTouch = editor.findChild<QAction *>("editTouchControls");
    CHECK(editTouch);
    QTimer::singleShot(0, &editor, [&] {
        auto *dialog = qobject_cast<QDialog *>(QApplication::activeModalWidget());
        try {
            CHECK(dialog && dialog->objectName() == "touchDialog");
            auto *movement = dialog->findChild<QComboBox *>("touchMovement");
            auto *opacity = dialog->findChild<QSlider *>("touchOpacity");
            auto *key = dialog->findChild<QComboBox *>("touchAction");
            auto *buttons = dialog->findChild<QDialogButtonBox *>();
            CHECK(movement && opacity && key && buttons);
            key->setCurrentIndex(key->findData("esc"));
            CHECK(!buttons->button(QDialogButtonBox::Ok)->isEnabled());
            buttons->button(QDialogButtonBox::RestoreDefaults)->click();
            CHECK(key->currentData() == "space");
            movement->setCurrentIndex(1);
            opacity->setValue(88);
            screenshot(dialog, "touch-controls");
            buttons->button(QDialogButtonBox::Ok)->click();
        } catch (...) {
            failure = std::current_exception();
            if (dialog)
                dialog->reject();
        }
    });
    editTouch->trigger();
    if (failure)
        std::rethrow_exception(failure);
    CHECK(editor.document().distribution.touch.opacity == 88 && editor.document().distribution.touch.dpad);

    // Exercise the asynchronous Export button and keep export settings in the project.
    const auto published = folder.filePath("Published");
    bool created = false;
    QTimer feedback;
    feedback.setInterval(40);
    QObject::connect(&feedback, &QTimer::timeout, &editor, [&] {
        if (auto *popup = qobject_cast<QMessageBox *>(QApplication::activeModalWidget())) {
            created = popup->icon() == QMessageBox::Information && popup->text() == "Your game is ready.";
            if (!created)
                qWarning().noquote() << popup->text();
            popup->accept();
            if (!created)
                QTimer::singleShot(0, &editor, [] {
                    if (auto *dialog = QApplication::activeModalWidget())
                        dialog->close();
                });
        }
    });
    feedback.start();
    QTimer::singleShot(0, &editor, [&] {
        auto *dialog = QApplication::activeModalWidget();
        dialog->findChild<QPushButton *>("onlineMode")->click();
        dialog->findChild<QCheckBox *>("includeServer")->setChecked(false);
        dialog->findChild<QLineEdit *>("exportFolder")->setText(published);
        dialog->findChild<QPushButton *>("exportNow")->click();
    });
    action->trigger();
    feedback.stop();
    CHECK(created);
    CHECK(editor.document().distribution.online);
    CHECK(editor.document().distribution.touch.opacity == 88);
    CHECK(QFile::exists(published + "/Client/Game.rpgw") && !QFile::exists(published + "/Server"));
}
