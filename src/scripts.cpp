#include "scripts.h"
#include <QCoreApplication>
#include <QDir>
#include <QElapsedTimer>
#include <QFile>
#include <QJsonDocument>
#include <QRegularExpression>

static void initializeRuntime() {
    static const bool ready = [] {
        Q_INIT_RESOURCE(runtime);
        return true;
    }();
    Q_UNUSED(ready);
}

namespace rpg {
namespace {
QString interpreter() {
#ifdef Q_OS_MACOS
    QDir bin(QCoreApplication::applicationDirPath());
    if (bin.dirName() == "MacOS")
        return bin.absoluteFilePath("../Helpers/php");
    return bin.absoluteFilePath("runtime/php");
#else
    return "php";
#endif
}

QStringList options(const QTemporaryDir &dir) {
    return {"-n",
            "-d",
            "display_errors=stderr",
            "-d",
            "log_errors=0",
            "-d",
            "memory_limit=384M",
            "-d",
            "allow_url_fopen=0",
            "-d",
            "enable_dl=0",
            "-d",
            "open_basedir=" + dir.path(),
            "-d",
            "disable_functions=exec,system,passthru,shell_exec,proc_open,popen,putenv,mail,"
            "fsockopen,pfsockopen,stream_socket_client,stream_socket_server,stream_socket_sendto"};
}

QString sectionFile(int index) {
    return QString("section_%1.php").arg(index);
}
ScriptError writeSection(const QTemporaryDir &dir, const Script &script, int index) {
    QFile file(dir.filePath(sectionFile(index)));
    auto bytes = script.source.toUtf8();
    // Keep line numbers identical for event snippets and complete PHP files.
    if (!bytes.trimmed().startsWith("<?php"))
        bytes.prepend("<?php ");
    if (!dir.isValid() || !file.open(QIODevice::WriteOnly) || file.write(bytes) != bytes.size() ||
        !file.flush())
        return {"Could not prepare the PHP section. " + file.errorString(), index, 1, {}};
    return {};
}
} // namespace

QString ScriptError::describe(const QList<Script> &scripts) const {
    QString label = section >= 0 && section < scripts.size() ? scripts[section].name
                    : origin.isEmpty()                       ? QString("PHP")
                                                             : origin;
    return QString("%1, line %2\n%3").arg(label).arg(line).arg(message);
}

void PhpSession::stop() {
    if (worker.state() != QProcess::NotRunning) {
        worker.kill();
        worker.waitForFinished(1000);
    }
}
PhpSession::~PhpSession() {
    worker.closeWriteChannel();
    if (worker.state() != QProcess::NotRunning && !worker.waitForFinished(100))
        stop();
}

ScriptError PhpSession::request(const QJsonObject &input, QJsonObject &result) {
    const int index = input.value("index").toInt(-1);
    if (!failure.isEmpty())
        return {failure, index, 1, {}};
    auto fail = [&](QString message) {
        failure = message;
        stop();
        return ScriptError{message, index, 1, {}};
    };
    if (!started) {
        initializeRuntime();
        if (!dir.isValid() || !QFile::copy(":/runtime/worker.php", dir.filePath("worker.php")))
            return fail("Could not prepare the PHP runtime.");
        worker.setWorkingDirectory(dir.path());
        QProcessEnvironment environment;
        environment.insert("TMPDIR", dir.path());
        worker.setProcessEnvironment(environment);
        worker.start(interpreter(), options(dir) << "worker.php");
        if (!worker.waitForStarted(3000))
            return fail("Could not start PHP. " + worker.errorString());
        started = true;
    }
    if (worker.state() != QProcess::Running)
        return fail("PHP stopped unexpectedly.");
    auto bytes = QJsonDocument(input).toJson(QJsonDocument::Compact) + '\n';
    if (worker.write(bytes) != bytes.size())
        return fail("Could not send the request to PHP.");
    QElapsedTimer timer;
    timer.start();
    const int timeout = input.contains("project") ? 15000 : 2000;
    while (!worker.canReadLine()) {
        const int remaining = timeout - int(timer.elapsed());
        if (remaining <= 0 || !worker.waitForReadyRead(remaining)) {
            if (worker.canReadLine())
                break;
            if (worker.state() == QProcess::NotRunning)
                return fail("PHP stopped unexpectedly. " +
                            QString::fromUtf8(worker.readAllStandardError().left(2048)));
            return fail("PHP exceeded the time limit.");
        }
    }
    result = QJsonDocument::fromJson(worker.readLine()).object();
    if (result.contains("error"))
        return {result["error"].toString(), result["index"].toInt(index), qMax(1, result["line"].toInt()),
                result["origin"].toString()};
    if (result.isEmpty())
        return fail("Invalid PHP response.");
    return {};
}

ScriptError PhpSession::start(const Project &p) {
    QJsonObject result;
    if (auto error = request({{"project", runtimeData(p)}}, result))
        return error;
    for (int i = 0; i < p.scripts.size(); ++i)
        if (auto error = run(p.scripts[i], i))
            return error;
    return {};
}
ScriptError PhpSession::run(const Script &script, int index) {
    if (!script.enabled || script.source.trimmed().isEmpty())
        return {};
    if (auto error = writeSection(dir, script, index))
        return error;
    QJsonObject result;
    return request({{"index", index}}, result);
}
ScriptError PhpSession::frame(Frame &out, const QStringList &pressed, const QStringList &held) {
    QJsonObject result;
    if (auto error = request(
            {{"pressed", QJsonArray::fromStringList(pressed)}, {"held", QJsonArray::fromStringList(held)}},
            result))
        return error;
    out.finished = result["finished"].toBool();
    out.draws = result["draws"].toArray();
    return {};
}
bool DefinitionIndex::build(const QList<Script> &scripts) {
    links.clear();
    initializeRuntime();
    QTemporaryDir dir;
    if (!dir.isValid() || !QFile::copy(":/runtime/definitions.php", dir.filePath("definitions.php")))
        return false;
    QJsonArray sources;
    for (const auto &script : scripts)
        sources.append(script.source);
    QProcess php;
    php.setWorkingDirectory(dir.path());
    php.start(interpreter(), options(dir) << "definitions.php");
    php.write(QJsonDocument(sources).toJson(QJsonDocument::Compact));
    php.closeWriteChannel();
    if (!php.waitForFinished(2000)) {
        php.kill();
        php.waitForFinished();
        return false;
    }
    auto result = QJsonDocument::fromJson(php.readAllStandardOutput());
    if (php.exitStatus() != QProcess::NormalExit || php.exitCode() != 0 || !result.isArray())
        return false;
    for (auto item : result.array()) {
        auto row = item.toArray();
        ScriptLink link{row.at(1).toInt(), row.at(2).toInt(), {}};
        for (auto entry : row.at(3).toArray()) {
            auto target = entry.toArray();
            link.targets.append(
                {target.at(0).toInt(), target.at(1).toInt(), target.at(2).toInt(), target.at(3).toString()});
        }
        links.insert({row.at(0).toInt(), link.start}, link);
    }
    return true;
}
ScriptLink DefinitionIndex::at(int section, int position) const {
    auto it = links.upperBound({section, position});
    if (it != links.cbegin()) {
        --it;
        if (it.key().first == section && position < it->start + it->length)
            return it.value();
    }
    return {};
}

ScriptError checkScripts(const QList<Script> &scripts) {
    QTemporaryDir dir;
    QStringList files;
    for (int i = 0; i < scripts.size(); ++i) {
        if (!scripts[i].enabled || scripts[i].source.trimmed().isEmpty())
            continue;
        if (auto error = writeSection(dir, scripts[i], i))
            return error;
        files << sectionFile(i);
    }
    if (files.isEmpty())
        return {};
    QProcess lint;
    lint.setWorkingDirectory(dir.path());
    lint.setProcessChannelMode(QProcess::MergedChannels);
    lint.start(interpreter(), options(dir) << "-l" << files);
    if (!lint.waitForStarted(3000))
        return {"Could not start PHP. " + lint.errorString(), -1, 1, {}};
    if (!lint.waitForFinished(5000)) {
        lint.kill();
        lint.waitForFinished();
        return {"PHP syntax check exceeded the time limit.", -1, 1, {}};
    }
    if (lint.exitStatus() == QProcess::NormalExit && lint.exitCode() == 0)
        return {};
    const auto diagnostics = QString::fromUtf8(lint.readAll());
    static const QRegularExpression location(
        R"php(([^\r\n]+) in [^\r\n]*section_(\d+)\.php on line (\d+))php");
    auto match = location.match(diagnostics);
    if (match.hasMatch())
        return {match.captured(1), match.captured(2).toInt(), match.captured(3).toInt(), {}};
    return {"PHP syntax check failed. " + diagnostics.right(1024), -1, 1, {}};
}
} // namespace rpg
