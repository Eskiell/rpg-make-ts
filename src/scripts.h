#pragma once
#include "project.h"
#include <QJsonArray>
#include <QJsonObject>
#include <QProcess>
#include <QTemporaryDir>
#include <functional>

class QWidget;
class QPlainTextEdit;
namespace rpg {
struct ScriptError {
    QString message;
    int section = -1;
    int line = 1;
    QString origin;
    explicit operator bool() const { return !message.isEmpty(); }
    QString describe(const QList<Script> &scripts) const;
};
struct Frame {
    QJsonArray draws;
    bool finished = false;
};
struct ScriptDefinition {
    int section, start, length;
    QString label;
};
struct ScriptLink {
    int start = 0, length = 0;
    QList<ScriptDefinition> targets;
};
class DefinitionIndex {
    QMap<QPair<int, int>, ScriptLink> links;

  public:
    bool build(const QList<Script> &scripts);
    ScriptLink at(int section, int position) const;
};

class PhpSession {
    QTemporaryDir dir;
    QProcess worker;
    QString failure;
    bool started = false;
    void stop();
    ScriptError request(const QJsonObject &input, QJsonObject &result);

  public:
    ~PhpSession();
    ScriptError start(const Project &project);
    ScriptError run(const Script &script, int index);
    ScriptError frame(Frame &out, const QStringList &pressed = {}, const QStringList &held = {});
};
QJsonObject runtimeData(const Project &project);
ScriptError checkScripts(const QList<Script> &scripts);
QPlainTextEdit *phpEdit(QWidget *parent);
void editScripts(QWidget *parent, const Project &project, const std::function<void(QList<Script>)> &apply);
} // namespace rpg
