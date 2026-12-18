#pragma once
#include "project.h"
#include <QJsonArray>
#include <QJsonObject>
#include <functional>
#include <memory>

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
    QJsonArray sources;

  public:
    void build(const QList<Script> &scripts);
    ScriptLink at(int section, int position) const;
    QStringList completions(int section, int position) const;
};

class ScriptSession {
    struct Impl;
    std::unique_ptr<Impl> impl;

  public:
    ScriptSession();
    ~ScriptSession();
    ScriptError start(const Project &project);
    ScriptError run(const Script &script, int index);
    ScriptError frame(Frame &out, const QStringList &pressed = {}, const QStringList &held = {});
    ScriptError beginOnline(const QString &name, const QJsonObject &saved, const QJsonObject &world);
    ScriptError onlineState(QJsonObject &out, bool save = false);
    ScriptError setOnlineWorld(const QJsonObject &world);
    ScriptError administer(const QJsonObject &request, QJsonObject &result);
};
QJsonObject loginTheme(const Project &project);
bool validWorldValues(const QJsonObject &values);
QJsonObject runtimeData(const Project &project);
ScriptError checkScripts(const QList<Script> &scripts);
ScriptError checkEventScript(const QList<Script> &scripts, const QString &source);
ScriptError checkProjectScripts(const Project &project);
ScriptError compileMobileScripts(const Project &project, QJsonObject &output);
QPlainTextEdit *tsEdit(QWidget *parent);
void editScripts(QWidget *parent, const Project &project, const std::function<void(QList<Script>)> &apply);
} // namespace rpg
