#include "dialogs.h"
#include "online.h"
#include "play.h"
#include "touch.h"
#include <QNetworkAccessManager>
#include <QNetworkReply>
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

QHBoxLayout *avatarChoices(QButtonGroup *avatars, int selected, QSize size, int pixels) {
    auto *characters = new QHBoxLayout;
    for (int i = 1; i <= 3; ++i) {
        auto *choice = new QToolButton;
        choice->setObjectName(QString("avatar%1").arg(i));
        choice->setAccessibleName(QString("Avatar %1").arg(i));
        choice->setCheckable(true);
        choice->setIcon(QPixmap::fromImage(sprite(i).scaled(pixels, pixels)));
        choice->setIconSize({pixels, pixels});
        choice->setFixedSize(size);
        avatars->addButton(choice, i);
        characters->addWidget(choice);
    }
    avatars->button(qBound(1, selected, 3))->setChecked(true);
    return characters;
}

class OnlineCanvas final : public QWidget {
    FrameRenderer renderer;
    QString message = "Connecting to the world…";

    void paintEvent(QPaintEvent *) override {
        QPainter painter(this);
        if (message.isEmpty()) {
            controls.paint(painter, renderer);
            return;
        }
        painter.fillRect(rect(), QColor("#151d30"));
        painter.setPen(QColor("#eef4ff"));
        painter.drawText(rect().adjusted(38, 28, -38, -28), Qt::AlignCenter | Qt::TextWordWrap, message);
    }

  public:
    TouchControls controls;
    explicit OnlineCanvas(const Project &p) : renderer(p), controls(this, p) {
        setObjectName("onlineCanvas");
        if (!isMobile(p))
            setFixedSize(640, 480);
        setFocusPolicy(Qt::StrongFocus);
    }
    void showFrame(const Frame &frame) {
        message.clear();
        renderer.present(frame);
        update();
    }
    void disconnected(const QString &reason, bool mobile) {
        message = "Disconnected\n\n" + reason + (mobile ? "" : "\n\nPress Esc to return.");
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
    QStackedLayout *pages = nullptr;
    QPushButton *chatButton = nullptr;
    QTimer timer;
    QStringList pressed, held;
    bool connected = false;
    int currentMap = 0;

    void clearKeys() {
        held.clear();
        pressed.clear();
        canvas->controls.clear();
        if (connected)
            client.sendInput({}, {});
    }
    void showChat(bool open) {
        clearKeys();
        pages->setCurrentIndex(open ? 1 : 0);
        if (!open) {
            QGuiApplication::inputMethod()->hide();
            canvas->setFocus();
        }
    }
    bool eventFilter(QObject *object, QEvent *event) override {
        if (object == chat) {
            if (event->type() == QEvent::FocusIn)
                clearKeys();
            if (event->type() == QEvent::KeyPress) {
                const auto key = static_cast<QKeyEvent *>(event)->key();
                if (key == Qt::Key_Escape) {
                    chat->clear();
                    if (pages)
                        showChat(false);
                    else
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
        if (pages && pages->currentIndex() == 1) {
            if (event->key() == Qt::Key_Escape || event->key() == Qt::Key_Back)
                showChat(false);
            return;
        }
        if (event->key() == Qt::Key_T) {
            if (pages)
                showChat(true);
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
        if (pages) {
            chat->clearFocus();
            QGuiApplication::inputMethod()->hide();
        } else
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
        auto *panel = new QWidget;
        auto *side = new QVBoxLayout(panel);
        side->setContentsMargins(13, 12, 13, 12);
        side->setSpacing(8);
        auto *bar = new QHBoxLayout;
        auto *leave = button("Leave", "leaveWorld");
        leave->setFocusPolicy(Qt::NoFocus);
        if (isMobile(p)) {
            resize(844, 390);
            pages = new QStackedLayout(this);
            pages->setContentsMargins(0, 0, 0, 0);
            auto *world = new QWidget;
            pages->addWidget(world);
            pages->addWidget(panel);
            // Keep the chat button outside the canvas' multitouch event filter.
            auto *view = new QGridLayout(world);
            view->setContentsMargins(0, 0, 0, 0);
            view->addWidget(canvas, 0, 0);
            chatButton = button("Leave", "openChat");
            chatButton->setFocusPolicy(Qt::NoFocus);
            chatButton->setFixedSize(78, 44);
            auto *corner = new QHBoxLayout;
            corner->setContentsMargins(0, 8, 12, 0);
            corner->addWidget(chatButton);
            view->addLayout(corner, 0, 0, Qt::AlignRight | Qt::AlignTop);
            auto *back = button("Back", "closeChat");
            for (auto *control : {back, leave, send})
                control->setMinimumSize(76, 44);
            bar->addWidget(back);
            mapName->setSizePolicy(QSizePolicy::Ignored, QSizePolicy::Preferred);
            bar->addWidget(mapName, 2);
            connect(back, &QPushButton::clicked, this, [this] { showChat(false); });
            connect(chatButton, &QPushButton::clicked, this, [this] {
                if (connected)
                    showChat(true);
                else
                    reject();
            });
            connect(qApp, &QGuiApplication::applicationStateChanged, this,
                    [this](Qt::ApplicationState state) {
                        if (state != Qt::ApplicationActive)
                            clearKeys();
                    });
        } else {
            auto *layout = new QHBoxLayout(this);
            layout->setContentsMargins(0, 0, 0, 0);
            layout->setSpacing(0);
            layout->addWidget(canvas);
            panel->setFixedSize(246, 480);
            layout->addWidget(panel);
            setFixedSize(canvas->width() + panel->width(), canvas->height());
        }
        bar->addWidget(count, 1);
        bar->addWidget(leave);
        side->addLayout(bar);
        players->setObjectName("playerList");
        players->setFocusPolicy(Qt::NoFocus);
        players->setSelectionMode(QAbstractItemView::NoSelection);
        log->setObjectName("chatLog");
        log->setReadOnly(true);
        log->setFocusPolicy(Qt::NoFocus);
        log->setMaximumBlockCount(150);
        auto *compose = new QHBoxLayout;
        chat->setObjectName("onlineChat");
        chat->setMaxLength(240);
        chat->setPlaceholderText(pages ? "Message this map" : "T to chat");
        chat->setEnabled(false);
        chat->installEventFilter(this);
        send->setFocusPolicy(Qt::NoFocus);
        send->setEnabled(false);
        compose->addWidget(chat, 1);
        compose->addWidget(send);
        if (pages) {
            // Keep the composer near the top, above the on-screen keyboard.
            chat->setMinimumHeight(44);
            QScroller::grabGesture(players->viewport(), QScroller::TouchGesture);
            QScroller::grabGesture(log->viewport(), QScroller::TouchGesture);
            side->addLayout(compose);
            auto *columns = new QGridLayout;
            columns->addWidget(label("Players on this map"), 0, 0);
            columns->addWidget(label("Map chat"), 0, 1);
            columns->addWidget(players, 1, 0);
            columns->addWidget(log, 1, 1);
            columns->setColumnStretch(0, 1);
            columns->setColumnStretch(1, 2);
            side->addLayout(columns);
        } else {
            side->addWidget(mapName);
            side->addWidget(label("Players on this map"));
            side->addWidget(players, 2);
            side->addWidget(label("Map chat"));
            side->addWidget(log, 3);
            side->addLayout(compose);
        }
        connect(leave, &QPushButton::clicked, this, &QDialog::reject);
        connect(send, &QPushButton::clicked, this, &OnlineGame::sendMessage);
        connect(&client, &WorldClient::joined, this, [this] {
            connected = true;
            if (chatButton)
                chatButton->setText("Chat");
            canvas->controls.clear();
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
            if (pages) {
                showChat(false);
                chatButton->setText("Leave");
            }
            canvas->disconnected(reason, pages != nullptr);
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
            client.sendInput(pressed + canvas->controls.takePressed(), held + canvas->controls.held());
            pressed.clear();
            canvas->update();
        });
        QTimer::singleShot(0, this, [this] {
            if (isVisible())
                client.start(options);
        });
    }
};

QImage loginImage(const QString &base64) {
    if (base64.isEmpty() || base64.size() > 6 * 1024 * 1024)
        return {};
    QBuffer input;
    input.setData(QByteArray::fromBase64(base64.toLatin1(), QByteArray::AbortOnBase64DecodingErrors));
    input.open(QIODevice::ReadOnly);
    QImageReader png(&input, "png");
    png.setAutoDetectImageFormat(false);
    const auto size = png.size();
    if (size.isEmpty() || size.width() > 4096 || size.height() > 4096)
        return {};
    return png.read();
}

QPixmap loginBackdrop(const Project &project, const QString &base64) {
    QPixmap result(768, 576);
    result.fill(QColor("#121c2e"));
    QPainter painter(&result);
    const auto image = loginImage(base64);
    const auto map = project.maps.constFind(project.startMap);
    if (!image.isNull()) {
        QRect crop({}, result.size().scaled(image.size(), Qt::KeepAspectRatio));
        crop.moveCenter(image.rect().center());
        painter.drawImage(result.rect(), image, crop);
    } else if (map != project.maps.cend()) {
        constexpr int scale = 48;
        const auto size = result.size() / scale;
        const QPoint origin(
            qBound(0, project.start.x() - size.width() / 2, qMax(0, map->size.width() - size.width())),
            qBound(0, project.start.y() - size.height() / 2, qMax(0, map->size.height() - size.height())));
        painter.translate(-origin * scale);
        Tiles(project).draw(painter, map.value(), {origin, size}, scale);
        painter.resetTransform();
        painter.fillRect(result.rect(), QColor(12, 22, 43, 90));
    }
    return result;
}

class AccountLogin final : public QDialog {
    QNetworkAccessManager network;
    const Distribution &destination;
    QPixmap backdrop;
    QScrollArea *scroll = nullptr;
    QLineEdit *name = new QLineEdit;
    QLineEdit *password = new QLineEdit;
    QButtonGroup *avatars = new QButtonGroup(this);
    QPushButton *play = button({}, "playGame");
    QLabel *hint = label({}, "nameHint");

    void paintEvent(QPaintEvent *) override {
        QPainter painter(this);
        QRect crop({}, size().scaled(backdrop.size(), Qt::KeepAspectRatio));
        crop.moveCenter(backdrop.rect().center());
        painter.drawPixmap(rect(), backdrop, crop);
    }
    void adjustForKeyboard() {
        // Android resizes the window with adjustResize. Other platforms can overlay the form.
#ifndef Q_OS_ANDROID
        const auto *keyboard = QGuiApplication::inputMethod();
        const auto bounds = keyboard->keyboardRectangle().toAlignedRect().intersected(rect());
        const auto covered =
            keyboard->isVisible() && bounds.bottom() == rect().bottom() ? bounds.height() : 0;
        layout()->setContentsMargins(16, 8, 16, 8 + covered);
#endif
        QTimer::singleShot(0, this, [this] {
            if (name->hasFocus() || password->hasFocus())
                scroll->ensureWidgetVisible(focusWidget(), 4, 4);
        });
    }
    void mobileLayout(QHBoxLayout *layout, QFrame *panel, Qt::Alignment alignment) {
        resize(844, 390);
        layout->setContentsMargins(16, 8, 16, 8);
        scroll = new QScrollArea;
        scroll->setStyleSheet("QScrollArea {background: transparent;}");
        scroll->viewport()->setAutoFillBackground(false);
        scroll->setFrameShape(QFrame::NoFrame);
        scroll->setWidgetResizable(true);
        scroll->setSizePolicy(QSizePolicy::Ignored, QSizePolicy::Ignored);
        scroll->setAlignment(Qt::AlignVCenter | alignment);
        scroll->setFocusPolicy(Qt::NoFocus);
        layout->addWidget(scroll);
        panel->setMaximumWidth(612);
        scroll->setWidget(panel);
        panel->setAutoFillBackground(false);
        QScroller::grabGesture(scroll->viewport(), QScroller::TouchGesture);
        auto *keyboard = QGuiApplication::inputMethod();
        connect(keyboard, &QInputMethod::keyboardRectangleChanged, this, &AccountLogin::adjustForKeyboard);
        connect(keyboard, &QInputMethod::visibleChanged, this, &AccountLogin::adjustForKeyboard);
        connect(qApp, &QApplication::focusChanged, this, [this](QWidget *, QWidget *next) {
            if (next == name || next == password)
                adjustForKeyboard();
        });
        name->setInputMethodHints(Qt::ImhNoAutoUppercase | Qt::ImhNoPredictiveText);
        connect(name, &QLineEdit::returnPressed, this, [this] { password->setFocus(); });
        connect(password, &QLineEdit::returnPressed, this, &AccountLogin::signIn);
        for (auto *edit : {name, password}) {
            edit->setMinimumHeight(44);
            edit->setFocusPolicy(Qt::ClickFocus);
        }
    }

    // An optional F11 layout places the actual native controls on a 768 x 576 canvas.
    // Validate before changing the default form so a missing control cannot lock players out.
    void customLayout(QFrame *panel, const QJsonObject &boxes) {
        if (boxes.isEmpty())
            return;
        QMap<QString, QRect> positions;
        for (auto it = boxes.constBegin(); it != boxes.constEnd(); ++it) {
            const auto value = it.value().toArray();
            if (value.size() != 4)
                return;
            const int x = value[0].toInt(-1), y = value[1].toInt(-1);
            const int w = value[2].toInt(-1), h = value[3].toInt(-1);
            if (x < 0 || y < 0 || w < 1 || h < 1 || w > width() - x || h > height() - y)
                return;
            positions.insert(it.key(), QRect(x, y, w, h));
        }
        for (auto id : {"characterName", "characterPassword", "playGame", "createAccount", "nameHint"}) {
            const auto area = positions.value(id);
            if (area.width() < 100 || area.height() < 28)
                return;
        }
        delete layout();
        delete panel->layout();
        panel->setFixedSize(size());
        panel->move(0, 0);
        panel->setStyleSheet("QFrame#loginPanel {background: transparent;}");
        for (auto *child : panel->findChildren<QWidget *>(QString(), Qt::FindDirectChildrenOnly)) {
            const auto box = positions.value(child->objectName());
            if (box.isEmpty())
                child->hide();
            else {
                child->setMinimumSize(0, 0);
                child->setMaximumSize(QWIDGETSIZE_MAX, QWIDGETSIZE_MAX);
                child->setGeometry(box);
            }
        }
        name->setPlaceholderText(themeLabel(panel, "nameLabel"));
        password->setPlaceholderText(themeLabel(panel, "passwordLabel"));
    }
    static QString themeLabel(QWidget *parent, const QString &id) {
        const auto *label = parent->findChild<QLabel *>(id);
        return label ? label->text() : QString();
    }
    void validate() {
        const auto user = name->text().trimmed();
        const bool valid = validPlayerName(user);
        play->setEnabled(valid && !password->text().isEmpty());
        hint->setText(!valid && !user.isEmpty() ? "Use 1–16 letters, numbers, underscores or hyphens." : "");
    }
    void signIn() {
        if (!play->isEnabled())
            return;
        if (scroll)
            QGuiApplication::inputMethod()->hide();
        play->setEnabled(false);
        name->setEnabled(false);
        password->setEnabled(false);
        hint->setText("Signing in…");
        QNetworkRequest request(QUrl(destination.accountUrl + "/api/login"));
        request.setHeader(QNetworkRequest::ContentTypeHeader, "application/json");
        request.setAttribute(QNetworkRequest::RedirectPolicyAttribute, QNetworkRequest::ManualRedirectPolicy);
        const QJsonObject body{{"name", name->text().trimmed()}, {"password", password->text()}};
        auto *reply = network.post(request, QJsonDocument(body).toJson(QJsonDocument::Compact));
        QTimer::singleShot(10000, reply, &QNetworkReply::abort);
        connect(reply, &QNetworkReply::readyRead, reply, [reply] {
            if (reply->bytesAvailable() > 16384)
                reply->abort();
        });
        connect(reply, &QNetworkReply::finished, this, [this, reply] {
            reply->deleteLater();
            const int status = reply->attribute(QNetworkRequest::HttpStatusCodeAttribute).toInt();
            const auto data =
                reply->isReadable() ? QJsonDocument::fromJson(reply->readAll()).object() : QJsonObject{};
            const auto user = data["name"].toString();
            const auto key = data["key"].toString();
            static const QRegularExpression ticket(R"(^[a-f0-9]{64}\z)");
            if (reply->error() == QNetworkReply::NoError && status == 200 && data["ok"].toBool() &&
                validPlayerName(user) && !user.compare(name->text().trimmed(), Qt::CaseInsensitive) &&
                ticket.match(key).hasMatch()) {
                password->clear();
                options.name = user;
                options.ticket = key;
                if (avatars->checkedId() != -1)
                    options.graphic = avatars->checkedId();
                accept();
                return;
            }
            name->setEnabled(true);
            password->setEnabled(true);
            if (!scroll)
                password->setFocus();
            password->selectAll();
            validate();
            auto error = data["error"].toString().simplified().left(100);
            if (error.isEmpty() || (status >= 300 && status < 400))
                error = "Could not sign in. Please try again.";
            hint->setText(error);
        });
    }

  public:
    OnlineOptions options;
    AccountLogin(QWidget *parent, const Project &project, const QJsonObject &theme)
        : QDialog(parent), destination(project.distribution) {
        options.host = destination.host;
        options.port = destination.port;
        options.graphic = qBound(1, project.graphic, 3);
        const auto text = [&theme](const QString &key, const QString &fallback) {
            const auto value = theme[key].toString().simplified();
            return value.isEmpty() ? fallback : value;
        };
        const auto color = [&theme](const QString &key, const QString &fallback) {
            const QColor value(theme[key].toString());
            return value.isValid() ? value : QColor(fallback);
        };
        const auto background = color("background", "#1d283c");
        const auto accent = color("accent", "#74e4c6");
        const auto contrast = [](const QColor &color) {
            return qGray(color.rgb()) < 144 ? "#ffffff" : "#121c2e";
        };
        setObjectName("publishedGame");
        setWindowTitle(project.title);
        setStyleSheet(QString(R"(
            QFrame#loginPanel { background: %1; border-radius: 14px; }
            QLabel { color: %2; font-size: 13px; font-weight: bold; }
            QLabel#gameTitle { font-size: 24px; }
            QLabel#gameSubtitle, QLabel#nameHint { font-weight: normal; font-size: 12px; }
            QLineEdit, QToolButton { background: #121c2e; color: #eff5ff; border: 1px solid #4c607e; border-radius: 6px; }
            QLineEdit { padding: 8px 10px; font-size: 14px; }
            QLineEdit:focus, QToolButton:focus, QToolButton:hover { border-color: %3; }
            QToolButton:checked { border: 2px solid %3; background: #34445e; }
            QPushButton { padding: 10px; border-radius: 6px; font-weight: bold; color: %2; }
            QPushButton#createAccount { background: transparent; }
            QPushButton#createAccount:hover, QPushButton#createAccount:focus { text-decoration: underline; }
            QPushButton#playGame { background: %3; color: %4; font-size: 15px; }
            QPushButton#playGame:hover { background: %5; }
            QPushButton#playGame:disabled { background: #34445e; color: #b5c6df; }
        )")
                          .arg(background.name(), contrast(background), accent.name(), contrast(accent),
                               accent.lighter(110).name()));
        backdrop = loginBackdrop(project, theme["backgroundImage"].toString());
        auto *layout = new QHBoxLayout(this);
        auto *panel = new QFrame;
        panel->setObjectName("loginPanel");
        const auto position = theme["panelPosition"].toString();
        const auto alignment = position == "left"    ? Qt::AlignLeft
                               : position == "right" ? Qt::AlignRight
                                                     : Qt::AlignHCenter;
        auto *intro = new QVBoxLayout;
        auto *form = intro;
        if (isMobile(project)) {
            // Reflow desktop themes into two columns. Native fields stay legible with a keyboard open.
            mobileLayout(layout, panel, alignment);
            auto *columns = new QHBoxLayout(panel);
            columns->setContentsMargins(18, 16, 18, 16);
            columns->setSpacing(24);
            form = new QVBoxLayout;
            columns->addLayout(intro, 4);
            columns->addLayout(form, 5);
            intro->setSpacing(6);
            form->setSpacing(6);
        } else {
            setFixedSize(backdrop.size());
            layout->setContentsMargins(32, 16, 32, 16);
            panel->setFixedWidth(352);
            layout->addWidget(panel, 0, Qt::AlignVCenter | alignment);
            panel->setLayout(form);
            form->setContentsMargins(24, 22, 24, 12);
            form->setSpacing(7);
        }
        auto wording = [&](QVBoxLayout *column, const QString &id, const QString &value) {
            auto *line = label({}, id);
            column->addWidget(line);
            line->ensurePolished();
            line->setText(line->fontMetrics().elidedText(value, Qt::ElideRight, scroll ? 196 : 304));
            return line;
        };
        wording(intro, "gameTitle", text("title", project.title));
        wording(intro, "gameSubtitle", text("subtitle", "Sign in to enter the world."));
        if (scroll)
            intro->addStretch();
        else
            form->addSpacing(8);
        name->setObjectName("characterName");
        name->setMaxLength(16);
        wording(form, "nameLabel", text("nameLabel", "Username"))->setBuddy(name);
        form->addWidget(name);
        password->setObjectName("characterPassword");
        password->setEchoMode(QLineEdit::Password);
        wording(form, "passwordLabel", text("passwordLabel", "Password"))->setBuddy(password);
        form->addWidget(password);
        if (theme["showAvatars"].toBool(true)) {
            wording(intro, "avatarLabel", text("avatarLabel", "Avatar"));
            intro->addLayout(avatarChoices(avatars, options.graphic, scroll ? QSize(56, 56) : QSize(96, 76),
                                           scroll ? 48 : 64));
        }
        hint->setWordWrap(true);
        hint->setMinimumHeight(scroll ? 44 : 30);
        form->addWidget(hint);
        play->setText(text("playText", "Play"));
        play->setDefault(!scroll);
        form->addWidget(play);
        auto *create = button(text("registerText", "Create account"), "createAccount");
        if (scroll) {
            intro->addStretch();
            create->setMinimumHeight(44);
            play->setMinimumHeight(44);
        }
        intro->addWidget(create);
        connect(create, &QPushButton::clicked, this, [this] {
            if (!QDesktopServices::openUrl(QUrl(destination.accountUrl + "/register")))
                hint->setText("Could not open your browser.");
        });
        connect(name, &QLineEdit::textChanged, this, &AccountLogin::validate);
        connect(password, &QLineEdit::textChanged, this, &AccountLogin::validate);
        connect(play, &QPushButton::clicked, this, &AccountLogin::signIn);
        if (scroll) {
            panel->setMaximumHeight(panel->sizeHint().height());
        } else {
            customLayout(panel, theme["layout"].toObject());
            name->setFocus();
        }
        validate();
    }
};

#ifndef RPG_PLAYER_ONLY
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
        form->addLayout(avatarChoices(avatars, project.graphic, {46, 43}, 32), 1, 1);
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
#endif
} // namespace

#ifndef RPG_PLAYER_ONLY
void previewLogin(QWidget *parent, const Project &project) {
    AccountLogin login(parent, project, loginTheme(project));
    login.setWindowTitle(project.title + " — Login Preview");
    login.findChild<QFrame *>("loginPanel")->setAttribute(Qt::WA_TransparentForMouseEvents);
    for (auto *button : login.findChildren<QPushButton *>())
        button->setEnabled(false);
    for (auto *field : login.findChildren<QLineEdit *>())
        field->setReadOnly(true);
    login.exec();
}

void multiplayerDialog(QWidget *parent, const Project &project) {
    // The editor's private test lobby uses local profiles. Published games require sign-in.
    Project preview = project;
    preview.distribution.online = false;
    preview.distribution.platform.clear();
    Lobby lobby(parent, preview);
    lobby.exec();
}
#endif

void playPublishedGame(QWidget *parent, const Project &project) {
    if (!project.distribution.online) {
        playtest(parent, project);
        return;
    }
    if (!validAccountUrl(project.distribution.accountUrl)) {
#ifdef RPG_MOBILE_BUILD
        auto *error = new QMessageBox(QMessageBox::Critical, project.title,
                                      "Invalid account service address.", QMessageBox::Ok, parent);
        error->setAttribute(Qt::WA_DeleteOnClose);
        error->show();
#else
        QMessageBox::critical(parent, project.title, "Invalid account service address.");
#endif
        return;
    }
#ifdef RPG_MOBILE_BUILD
    // Mobile clients run one application event loop. Keep it alive between the two top-level windows.
    auto *login = new AccountLogin(parent, project, loginTheme(project));
    login->setAttribute(Qt::WA_DeleteOnClose);
    login->setAttribute(Qt::WA_QuitOnClose, false);
    QObject::connect(login, &QDialog::accepted, login, [login, parent, &project] {
        if (!login->options.ticket.isEmpty())
            playOnline(parent, project, login->options);
        else
            QCoreApplication::quit();
    });
    QObject::connect(login, &QDialog::rejected, qApp, &QCoreApplication::quit);
    login->showFullScreen();
#else
    AccountLogin login(parent, project, loginTheme(project));
    if (login.exec() == QDialog::Accepted && !login.options.ticket.isEmpty())
        playOnline(parent, project, login.options);
#endif
}

void playOnline(QWidget *parent, const Project &project, const OnlineOptions &options) {
#ifdef RPG_MOBILE_BUILD
    auto *game = new OnlineGame(parent, project, options);
    game->setAttribute(Qt::WA_DeleteOnClose);
    game->showFullScreen();
#else
    OnlineGame game(parent, project, options);
    game.exec();
#endif
}
} // namespace rpg
