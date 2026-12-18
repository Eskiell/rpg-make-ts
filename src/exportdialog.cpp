#include "art.h"
#include "online.h"
#include "package.h"
#include <QtWidgets>

namespace rpg {
namespace {
#ifdef Q_OS_MACOS
// Keep local build tools out of the exported game. Standalone installs use Build.command's SDK discovery.
QProcessEnvironment mobileEnvironment(const QString &platform) {
    auto env = QProcessEnvironment::systemEnvironment();
    QDir root(QCoreApplication::applicationDirPath());
    if (!root.cd("../../.."))
        return env;
    if (root.dirName() == "dist")
        root.cdUp();
    if (!root.dirName().startsWith("build") || !root.exists("mobile-qt"))
        return env;
    auto useKit = [&](const QString &variable, const QString &folder, const QString &suffix,
                      const QString &tool) {
        if (!env.value(variable).isEmpty())
            return;
        QDir kits(root.filePath(folder));
        for (const auto &name :
             kits.entryList(QDir::Dirs | QDir::NoDotAndDotDot, QDir::Name | QDir::Reversed)) {
            const auto path = kits.filePath(name + suffix);
            if (QFileInfo(path + tool).isExecutable()) {
                env.insert(variable, path);
                return;
            }
        }
    };
    useKit("QT_ROOT", "mobile-qt", "",
           platform == "ios" ? "/ios/bin/qt-cmake" : "/android_arm64_v8a/bin/qt-cmake");
    if (platform == "android") {
        useKit("JAVA_HOME", "mobile-jdk", "/Contents/Home", "/bin/javac");
        if (!env.contains("OPENSSL_DIR") && root.exists("mobile-openssl/ssl_3/arm64-v8a/libssl_3.so"))
            env.insert("OPENSSL_DIR", root.filePath("mobile-openssl/ssl_3/arm64-v8a"));
        if (!env.contains("GRADLE_USER_HOME") && root.exists("mobile-gradle"))
            env.insert("GRADLE_USER_HOME", root.filePath("mobile-gradle"));
    }
    return env;
}

void startMobileBuild(QWidget *parent, const QString &client, const QString &platform) {
    auto *window = new QDialog(parent);
    window->setObjectName("mobileBuild");
    window->setWindowTitle(platform == "ios" ? "Create Xcode Project" : "Build Debug APK");
    window->resize(680, 380);
    auto *layout = new QVBoxLayout(window);
    auto *status = new QLabel("Building… You can close this window and keep editing.");
    auto *log = new QPlainTextEdit;
    log->setReadOnly(true);
    log->setMaximumBlockCount(500);
    auto *close = new QDialogButtonBox(QDialogButtonBox::Close);
    layout->addWidget(status);
    layout->addWidget(log, 1);
    layout->addWidget(close);
    QObject::connect(close, &QDialogButtonBox::rejected, window, &QDialog::close);
    auto *process = new QProcess(window);
    process->setWorkingDirectory(client);
    process->setProcessEnvironment(mobileEnvironment(platform));
    process->setProcessChannelMode(QProcess::MergedChannels);
    QObject::connect(process, &QProcess::readyReadStandardOutput, log, [=] {
        log->appendPlainText(QString::fromLocal8Bit(process->readAllStandardOutput()).trimmed());
    });
    const auto finish = [=](bool ok) {
        status->setText(ok ? "Build complete." : "Build failed. Check the log below and Client/README.md.");
        window->setAttribute(Qt::WA_DeleteOnClose);
        if (!window->isVisible())
            window->deleteLater();
    };
    QObject::connect(process, &QProcess::finished, window, [=](int code, QProcess::ExitStatus state) {
        finish(code == 0 && state == QProcess::NormalExit);
    });
    QObject::connect(process, &QProcess::errorOccurred, window, [=](QProcess::ProcessError error) {
        if (error == QProcess::FailedToStart) {
            log->appendPlainText(process->errorString());
            finish(false);
        }
    });
    window->show();
    process->start("/bin/bash", {"./Build.command"});
}
#endif

QString nextFolder(const QString &parent, QString title) {
    title.replace(QRegularExpression(R"([\x00-\x1f<>:"/\\|?*])"), "_");
    title = title.trimmed().left(80);
    if (title.isEmpty() || title == "." || title == "..")
        title = "My Game";
    const auto base = QDir(parent).filePath(title);
    auto path = base;
    for (int index = 2; QFileInfo::exists(path); ++index)
        path = base + QString(" %1").arg(index);
    return QDir::toNativeSeparators(path);
}

class Banner final : public QWidget {
    QPixmap image{360, 82};
    QString title;
    void paintEvent(QPaintEvent *) override {
        QPainter p(this);
        p.fillRect(rect(), QColor("#142642"));
        p.drawPixmap(width() - image.width(), 0, image);
        QLinearGradient fade(width() - image.width(), 0, width(), 0);
        fade.setColorAt(0, QColor("#142642"));
        fade.setColorAt(.35, QColor(20, 38, 66, 188));
        fade.setColorAt(1, QColor(20, 38, 66, 24));
        p.fillRect(rect(), fade);
        auto f = font();
        f.setBold(true);
        f.setLetterSpacing(QFont::AbsoluteSpacing, 1.4);
        f.setPixelSize(11);
        p.setFont(f);
        p.setPen(QColor("#81ead3"));
        p.drawText(24, 29, "EXPORT GAME");
        f.setLetterSpacing(QFont::AbsoluteSpacing, 0);
        f.setPixelSize(23);
        p.setFont(f);
        p.setPen(Qt::white);
        p.drawText(23, 59, p.fontMetrics().elidedText(title, Qt::ElideRight, width() - 170));
    }

  public:
    explicit Banner(const Project &project) : title(project.title) {
        setFixedHeight(image.height());
        image.fill(QColor("#142642"));
        QPainter p(&image);
        const auto map = project.maps.constFind(project.startMap);
        if (map == project.maps.cend())
            return;
        const QPoint corner(qBound(0, project.start.x() - 14, qMax(0, map->size.width() - 20)),
                            qBound(0, project.start.y() - 2, qMax(0, map->size.height() - 5)));
        p.translate(-corner * 18);
        Tiles(project).draw(p, map.value(), QRect(corner, QSize(20, 5)).intersected(map->bounds()), 18);
        p.drawImage(QRect(project.start * 18, QSize(18, 18)), sprite(project.graphic));
    }
};

class ExportDialog final : public QDialog {
    Project &project;
    QComboBox *platform = new QComboBox;
    QPushButton *offline = new QPushButton("Offline"), *online = new QPushButton("Online");
    QLineEdit *host = new QLineEdit, *accounts = new QLineEdit, *folder = new QLineEdit;
    QSpinBox *port = new QSpinBox;
    QLineEdit *appId = new QLineEdit;
    QWidget *mobile = new QWidget;
    QCheckBox *server = new QCheckBox("Include server, registration page and admin dashboard");
    QWidget *connection = new QWidget, *options = new QWidget;
    QPushButton *submit = new QPushButton("Export Game"), *cancel = new QPushButton("Cancel");
    QLabel *summary = new QLabel, *advice = new QLabel;
    QProgressBar *progress = new QProgressBar;
    bool busy = false;

    static QLabel *caption(const QString &text) {
        auto *label = new QLabel(text);
        label->setObjectName("caption");
        return label;
    }
    Distribution settings() const {
        Distribution d;
        d.platform = platform->currentData().toString();
        d.touch = project.distribution.touch;
        d.appId = mobilePlatform(d.platform) ? appId->text().trimmed() : project.distribution.appId;
        d.online = online->isChecked();
        if (d.online) {
            d.host = host->text().trimmed();
            d.port = port->value();
            d.accountUrl = accounts->text().trimmed();
            if (d.accountUrl.endsWith('/'))
                d.accountUrl.chop(1);
            d.includeServer = server->isChecked();
        }
        return d;
    }
    QString destination() const { return QDir::fromNativeSeparators(folder->text().trimmed()); }
    void refresh() {
        const auto d = settings();
        const bool phone = mobilePlatform(d.platform);
        mobile->setVisible(phone);
        connection->setVisible(d.online);
        server->setVisible(d.online);
        const bool local = QHostAddress(d.host).isLoopback() || d.host == "localhost";
        advice->setText(
            phone && d.online && local     ? "Use a reachable server and HTTPS account service on a phone."
            : phone && d.platform == "ios" ? "Build the exported project with Qt for iOS and Xcode on a Mac."
            : phone     ? "Build an APK or app bundle with Qt for Android, the Android SDK and NDK."
            : !d.online ? "Players open the game and play without an account or internet connection."
            : local     ? "Local testing only. Use the server’s IP or hostname before sharing the game."
                        : "Players sign in to this world. Use a trusted network for game traffic.");
        auto error = distributionError(d);
        if (phone && d.appId.isEmpty())
            error = "Enter an app ID such as com.example.mygame.";
        const QFileInfo output(destination());
        if (error.isEmpty() && (destination().isEmpty() || !output.isAbsolute() || !output.dir().exists()))
            error = "Enter a new folder path inside an existing directory.";
        if (error.isEmpty() && (output.exists() || output.isSymLink()))
            error = "This folder already exists. Choose a new name.";
        if (platform->currentIndex() < 0)
            error = "No compatible player installed for this platform.";
        submit->setEnabled(error.isEmpty());
        summary->setStyleSheet(error.isEmpty() ? "color: #22634e" : "color: #ae372c");
        summary->setText(!error.isEmpty() ? error
                         : phone ? "Build and sign the app using Client/README.md. Keep the project private."
                         : d.includeServer ? "Share only the Client folder. Keep the Server folder private."
                                           : "Share the Client folder with players.");
    }
    void reject() override {
        if (!busy)
            QDialog::reject();
    }
    void run() {
        if (busy || !submit->isEnabled())
            return;
        const auto path = destination();
        project.distribution = settings();
        busy = true;
        options->setEnabled(false);
        submit->setEnabled(false);
        cancel->setEnabled(false);
        progress->show();
        summary->setText("Checking scripts and packaging the game…");
        QString error;
        bool ok = false;
        QEventLoop wait;
        auto *worker = QThread::create([&] { ok = exportRelease(project, path, error); });
        connect(worker, &QThread::finished, &wait, &QEventLoop::quit);
        worker->start();
        wait.exec();
        worker->wait();
        delete worker;
        busy = false;
        progress->hide();
        if (!ok) {
            options->setEnabled(true);
            cancel->setEnabled(true);
            refresh();
            QMessageBox::warning(this, "Export Game", error);
            return;
        }
        const auto &d = project.distribution;
        const bool phone = mobilePlatform(d.platform);
        QMessageBox done(QMessageBox::Information, "Game Exported",
                         phone ? "Your mobile project is ready." : "Your game is ready.", QMessageBox::Ok,
                         this);
        done.setTextFormat(Qt::PlainText);
        done.setInformativeText(
            QDir::toNativeSeparators(path) +
            (phone ? "\n\nFollow Client/README.md to build and sign the app before sharing it."
                   : "\n\nShare the Client folder with players.") +
            (d.includeServer ? "\nKeep Server private. See Server/README.md to deploy." : ""));
        auto *open = done.addButton("Open Folder", QMessageBox::ActionRole);
#ifdef Q_OS_MACOS
        auto *build = phone ? done.addButton(d.platform == "ios" ? "Create Xcode Project" : "Build Debug APK",
                                             QMessageBox::ActionRole)
                            : nullptr;
#endif
        done.exec();
        if (done.clickedButton() == open)
            QDesktopServices::openUrl(QUrl::fromLocalFile(path));
#ifdef Q_OS_MACOS
        if (build && done.clickedButton() == build)
            startMobileBuild(parentWidget(), QDir(path).filePath("Client"), d.platform);
#endif
        accept();
    }

  public:
    ExportDialog(QWidget *parent, Project &game, const QString &path) : QDialog(parent), project(game) {
        setObjectName("exportGameDialog");
        setWindowTitle("Export Game");
        options->setFixedWidth(580);
        setStyleSheet(R"(
            QDialog#exportGameDialog { background: #f7f9fc; }
            QLabel, QCheckBox { color: #1b2d45; font-size: 13px; }
            QLabel#caption { font-weight: 600; }
            QLabel#hint { font-size: 12px; color: #4b607a; }
            QLineEdit, QSpinBox, QComboBox { color: #14253a; font-size: 13px; background: white;
                padding: 6px 8px; border: 1px solid #bbc9d9; border-radius: 5px; min-height: 17px; }
            QLineEdit:focus, QSpinBox:focus, QComboBox:focus { border-color: #306ec5; }
            QPushButton { padding: 7px 15px; color: #1b2d45; background: white;
                border: 1px solid #bbc9d9; border-radius: 5px; font-weight: 600; }
            QPushButton:hover { background: #edf4fc; }
            QPushButton:checked { color: #1956a5; background: #e0edff; border-color: #3777ca; }
            QPushButton#exportNow { background: #235fac; color: white; border-color: #195395; }
            QPushButton#exportNow:hover { background: #184f98; }
            QPushButton:disabled, QPushButton#exportNow:disabled { background: #e1e7ef; color: #66798f; border-color: #ced8e6; }
            QCheckBox { spacing: 7px; }
            QFrame#separator { background: #d3dce6; }
        )");
        auto *root = new QVBoxLayout(this);
        root->setSizeConstraint(QLayout::SetFixedSize);
        root->setContentsMargins(0, 0, 0, 18);
        root->setSpacing(0);
        root->addWidget(new Banner(project));
        root->addWidget(options);
        auto *form = new QVBoxLayout(options);
        form->setContentsMargins(24, 18, 24, 15);
        form->setSpacing(10);
        auto *top = new QGridLayout;
        top->setHorizontalSpacing(8);
        top->setVerticalSpacing(6);
        top->addWidget(caption("Client platform"), 0, 0);
        top->addWidget(caption("Game mode"), 0, 1, 1, 2);
        const auto &d = project.distribution;
        platform->setObjectName("clientPlatform");
        const auto targets = clientPlatforms();
        for (const auto &target : targets) {
            platform->addItem(target.label + (target.available() ? "" : "  (not installed)"), target.id);
            if (!target.available()) {
                auto *model = qobject_cast<QStandardItemModel *>(platform->model());
                model->item(platform->count() - 1)->setEnabled(false);
            }
        }
        int index = platform->findData(d.platform);
        if (d.platform.isEmpty()) {
            index = -1;
            for (int i = 0; i < targets.size(); ++i)
                if (targets.at(i).available()) {
                    index = i;
                    break;
                }
        }
        platform->setPlaceholderText("Choose an installed platform");
        platform->setCurrentIndex(index >= 0 && targets.at(index).available() ? index : -1);
        platform->setToolTip("Additional player templates can be installed in " + platformFolder());
        top->addWidget(platform, 1, 0);
        top->setColumnStretch(0, 2);
        auto *modes = new QButtonGroup(this);
        offline->setObjectName("offlineMode");
        online->setObjectName("onlineMode");
        for (auto *mode : {offline, online}) {
            mode->setAutoDefault(false);
            mode->setCheckable(true);
            modes->addButton(mode);
            const auto column = mode == offline ? 1 : 2;
            top->addWidget(mode, 1, column);
            top->setColumnStretch(column, 1);
            connect(mode, &QPushButton::clicked, this, &ExportDialog::refresh);
        }
        (d.online ? online : offline)->setChecked(true);
        form->addLayout(top);
        advice->setObjectName("hint");
        advice->setWordWrap(true);
        form->addWidget(advice);
        auto *app = new QHBoxLayout(mobile);
        app->setContentsMargins(0, 0, 0, 0);
        app->addWidget(caption("App ID"));
        appId->setObjectName("mobileAppId");
        appId->setMaxLength(150);
        appId->setText(d.appId.isEmpty() ? defaultAppId(project) : d.appId);
        appId->setPlaceholderText("com.example.mygame");
        app->addWidget(appId, 1);
        auto *controls = new QPushButton("Touch Controls…");
        controls->setObjectName("touchControls");
        controls->setAutoDefault(false);
        app->addWidget(controls);
        connect(controls, &QPushButton::clicked, this, [this] {
            if (touchDialog(this, project))
                refresh();
        });
        form->addWidget(mobile);
        auto *network = new QGridLayout(connection);
        network->setContentsMargins(0, 3, 0, 4);
        network->setHorizontalSpacing(12);
        network->setVerticalSpacing(6);
        network->addWidget(caption("Server IP or hostname"), 0, 0);
        network->addWidget(caption("Game port"), 0, 1);
        host->setObjectName("serverHost");
        host->setText(d.host);
        port->setObjectName("serverPort");
        port->setRange(1, 65535);
        port->setValue(d.port);
        network->addWidget(host, 1, 0);
        network->addWidget(port, 1, 1);
        network->setColumnStretch(0, 3);
        network->setColumnStretch(1, 1);
        network->addWidget(caption("Account service URL"), 2, 0, 1, 2);
        accounts->setObjectName("accountUrl");
        accounts->setText(d.accountUrl);
        accounts->setPlaceholderText("https://accounts.example.com");
        network->addWidget(accounts, 3, 0, 1, 2);
        auto *loginHint =
            new QLabel("Players register on the web. Edit the login screen in F11 → LoginScreen.");
        loginHint->setObjectName("hint");
        loginHint->setWordWrap(true);
        auto *preview = new QPushButton("Preview Login…");
        preview->setObjectName("previewLogin");
        preview->setAutoDefault(false);
        connect(preview, &QPushButton::clicked, this, [this] {
            auto sample = project;
            sample.distribution = settings();
            previewLogin(this, sample);
        });
        network->addWidget(loginHint, 4, 0);
        network->addWidget(preview, 4, 1);
        form->addWidget(connection);
        auto *separator = new QFrame;
        separator->setObjectName("separator");
        separator->setFixedHeight(1);
        form->addWidget(separator);
        server->setObjectName("includeServer");
        server->setChecked(!d.online || d.includeServer);
        form->addWidget(server);
        form->addWidget(caption("New output folder"));
        auto *line = new QHBoxLayout;
        folder->setObjectName("exportFolder");
        const auto home = path.isEmpty() ? QStandardPaths::writableLocation(QStandardPaths::DesktopLocation)
                                         : QFileInfo(path).absolutePath();
        folder->setText(nextFolder(QDir(home).exists() ? home : QDir::homePath(), game.title));
        auto *browse = new QPushButton("Browse…");
        browse->setAutoDefault(false);
        connect(browse, &QPushButton::clicked, this, [this] {
            const auto parent = QFileDialog::getExistingDirectory(this, "Choose Parent Folder",
                                                                  QFileInfo(destination()).absolutePath());
            if (!parent.isEmpty())
                folder->setText(nextFolder(parent, project.title));
        });
        line->addWidget(folder, 1);
        line->addWidget(browse);
        form->addLayout(line);
        summary->setObjectName("exportSummary");
        summary->setWordWrap(true);
        form->addWidget(summary);
        progress->setRange(0, 0);
        progress->setFixedHeight(5);
        progress->hide();
        root->addWidget(progress);
        auto *buttons = new QHBoxLayout;
        buttons->setSpacing(9);
        buttons->setContentsMargins(24, 0, 24, 0);
        buttons->addStretch();
        buttons->addWidget(cancel);
        submit->setDefault(true);
        submit->setObjectName("exportNow");
        buttons->addWidget(submit);
        root->addLayout(buttons);
        connect(cancel, &QPushButton::clicked, this, &QDialog::reject);
        connect(submit, &QPushButton::clicked, this, &ExportDialog::run);
        connect(server, &QCheckBox::toggled, this, &ExportDialog::refresh);
        connect(platform, &QComboBox::currentIndexChanged, this, &ExportDialog::refresh);
        connect(port, &QSpinBox::valueChanged, this, &ExportDialog::refresh);
        for (auto *field : {accounts, host, folder, appId})
            connect(field, &QLineEdit::textChanged, this, &ExportDialog::refresh);
        connect(host, &QLineEdit::textEdited, this, [this](const QString &value) {
            if (accounts->isModified() || !validServerHost(value))
                return;
            QUrl address;
            address.setHost(value);
            address.setScheme("https");
            accounts->setText(QHostAddress(value).isLoopback() || value == "localhost"
                                  ? "http://127.0.0.1:8089"
                                  : address.toString());
        });
        accounts->setModified(d.online);
        refresh();
    }
};
} // namespace

bool exportDialog(QWidget *parent, Project &project, const QString &path) {
    ExportDialog dialog(parent, project, path);
    return dialog.exec() == QDialog::Accepted;
}
} // namespace rpg
