#include "online.h"
#include "play.h"
#include <QtWidgets>

namespace rpg {
namespace {
QLabel *label(const QString &text, const QString &id = {}) {
    auto *widget = new QLabel;
    widget->setObjectName(id);
    widget->setTextFormat(Qt::PlainText);
    widget->setText(text);
    return widget;
}

QPushButton *button(const QString &text, const QString &id) {
    auto *widget = new QPushButton(text);
    widget->setObjectName(id);
    widget->setAutoDefault(false);
    return widget;
}

class OnlineCanvas final : public QWidget {
    FrameRenderer renderer;
    QString message = "Connecting to the world…";

    void paintEvent(QPaintEvent *) override {
        QPainter painter(this);
        if (message.isEmpty()) {
            renderer.paint(painter);
            return;
        }
        painter.fillRect(rect(), QColor("#151d30"));
        painter.setPen(QColor("#eef4ff"));
        painter.drawText(rect().adjusted(38, 28, -38, -28), Qt::AlignCenter | Qt::TextWordWrap, message);
    }

  public:
    explicit OnlineCanvas(const Project &p) : renderer(p) {
        setObjectName("onlineCanvas");
        setFixedSize(640, 480);
        setFocusPolicy(Qt::StrongFocus);
    }
    void showFrame(const Frame &frame) {
        message.clear();
        renderer.present(frame);
        update();
    }
    void disconnected(const QString &reason) {
        message = "Disconnected\n\n" + reason + "\n\nPress Esc to return.";
        update();
    }
};

class OnlineGame final : public QDialog {
    const Project &project;
    const OnlineOptions options;
    WorldClient client;
    OnlineCanvas *canvas;
    QLabel *count = label("Connecting…", "onlineCount");
    QLabel *mapName = label("Joining world", "onlineMap");
    QListWidget *players = new QListWidget;
    QPlainTextEdit *log = new QPlainTextEdit;
    QLineEdit *chat = new QLineEdit;
    QPushButton *send = button("Send", "sendChat");
    QTimer timer;
    QStringList pressed, held;
    bool connected = false;
    int currentMap = 0;

    void clearKeys() {
        held.clear();
        pressed.clear();
        if (connected)
            client.sendInput({}, {});
    }
    bool eventFilter(QObject *object, QEvent *event) override {
        if (object == chat) {
            if (event->type() == QEvent::FocusIn)
                clearKeys();
            if (event->type() == QEvent::KeyPress) {
                const auto key = static_cast<QKeyEvent *>(event)->key();
                if (key == Qt::Key_Escape) {
                    chat->clear();
                    canvas->setFocus();
                    return true;
                }
                if (key == Qt::Key_Return || key == Qt::Key_Enter) {
                    sendMessage();
                    return true;
                }
            }
        }
        return QDialog::eventFilter(object, event);
    }
    void changeEvent(QEvent *event) override {
        if (event->type() == QEvent::ActivationChange && !isActiveWindow())
            clearKeys();
        QDialog::changeEvent(event);
    }
    void keyPressEvent(QKeyEvent *event) override {
        if (event->isAutoRepeat())
            return;
        if (!connected) {
            if (event->key() == Qt::Key_Escape)
                reject();
            return;
        }
        if (chat->hasFocus())
            return;
        if (event->key() == Qt::Key_T) {
            chat->setFocus();
            return;
        }
        const auto key = QKeySequence(event->key()).toString(QKeySequence::PortableText).toLower();
        if (key.isEmpty())
            return;
        held.removeAll(key);
        held.append(key);
        pressed.append(key);
    }
    void keyReleaseEvent(QKeyEvent *event) override {
        if (!event->isAutoRepeat())
            held.removeAll(QKeySequence(event->key()).toString(QKeySequence::PortableText).toLower());
    }
    void sendMessage() {
        const QString text = chat->text().trimmed();
        if (connected && !text.isEmpty())
            client.sendChat(text);
        chat->clear();
        canvas->setFocus();
    }
    void status(int mapId, int online, const QStringList &nearby) {
        count->setText(QString("%1 online").arg(online));
        if (currentMap != mapId) {
            currentMap = mapId;
            const auto map = project.maps.constFind(mapId);
            const auto title = map == project.maps.cend() ? QString("Map %1").arg(mapId) : map->name;
            mapName->setText(mapName->fontMetrics().elidedText(title, Qt::ElideRight, 207));
            log->clear();
            log->appendPlainText("Entered " + title + ".");
        }
        players->clear();
        auto *self = new QListWidgetItem(options.name + " (you)", players);
        self->setForeground(QColor("#74e4c6"));
        players->addItems(nearby);
    }

  public:
    OnlineGame(QWidget *parent, const Project &p, const OnlineOptions &opts)
        : QDialog(parent), project(p), options(opts), client(p, this), canvas(new OnlineCanvas(p)) {
        setObjectName("onlinePlay");
        setWindowTitle(project.title + " — " + options.name);
        setStyleSheet(R"(
            QDialog#onlinePlay { background: #1d283c; }
            QLabel { color: #b5c6df; font-size: 12px; font-weight: bold; }
            QLabel#onlineMap { color: #ffffff; font-size: 17px; }
            QLabel#onlineCount { color: #74e4c6; }
            QListWidget, QPlainTextEdit, QLineEdit {
                background: #121c2e; color: #eff5ff; padding: 5px;
                border: 1px solid #36475e; border-radius: 4px; font-size: 13px;
                selection-background-color: #32558b;
            }
            QLineEdit:focus { border: 1px solid #74e4c6; }
            QListWidget::item { padding: 2px 0; }
            QPushButton { background: #34445e; color: white; padding: 6px 12px; border-radius: 4px; }
            QPushButton:hover { background: #465d81; }
            QPushButton#sendChat:enabled { background: #237464; }
            QPushButton#sendChat:hover { background: #318e7b; }
        )");
        auto *layout = new QHBoxLayout(this);
        layout->setContentsMargins(0, 0, 0, 0);
        layout->setSpacing(0);
        layout->addWidget(canvas);
        auto *panel = new QWidget;
        panel->setFixedSize(246, 480);
        layout->addWidget(panel);
        auto *side = new QVBoxLayout(panel);
        side->setContentsMargins(13, 12, 13, 12);
        side->setSpacing(8);
        auto *bar = new QHBoxLayout;
        auto *leave = button("Leave", "leaveWorld");
        leave->setFocusPolicy(Qt::NoFocus);
        bar->addWidget(count, 1);
        bar->addWidget(leave);
        side->addLayout(bar);
        side->addWidget(mapName);
        side->addWidget(label("Players on this map"));
        players->setObjectName("playerList");
        players->setFocusPolicy(Qt::NoFocus);
        players->setSelectionMode(QAbstractItemView::NoSelection);
        side->addWidget(players, 2);
        side->addWidget(label("Map chat"));
        log->setObjectName("chatLog");
        log->setReadOnly(true);
        log->setFocusPolicy(Qt::NoFocus);
        log->setMaximumBlockCount(150);
        side->addWidget(log, 3);
        auto *compose = new QHBoxLayout;
        chat->setObjectName("onlineChat");
        chat->setMaxLength(240);
        chat->setPlaceholderText("T to chat");
        chat->setEnabled(false);
        chat->installEventFilter(this);
        send->setFocusPolicy(Qt::NoFocus);
        send->setEnabled(false);
        compose->addWidget(chat, 1);
        compose->addWidget(send);
        side->addLayout(compose);
        setFixedSize(canvas->width() + panel->width(), canvas->height());
        connect(leave, &QPushButton::clicked, this, &QDialog::reject);
        connect(send, &QPushButton::clicked, this, &OnlineGame::sendMessage);
        connect(&client, &WorldClient::joined, this, [this] {
            connected = true;
            chat->setEnabled(true);
            send->setEnabled(true);
            canvas->setFocus();
            timer.start(16);
        });
        connect(&client, &WorldClient::frameReceived, canvas, &OnlineCanvas::showFrame);
        connect(&client, &WorldClient::statusChanged, this, &OnlineGame::status);
        connect(&client, &WorldClient::chatReceived, this,
                [this](const QString &name, const QString &message) {
                    log->appendPlainText(name.isEmpty() ? message : name + "   " + message);
                });
        connect(&client, &WorldClient::ended, this, [this](const QString &reason) {
            connected = false;
            timer.stop();
            if (reason.isEmpty()) {
                accept();
                return;
            }
            count->setText("Disconnected");
            players->clear();
            chat->setEnabled(false);
            send->setEnabled(false);
            canvas->disconnected(reason);
            canvas->setFocus();
        });
        connect(this, &QDialog::finished, this, [this] {
            connected = false;
            timer.stop();
            disconnect(&client, nullptr, this, nullptr);
            client.leave();
        });
        timer.setTimerType(Qt::PreciseTimer);
        connect(&timer, &QTimer::timeout, this, [this] {
            client.sendInput(pressed, held);
            pressed.clear();
            canvas->update();
        });
        QTimer::singleShot(0, this, [this] {
            if (isVisible())
                client.start(options);
        });
    }
};

// A lobby owns every local connection, including the temporary two-player preview.
class Lobby final : public QDialog {
    const Project &project;
    std::unique_ptr<QTemporaryDir> preview;
    std::unique_ptr<WorldServer> server;
    QList<OnlineGame *> games;
    QLineEdit *name = new QLineEdit;
    QButtonGroup *avatars = new QButtonGroup(this);
    QLineEdit *host = new QLineEdit("127.0.0.1");
    QSpinBox *port = new QSpinBox;
    QCheckBox *lan = new QCheckBox("Allow trusted LAN connections");
    QPushButton *start = button("Start server", "startServer");
    QPushButton *join = button("Join world", "joinWorld");
    QPushButton *test = button("Test with two players", "testTwoPlayers");
    QLabel *status = label({}, "serverStatus");
    QString previousHost;
    int previousPort = WorldPort;
    bool previousLan = false;

    void showStatus() {
        if (!server) {
            status->setText("Enter a server address to join, or start a world here.");
            return;
        }
        const QString mode = preview ? "Local preview" : lan->isChecked() ? "LAN server" : "Local server";
        status->setText(QString("%1   •   Port %2   •   %3 online")
                            .arg(mode)
                            .arg(server->port())
                            .arg(server->playerCount()));
    }
    void hosting(bool running) {
        start->setText(running ? "Stop server" : "Start server");
        host->setEnabled(!running);
        port->setEnabled(!running);
        lan->setEnabled(!running);
        test->setEnabled(!running);
        showStatus();
    }
    void stop() {
        if (server) {
            server->stop();
            host->setText(previousHost);
            port->setValue(previousPort);
            lan->setChecked(previousLan);
        }
        server.reset();
        preview.reset();
        hosting(false);
    }
    bool listen(bool localTest) {
        QString error;
        const bool shared = !localTest && lan->isChecked();
        const QHostAddress bind(shared ? QHostAddress::AnyIPv4 : QHostAddress::LocalHost);
        if (localTest) {
            preview = std::make_unique<QTemporaryDir>();
            if (!preview->isValid()) {
                status->setText(preview->errorString());
                preview.reset();
                return false;
            }
        }
        previousHost = host->text();
        previousPort = port->value();
        previousLan = lan->isChecked();
        server = std::make_unique<WorldServer>(project);
        connect(server.get(), &WorldServer::populationChanged, this, &Lobby::showStatus);
        connect(server.get(), &WorldServer::warning, status, &QLabel::setText);
        const auto path = preview ? preview->filePath("world") : worldDirectory(project);
        if (!server->listen(bind, localTest ? 0 : port->value(), path, error)) {
            stop();
            status->setText(error);
            return false;
        }
        host->setText("127.0.0.1");
        port->setValue(server->port());
        lan->setChecked(shared);
        hosting(true);
        return true;
    }
    OnlineGame *launch(OnlineOptions options) {
        if (server) {
            options.host = "127.0.0.1";
            options.port = server->port();
            if (preview)
                options.profileDir = preview->filePath("profiles");
        }
        auto *game = new OnlineGame(this, project, options);
        game->setAttribute(Qt::WA_DeleteOnClose);
        games << game;
        connect(game, &QDialog::finished, this, [this, game] { games.removeOne(game); });
        game->show();
        game->activateWindow();
        return game;
    }
    void play(bool pair) {
        OnlineOptions opts;
        opts.name = name->text().trimmed();
        opts.graphic = avatars->checkedId();
        opts.host = host->text().trimmed();
        opts.port = port->value();
        if (!validPlayerName(opts.name)) {
            status->setText("Use 1–16 letters, numbers, underscores or hyphens for the name.");
            name->setFocus();
            return;
        }
        if (!pair) {
            if (opts.host.isEmpty()) {
                status->setText("Enter the world server address.");
                host->setFocus();
                return;
            }
            launch(opts);
            return;
        }
        if (server || !listen(true))
            return;
        auto *first = launch(opts);
        opts.name = opts.name.compare("Player2", Qt::CaseInsensitive) ? "Player2" : "Player1";
        opts.graphic = opts.graphic % 3 + 1;
        auto *second = launch(opts);
        const auto area = screen()->availableGeometry();
        first->move(area.topLeft() + QPoint(10, 32));
        second->move(qMax(area.left(), area.right() - second->width() - 10),
                     qMax(area.top() + 32, area.bottom() - second->height() - 10));
    }

  public:
    Lobby(QWidget *parent, const Project &p) : QDialog(parent), project(p) {
        setWindowTitle("Multiplayer");
        setObjectName("multiplayerLobby");
        setFixedWidth(496);
        setStyleSheet(R"(
            QDialog#multiplayerLobby { background: #f3f5f8; }
            QLabel, QCheckBox { color: #23344c; }
            QFrame#banner { background: #1e324f; }
            QLabel#worldTitle { font-size: 21px; font-weight: bold; color: white; }
            QLabel#worldMode { font-size: 12px; color: #8ce1ca; font-weight: bold; }
            QLabel#field { font-size: 12px; font-weight: bold; color: #304560; }
            QLineEdit, QSpinBox { border: 1px solid #b3c0d1; border-radius: 4px; padding: 7px; background: white; color: #162941; }
            QLineEdit:focus, QSpinBox:focus { border: 1px solid #2b6bc8; }
            QPushButton { background: white; color: #20354e; border: 1px solid #b3c0d1; padding: 7px 13px; border-radius: 4px; }
            QPushButton:hover { background: #edf6ff; border-color: #4881c2; }
            QPushButton#joinWorld { background: #2464ad; color: white; border-color: #245da0; font-weight: bold; }
            QPushButton#joinWorld:hover { background: #175193; }
            QPushButton:disabled { background: #e7ebf0; color: #768396; }
            QToolButton { background: #e5ebf2; border: 1px solid #c7d3e0; border-radius: 5px; }
            QToolButton:checked { background: #daeaff; border: 2px solid #2464ad; }
            QLabel#serverStatus { color: #233f62; background: #e3ebf5; padding: 10px; border-radius: 4px; }
            QLabel#notice { font-size: 12px; color: #495e77; }
        )");
        auto *outer = new QVBoxLayout(this);
        outer->setContentsMargins(0, 0, 0, 0);
        auto *banner = new QFrame;
        banner->setObjectName("banner");
        auto *title = new QVBoxLayout(banner);
        title->setContentsMargins(20, 16, 20, 16);
        title->addWidget(label("MULTIPLAYER", "worldMode"));
        auto *world = label({}, "worldTitle");
        world->ensurePolished();
        world->setText(world->fontMetrics().elidedText(project.title, Qt::ElideRight, 446));
        title->addWidget(world);
        outer->addWidget(banner);
        auto *form = new QGridLayout;
        form->setContentsMargins(20, 10, 20, 18);
        form->setHorizontalSpacing(14);
        form->setVerticalSpacing(10);
        form->setColumnStretch(0, 1);
        form->addWidget(label("Character name", "field"), 0, 0);
        form->addWidget(label("Avatar", "field"), 0, 1);
        name->setObjectName("onlineName");
        name->setText(validPlayerName(project.hero) ? project.hero : "Player1");
        name->setMaxLength(16);
        form->addWidget(name, 1, 0);
        auto *characters = new QHBoxLayout;
        for (int i = 1; i <= 3; ++i) {
            auto *choice = new QToolButton;
            choice->setObjectName(QString("avatar%1").arg(i));
            choice->setAccessibleName(QString("Avatar %1").arg(i));
            choice->setCheckable(true);
            choice->setIcon(QPixmap::fromImage(sprite(i)));
            choice->setIconSize({32, 32});
            choice->setFixedSize(46, 43);
            avatars->addButton(choice, i);
            characters->addWidget(choice);
        }
        avatars->button(qBound(1, project.graphic, 3))->setChecked(true);
        form->addLayout(characters, 1, 1);
        form->addWidget(label("Server address", "field"), 2, 0);
        form->addWidget(label("Port", "field"), 2, 1);
        host->setObjectName("onlineHost");
        port->setObjectName("onlinePort");
        port->setRange(1, 65535);
        port->setValue(WorldPort);
        form->addWidget(host, 3, 0);
        form->addWidget(port, 3, 1);
        lan->setObjectName("onlineLan");
        form->addWidget(lan, 4, 0);
        form->addWidget(start, 4, 1);
        status->setWordWrap(true);
        form->addWidget(status, 5, 0, 1, 2);
        auto *notice = label("Use trusted networks only. Traffic is unencrypted. Character keys are stored "
                             "on this computer. Closing this lobby stops its server.",
                             "notice");
        notice->setWordWrap(true);
        form->addWidget(notice, 6, 0, 1, 2);
        auto *footer = new QHBoxLayout;
        auto *close = button("Close", "closeLobby");
        test->setToolTip("Open two players on a temporary local world. Test progress is discarded.");
        footer->addWidget(test);
        footer->addStretch();
        footer->addWidget(close);
        footer->addWidget(join);
        join->setDefault(true);
        form->addLayout(footer, 7, 0, 1, 2);
        outer->addLayout(form);
        showStatus();
        connect(close, &QPushButton::clicked, this, &QDialog::reject);
        connect(join, &QPushButton::clicked, this, [this] { play(false); });
        connect(test, &QPushButton::clicked, this, [this] { play(true); });
        connect(start, &QPushButton::clicked, this, [this] {
            if (server)
                stop();
            else
                listen(false);
        });
    }
    ~Lobby() override {
        while (!games.isEmpty())
            games.takeLast()->reject();
        stop();
    }
};
} // namespace

void multiplayerDialog(QWidget *parent, const Project &project) {
    Lobby lobby(parent, project);
    lobby.exec();
}

void playOnline(QWidget *parent, const Project &project, const OnlineOptions &options) {
    OnlineGame game(parent, project, options);
    game.exec();
}
} // namespace rpg
