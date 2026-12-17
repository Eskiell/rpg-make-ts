#include "dialogs.h"
#include "editor.h"
#include "scripts.h"
#include <QtWidgets>
#include <utility>

namespace rpg {
namespace {
class PhpColors final : public QSyntaxHighlighter {
    const QRegularExpression tokens{
        R"php(//[^\n]*|#(?!\[)[^\n]*|/\*.*?(?:\*/|$)|"(?:\\.|[^"\\])*"|'(?:\\.|[^'\\])*'|\$[a-zA-Z_]\w*|<\?php|\?>|\b(?:abstract|and|array|as|bool|break|callable|case|catch|class|clone|const|continue|declare|default|do|echo|else|elseif|empty|enum|eval|exit|extends|false|final|finally|float|fn|for|foreach|function|global|if|implements|include|include_once|instanceof|int|interface|isset|match|mixed|namespace|new|null|object|or|parent|print|private|protected|public|readonly|require|require_once|return|self|static|string|switch|throw|trait|true|try|unset|use|void|while|yield)\b|\b[A-Z]\w*|\b\d[\d_]*\b)php"};
    void highlightBlock(const QString &line) override {
        const QColor comment("#398052");
        int start = 0;
        setCurrentBlockState(0);
        if (previousBlockState() == 1) {
            int end = line.indexOf("*/");
            if (end < 0) {
                setFormat(0, line.size(), comment);
                setCurrentBlockState(1);
                return;
            }
            start = end + 2;
            setFormat(0, start, comment);
        }
        auto matches = tokens.globalMatch(line, start);
        while (matches.hasNext()) {
            auto match = matches.next();
            auto token = match.capturedView();
            auto ch = token.front();
            QTextCharFormat fmt;
            if (ch == '#' || ch == '/') {
                fmt.setForeground(comment);
                if (token.startsWith(u"/*") && !token.endsWith(u"*/"))
                    setCurrentBlockState(1);
            } else if (ch == '"' || ch == '\'')
                fmt.setForeground(QColor("#a8342e"));
            else if (ch == '$')
                fmt.setForeground(QColor("#9e3f86"));
            else if (ch.isUpper())
                fmt.setForeground(QColor("#006e88"));
            else if (ch.isDigit())
                fmt.setForeground(QColor("#9c5615"));
            else {
                fmt.setForeground(QColor("#2345a3"));
                fmt.setFontWeight(QFont::DemiBold);
            }
            setFormat(match.capturedStart(), match.capturedLength(), fmt);
        }
    }

  public:
    explicit PhpColors(QTextDocument *doc) : QSyntaxHighlighter(doc) {}
};

class PhpEdit final : public QPlainTextEdit {
    QWidget *gutter = new QWidget(this);
    void margins() {
        int width =
            fontMetrics().horizontalAdvance('0') * qMax(3, int(QString::number(blockCount()).size())) + 18;
        setViewportMargins(width, 0, 0, 0);
        auto area = contentsRect();
        gutter->setGeometry(area.left(), area.top(), width, area.height());
    }
    bool eventFilter(QObject *obj, QEvent *event) override {
        if (obj != gutter || event->type() != QEvent::Paint)
            return QPlainTextEdit::eventFilter(obj, event);
        QPainter p(gutter);
        p.fillRect(gutter->rect(), QColor("#eff0f2"));
        p.setFont(font());
        for (auto block = firstVisibleBlock(); block.isValid(); block = block.next()) {
            int y = qRound(blockBoundingGeometry(block).translated(contentOffset()).top());
            if (y > gutter->height())
                break;
            p.setPen(block == textCursor().block() ? QColor("#19377b") : QColor("#6c7480"));
            p.drawText(0, y, gutter->width() - 8, fontMetrics().height(), Qt::AlignRight | Qt::AlignVCenter,
                       QString::number(block.blockNumber() + 1));
        }
        return true;
    }
    void resizeEvent(QResizeEvent *e) override {
        QPlainTextEdit::resizeEvent(e);
        margins();
    }
    void keyPressEvent(QKeyEvent *e) override {
        if (e->key() == Qt::Key_Tab && e->modifiers() == Qt::NoModifier) {
            insertPlainText("    ");
            return;
        }
        if ((e->key() == Qt::Key_Enter || e->key() == Qt::Key_Return) && e->modifiers() == Qt::NoModifier) {
            auto before = textCursor().block().text().left(textCursor().positionInBlock());
            static const QRegularExpression indent("^\\s*");
            auto trimmed = before.trimmed();
            bool opening = trimmed.endsWith('{') || trimmed.endsWith('[') || trimmed.endsWith('(');
            insertPlainText("\n" + indent.match(before).captured() + (opening ? "    " : ""));
            return;
        }
        QPlainTextEdit::keyPressEvent(e);
    }

  public:
    explicit PhpEdit(QWidget *parent) : QPlainTextEdit(parent) {
        setObjectName("phpSource");
        auto f = QFontDatabase::systemFont(QFontDatabase::FixedFont);
#ifdef Q_OS_MACOS
        f.setFamily("Menlo");
#endif
        f.setPixelSize(14);
        f.setFixedPitch(true);
        setFont(f);
        setLineWrapMode(QPlainTextEdit::NoWrap);
        setTabStopDistance(fontMetrics().horizontalAdvance(' ') * 4);
        new PhpColors(document());
        gutter->installEventFilter(this);
        connect(this, &QPlainTextEdit::blockCountChanged, this, [this] { margins(); });
        connect(this, &QPlainTextEdit::updateRequest, this, [this] { gutter->update(); });
        connect(this, &QPlainTextEdit::cursorPositionChanged, this, [this] {
            QTextEdit::ExtraSelection row;
            row.format.setBackground(QColor("#eff6ff"));
            row.format.setProperty(QTextFormat::FullWidthSelection, true);
            row.cursor = textCursor();
            row.cursor.clearSelection();
            setExtraSelections({row});
            gutter->update();
        });
        margins();
    }
};
class ScriptEditor final : public QDialog {
    const Project &project;
    std::function<void(QList<Script>)> apply;
    QListWidget *sections = new QListWidget;
    QLineEdit *name = new QLineEdit;
    QStackedWidget *pages = new QStackedWidget;
    QLabel *position = new QLabel;
    QLabel *status = new QLabel;
    QLineEdit *find = new QLineEdit, *replacement = new QLineEdit;
    QCheckBox *all = new QCheckBox("All sections");
    QWidget *search = new QWidget;
    QPushButton *up, *down, *remove;
    std::optional<Script> clipboard;
    QPushButton *back;
    struct Visit {
        QPointer<QPlainTextEdit> edit;
        QTextCursor cursor;
        int top, left;
    };
    QList<Visit> history;
    DefinitionIndex definitions;
    bool dirty = true;
    QPointer<QPlainTextEdit> hovered;
    int pressedLink = -1;
    int row() const { return sections->currentRow(); }
    QPlainTextEdit *source(int i) const { return static_cast<QPlainTextEdit *>(pages->widget(i)); }
    QPlainTextEdit *current() const { return row() < 0 ? nullptr : source(row()); }
    void info(QString text, bool error = false) {
        status->setStyleSheet(error ? "color:#a92630" : "color:#2a4969");
        status->setText(text);
    }
    ScriptLink linkAt(int pos) {
        if (pos < 0)
            return {};
        if (dirty) {
            dirty = false;
            if (!definitions.build(collect()))
                info("Could not index PHP definitions. Check the bundled PHP interpreter.", true);
        }
        return definitions.at(row(), pos);
    }
    int characterAt(QPoint point) const {
        auto cursor = current()->cursorForPosition(point);
        const auto rect = current()->cursorRect(cursor);
        if (point.y() < rect.top() || point.y() > rect.bottom())
            return -1;
        // Qt returns the closest insertion point, including the right half of the last letter.
        if (point.x() < rect.left()) {
            if (!cursor.positionInBlock())
                return -1;
            cursor.movePosition(QTextCursor::PreviousCharacter);
        }
        return cursor.position();
    }
    void clearLink() {
        if (!hovered)
            return;
        hovered->viewport()->setCursor(Qt::IBeamCursor);
        auto selections = hovered->extraSelections();
        if (selections.size() > 1) {
            selections.removeLast();
            hovered->setExtraSelections(selections);
        }
        hovered.clear();
    }
    void underline(QPoint point) {
        auto link = linkAt(characterAt(point));
        if (hovered == current() && !link.targets.isEmpty()) {
            const auto active = hovered->extraSelections();
            if (active.size() > 1 && active.last().cursor.selectionStart() == link.start)
                return;
        }
        clearLink();
        if (link.targets.isEmpty())
            return;
        hovered = current();
        hovered->viewport()->setCursor(Qt::PointingHandCursor);
        QTextEdit::ExtraSelection selection;
        selection.cursor = hovered->textCursor();
        selection.cursor.setPosition(link.start);
        selection.cursor.setPosition(link.start + link.length, QTextCursor::KeepAnchor);
        selection.format.setForeground(QColor("#095dce"));
        selection.format.setFontUnderline(true);
        auto selections = hovered->extraSelections();
        selections.append(selection);
        hovered->setExtraSelections(selections);
    }
    void jump(int from, const ScriptDefinition &target) {
        clearLink();
        auto cursor = current()->textCursor();
        cursor.setPosition(from);
        history.append({current(), cursor, current()->verticalScrollBar()->value(),
                        current()->horizontalScrollBar()->value()});
        back->setEnabled(true);
        sections->setCurrentRow(target.section);
        auto destination = current()->textCursor();
        destination.setPosition(target.start);
        destination.setPosition(target.start + target.length, QTextCursor::KeepAnchor);
        current()->setTextCursor(destination);
        current()->centerCursor();
        current()->setFocus();
        info(target.label + QString("   ·   Line %1").arg(destination.blockNumber() + 1));
    }
    void goBack() {
        if (history.isEmpty())
            return;
        auto visit = history.takeLast();
        back->setEnabled(!history.isEmpty());
        if (!visit.edit)
            return;
        clearLink();
        sections->setCurrentRow(pages->indexOf(visit.edit));
        current()->setTextCursor(visit.cursor);
        current()->verticalScrollBar()->setValue(visit.top);
        current()->horizontalScrollBar()->setValue(visit.left);
        current()->ensureCursorVisible();
        current()->setFocus();
        info("Back in " + sections->currentItem()->text());
    }
    void follow(int pos, bool keyboard = false) {
        auto link = linkAt(pos);
        if (keyboard && link.targets.isEmpty() && pos > 0)
            link = linkAt(pos - 1);
        if (link.targets.isEmpty()) {
            info("No project definition found here.");
            return;
        }
        if (link.targets.size() == 1) {
            jump(pos, link.targets.first());
            return;
        }
        auto *menu = new QMenu(this);
        menu->setObjectName("phpDefinitions");
        menu->setAttribute(Qt::WA_DeleteOnClose);
        menu->addSection("Go to Definition");
        for (const auto &target : link.targets) {
            int line = source(target.section)->document()->findBlock(target.start).blockNumber() + 1;
            auto *item = sections->item(target.section);
            auto label = target.label;
            if (!label.startsWith(item->text() + "::"))
                label += "   —   " + item->text();
            label += QString("   ·   Line %1").arg(line);
            if (item->checkState() != Qt::Checked)
                label += " (disabled)";
            menu->addAction(label.replace("&", "&&"), this, [this, pos, target] { jump(pos, target); });
        }
        auto cursor = current()->textCursor();
        cursor.setPosition(pos);
        menu->popup(current()->viewport()->mapToGlobal(current()->cursorRect(cursor).bottomLeft()));
    }
    bool eventFilter(QObject *obj, QEvent *event) override {
        auto *edit = current();
        if (!edit || (obj != edit && obj != edit->viewport()))
            return QDialog::eventFilter(obj, event);
        // Qt maps the native Command key to ControlModifier on macOS.
        if (event->type() == QEvent::MouseMove || event->type() == QEvent::MouseButtonPress ||
            event->type() == QEvent::MouseButtonRelease) {
            auto *mouse = static_cast<QMouseEvent *>(event);
            const auto point = mouse->position().toPoint();
            bool modified = mouse->modifiers().testFlag(Qt::ControlModifier);
            if (event->type() == QEvent::MouseMove) {
                if (modified) {
                    underline(point);
                    if (hovered)
                        return true;
                } else {
                    clearLink();
                }
            } else if (mouse->button() == Qt::LeftButton) {
                if (event->type() == QEvent::MouseButtonPress && modified) {
                    pressedLink = characterAt(point);
                    return true;
                }
                if (event->type() == QEvent::MouseButtonRelease && pressedLink >= 0) {
                    int pos = std::exchange(pressedLink, -1);
                    if (modified && characterAt(point) == pos)
                        follow(pos);
                    return true;
                }
            }
        } else if (event->type() == QEvent::KeyPress || event->type() == QEvent::KeyRelease) {
            if (static_cast<QKeyEvent *>(event)->key() == Qt::Key_Control) {
                if (event->type() == QEvent::KeyPress && edit->viewport()->underMouse())
                    underline(edit->viewport()->mapFromGlobal(QCursor::pos()));
                else
                    clearLink();
            }
        } else if (event->type() == QEvent::Leave || event->type() == QEvent::FocusOut) {
            clearLink();
            pressedLink = -1;
        }
        return QDialog::eventFilter(obj, event);
    }
    void location() {
        if (!current()) {
            position->clear();
            return;
        }
        auto c = current()->textCursor();
        position->setText(QString("Ln %1, Col %2").arg(c.blockNumber() + 1).arg(c.positionInBlock() + 1));
    }
    void showSection() {
        clearLink();
        pressedLink = -1;
        auto *item = sections->currentItem();
        up->setEnabled(row() > 0);
        down->setEnabled(item && row() + 1 < sections->count());
        remove->setEnabled(item);
        name->setEnabled(item);
        name->setText(item ? item->text() : QString());
        if (item)
            pages->setCurrentIndex(row());
        location();
    }
    Script section(int i) const {
        auto *item = sections->item(i);
        return {item->text(), source(i)->toPlainText(), item->checkState() == Qt::Checked};
    }
    QList<Script> collect() const {
        QList<Script> scripts;
        for (int i = 0; i < sections->count(); ++i)
            scripts.append(section(i));
        return scripts;
    }
    void insert(int i, Script script) {
        dirty = true;
        auto *item = new QListWidgetItem(script.name);
        item->setCheckState(script.enabled ? Qt::Checked : Qt::Unchecked);
        auto *edit = phpEdit(pages);
        edit->setPlainText(script.source);
        edit->viewport()->setMouseTracking(true);
        edit->viewport()->installEventFilter(this);
        edit->installEventFilter(this);
        connect(edit, &QPlainTextEdit::cursorPositionChanged, this, [this] { location(); });
        connect(edit, &QPlainTextEdit::textChanged, this, [this] {
            dirty = true;
            clearLink();
            info("Check syntax or playtest the draft before applying.");
        });
        pages->insertWidget(i, edit);
        sections->insertItem(i, item);
        sections->setCurrentRow(i);
        showSection();
    }
    void newSection() {
        insert(row() < 0 ? 0 : row(), {"New section", "<?php\n\n"});
        name->setFocus();
        name->selectAll();
    }
    void newBehaviour() {
        const auto bases = sections->findItems("Behaviour", Qt::MatchExactly);
        const auto mains = sections->findItems("Main", Qt::MatchExactly);
        if (bases.isEmpty() || bases.first()->checkState() != Qt::Checked || mains.isEmpty() ||
            sections->row(bases.first()) >= sections->row(mains.first())) {
            info("Enable Behaviour above Main. Older projects need the Behaviour section and the frame "
                 "calls from the sample's Main.",
                 true);
            return;
        }

        auto script = scriptTemplate("MyBehaviour");
        const QString baseName = script.name;
        auto taken = [&](const QString &candidate) {
            for (int i = 0; i < sections->count(); ++i)
                if (sections->item(i)->text().compare(candidate, Qt::CaseInsensitive) == 0 ||
                    !source(i)->document()->find(candidate, 0, QTextDocument::FindWholeWords).isNull())
                    return true;
            return false;
        };
        for (int n = 2; taken(script.name); ++n)
            script.name = baseName + QString::number(n);
        script.source.replace(baseName, script.name);
        insert(sections->row(mains.first()), script);
        current()->setFocus();
        info("Edit the hooks you need. Keep the new statement at the end to register the instance.");
    }
    void duplicate() {
        if (!current())
            return;
        auto s = section(row());
        auto c = current()->textCursor();
        if (!c.hasSelection())
            c.select(QTextCursor::WordUnderCursor);
        auto selected = c.selectedText().trimmed();
        s.name = selected.isEmpty() || selected.size() > 64 ? s.name + " Copy" : selected;
        insert(row() + 1, s);
    }
    void erase(bool ask) {
        if (!current())
            return;
        if (ask &&
            QMessageBox::question(this, "Delete Section", "Remove the selected section?") != QMessageBox::Yes)
            return;
        int i = row();
        QSignalBlocker muted(sections);
        dirty = true;
        history.removeIf([this, i](const Visit &v) { return v.edit == source(i); });
        back->setEnabled(!history.isEmpty());
        delete source(i);
        delete sections->takeItem(i);
        sections->setCurrentRow(qMin(i, sections->count() - 1));
        showSection();
    }
    void moveSection(int delta) {
        int start = row(), end = start + delta;
        if (start < 0 || end < 0 || end >= sections->count())
            return;
        QSignalBlocker muted(sections);
        dirty = true;
        auto *item = sections->takeItem(start);
        auto *edit = source(start);
        pages->removeWidget(edit);
        pages->insertWidget(end, edit);
        sections->insertItem(end, item);
        sections->setCurrentRow(end);
        showSection();
    }
    void menu(QPoint at) {
        if (auto *item = sections->itemAt(at))
            sections->setCurrentItem(item);
        QMenu popup(this);
        popup.addAction("Insert", [this] { newSection(); });
        if (current()) {
            popup.addAction("Duplicate", [this] { duplicate(); });
            popup.addSeparator();
            popup.addAction("Cut", [this] {
                clipboard = section(row());
                erase(false);
            });
            popup.addAction("Copy", [this] { clipboard = section(row()); });
        }
        popup.addAction("Paste", [this] { insert(qMax(0, row()), *clipboard); })
            ->setEnabled(clipboard.has_value());
        if (current())
            popup.addAction("Delete", [this] { erase(true); });
        popup.addSeparator();
        popup.addAction("Find in All Sections…", [this] { openFind(true); });
        popup.exec(sections->viewport()->mapToGlobal(at));
    }
    void gotoLine(int n) {
        if (!current())
            return;
        auto block = current()->document()->findBlockByNumber(qBound(0, n - 1, current()->blockCount() - 1));
        current()->setTextCursor(QTextCursor(block));
        current()->centerCursor();
        current()->setFocus();
    }
    void openFind(bool global) {
        search->show();
        all->setChecked(global);
        if (current() && current()->textCursor().hasSelection())
            find->setText(current()->textCursor().selectedText());
        find->setFocus();
        find->selectAll();
    }
    void nextMatch() {
        if (!current() || find->text().isEmpty())
            return;
        int count = all->isChecked() ? sections->count() : 1;
        int start = row();
        for (int j = 0; j <= count; ++j) {
            int idx = j == count ? start : (start + j) % sections->count();
            auto doc = source(idx)->document();
            auto match = doc->find(find->text(), j == 0 ? current()->textCursor().selectionEnd() : 0,
                                   QTextDocument::FindCaseSensitively);
            if (!match.isNull()) {
                sections->setCurrentRow(idx);
                source(idx)->setTextCursor(match);
                source(idx)->centerCursor();
                source(idx)->setFocus();
                info("Match in " + section(idx).name);
                return;
            }
        }
        info("No matches found.", true);
    }
    bool report(ScriptError error) {
        if (!error) {
            info("Syntax OK for all enabled sections.");
            return true;
        }
        if (error.section >= 0 && error.section < sections->count()) {
            sections->setCurrentRow(error.section);
            gotoLine(error.line);
        }
        info(error.describe(collect()), true);
        return false;
    }
    void preview() {
        Project draft = project;
        draft.scripts = collect();
        if (report(checkScripts(draft.scripts))) {
            auto error = playtest(this, draft);
            if (error)
                report(error);
            else
                info("Playtest ended. The draft is still open.");
        }
    }
    void shortcut(QKeySequence key, auto handler) { new QShortcut(key, this, handler); }
    QPushButton *button(QBoxLayout *layout, QString label, auto handler) {
        auto *b = new QPushButton(label);
        b->setAutoDefault(false);
        layout->addWidget(b);
        connect(b, &QPushButton::clicked, this, handler);
        return b;
    }

  public:
    ScriptEditor(QWidget *parent, const Project &p, std::function<void(QList<Script>)> commit)
        : QDialog(parent), project(p), apply(std::move(commit)) {
        setWindowTitle("Script Editor — RPG Make PHP");
        setObjectName("scriptEditor");
        resize(1000, 676);
        auto *layout = new QVBoxLayout(this);
        auto *split = new QSplitter;
        layout->addWidget(split, 1);
        auto *left = new QWidget;
        auto *side = new QVBoxLayout(left);
        side->setContentsMargins(0, 0, 2, 0);
        side->addWidget(new QLabel("Sections"));
        side->addWidget(sections, 1);
        sections->setObjectName("scriptSections");
        sections->setStyleSheet("QListWidget::item { padding: 3px; }");
        sections->setToolTip("Checked sections run in order. Right-click for section actions.");
        sections->setContextMenuPolicy(Qt::CustomContextMenu);
        connect(sections, &QListWidget::customContextMenuRequested, this, &ScriptEditor::menu);
        auto *order = new QHBoxLayout;
        side->addLayout(order);
        button(order, "Insert", [this] { newSection(); });
        remove = button(order, "Delete", [this] { erase(true); });
        up = button(order, "↑", [this] { moveSection(-1); });
        down = button(order, "↓", [this] { moveSection(1); });
        for (auto b : {up, down})
            b->setFixedWidth(32);
        side->addWidget(new QLabel("Name"));
        side->addWidget(name);
        name->setObjectName("scriptName");
        connect(name, &QLineEdit::textEdited, this, [this](const QString &text) {
            if (auto item = sections->currentItem())
                item->setText(text.trimmed().isEmpty() ? "Untitled" : text.trimmed());
        });
        connect(name, &QLineEdit::editingFinished, this, [this] { showSection(); });
        split->addWidget(left);
        auto *right = new QWidget;
        auto *pane = new QVBoxLayout(right);
        pane->setContentsMargins(2, 0, 0, 0);
        auto *bar = new QHBoxLayout;
        pane->addLayout(bar);
        bar->addWidget(new QLabel("PHP 8.5"));
        bar->addStretch();
        back = button(bar, "← Back", [this] { goBack(); });
        back->setObjectName("definitionBack");
        back->setEnabled(false);
        back->setToolTip("Return to the previous location (" +
                         QKeySequence("Ctrl+[").toString(QKeySequence::NativeText) + ")");
        button(bar, "Find…", [this] { openFind(false); });
        button(bar, "Check Syntax", [this] { report(checkScripts(collect())); })->setObjectName("checkPhp");
        auto *play = button(bar, "Playtest", [this] { preview(); });
        play->setIcon(icon("play"));
        auto *findBar = new QHBoxLayout(search);
        findBar->setContentsMargins(0, 0, 0, 0);
        find->setPlaceholderText("Find");
        replacement->setPlaceholderText("Replace with");
        findBar->addWidget(find);
        findBar->addWidget(replacement);
        findBar->addWidget(all);
        button(findBar, "Next", [this] { nextMatch(); });
        button(findBar, "Replace", [this] {
            if (current() && !find->text().isEmpty() &&
                current()->textCursor().selectedText() == find->text())
                current()->insertPlainText(replacement->text());
            nextMatch();
        });
        button(findBar, "×", [this] { search->hide(); })->setFixedWidth(28);
        connect(find, &QLineEdit::returnPressed, this, &ScriptEditor::nextMatch);
        pane->addWidget(search);
        search->hide();
        pane->addWidget(pages, 1);
        auto *footer = new QHBoxLayout;
        footer->addWidget(status, 1);
        status->setTextFormat(Qt::PlainText);
        status->setWordWrap(true);
        status->setObjectName("phpStatus");
        footer->addWidget(position);
        pane->addLayout(footer);
        split->addWidget(right);
        split->setChildrenCollapsible(false);
        split->setSizes({225, 755});
        auto *actions = new QHBoxLayout;
        layout->addLayout(actions);
        button(actions, "New Behaviour", [this] { newBehaviour(); })->setObjectName("newBehaviour");
        button(actions, "PHP Guide…", [this] {
            QMessageBox::information(
                this, "PHP Guide",
                "Sections load from top to bottom. Main::start() creates the party and the first scene. "
                "Main::frame() runs every frame.\n\n"
                "Check Regeneration and press F12 to see a healing effect. New Behaviour adds a PHP "
                "class and an instance above Main. Keep the hooks you need. Use $this->disable() to "
                "pause and $this->remove() to end the effect.\n\n"
                "Try doubling the hero's damage\n"
                "1. In Game_Actor, change the multiplier in attackDamage from 1 to 2.\n"
                "2. In Main, remove // from the battle(1); line.\n"
                "3. Press F12 and Enter to attack. Esc returns to the draft.\n\n"
                "Game_Player and Game_Map handle movement. Scene_Battle controls turns and rewards. "
                "Window_Message draws dialogue.\n\n"
                "Try these in a Script event or after Main::start()\n"
                "Main::$party->gainGold(25);\nMain::$party->gainItem(1, 2);\n"
                "Main::$switches->set(1, true);\nMain::$variables->add(1);\n"
                "message('Hello, ' . Main::$player->actor()->name . '!');\n\n"
                "Use OK or Apply, then save the project to keep your edits.");
        });
        actions->addStretch();
        auto *buttons =
            new QDialogButtonBox(QDialogButtonBox::Ok | QDialogButtonBox::Cancel | QDialogButtonBox::Apply);
        actions->addWidget(buttons);
        connect(buttons->button(QDialogButtonBox::Apply), &QPushButton::clicked, this, [this] {
            apply(collect());
            info("Applied to project. Save the project to write changes to disk.");
        });
        connect(buttons, &QDialogButtonBox::accepted, this, [this] {
            apply(collect());
            accept();
        });
        connect(buttons, &QDialogButtonBox::rejected, this, &QDialog::reject);
        for (auto *b : buttons->buttons())
            static_cast<QPushButton *>(b)->setAutoDefault(false);
        connect(sections, &QListWidget::currentRowChanged, this, [this] { showSection(); });
        for (auto &s : p.scripts)
            insert(sections->count(), s);
        if (p.scripts.size() > 1 && p.scripts[0].name == "Behaviour" && p.scripts[1].name == "Regeneration")
            sections->setCurrentRow(1);
        else
            sections->setCurrentRow(p.scripts.isEmpty() ? -1 : 0);
        showSection();
        if (current())
            current()->setFocus();
#ifdef Q_OS_MACOS
        info("⌘-click a name or press ⌘B to go to its definition.");
#else
        info("Ctrl+click a name or press Ctrl+B to go to its definition.");
#endif
        shortcut(QKeySequence("Ctrl+B"), [this] {
            if (current())
                follow(current()->textCursor().selectionStart(), true);
        });
        shortcut(QKeySequence("Ctrl+["), [this] { goBack(); });
        shortcut(Qt::Key_F4, [this] {
            if (row() > 0)
                sections->setCurrentRow(row() - 1);
        });
        shortcut(Qt::Key_F5, [this] {
            if (row() + 1 < sections->count())
                sections->setCurrentRow(row() + 1);
        });
        shortcut(Qt::Key_F6, [this] { duplicate(); });
        shortcut(Qt::Key_F12, [this] { preview(); });
        shortcut(QKeySequence::Find, [this] { openFind(false); });
        shortcut(QKeySequence("Ctrl+Shift+F"), [this] { openFind(true); });
        shortcut(QKeySequence("Ctrl+G"), [this] {
            if (!current())
                return;
            bool ok;
            int n =
                QInputDialog::getInt(this, "Go to Line", "Line", current()->textCursor().blockNumber() + 1, 1,
                                     current()->blockCount(), 1, &ok);
            if (ok)
                gotoLine(n);
        });
        shortcut(Qt::Key_F3, [this] { nextMatch(); });
    }
};
} // namespace
QPlainTextEdit *phpEdit(QWidget *parent) {
    return new PhpEdit(parent);
}
void editScripts(QWidget *parent, const Project &project, const std::function<void(QList<Script>)> &apply) {
    ScriptEditor dialog(parent, project, apply);
    dialog.exec();
}
} // namespace rpg
