#include "scripts.h"
#include <QCache>
#include <QCryptographicHash>
#include <QDeadlineTimer>
#include <QDebug>
#include <QDir>
#include <QFile>
#include <QJsonDocument>
#include <QRegularExpression>
#include <quickjs.h>

#ifndef RPG_MOBILE_BUILD
static void initializeCompiler() {
    Q_INIT_RESOURCE(compiler);
    Q_INIT_RESOURCE(runtime);
}
#endif

namespace rpg {
bool validWorldValues(const QJsonObject &values) {
    for (auto it = values.begin(); it != values.end(); ++it) {
        const int id = it.key().toInt();
        if (id < 1 || id > 999 || QString::number(id) != it.key() || !it.value().isDouble() ||
            !qIsFinite(it.value().toDouble()))
            return false;
    }
    return true;
}

namespace {
constexpr qsizetype maxOnlineSave = 256 * 1024;

// The QuickJS constant expands to a C compound literal on 64-bit targets.
QT_WARNING_PUSH
QT_WARNING_DISABLE_CLANG("-Wc99-extensions")
const JSValue undefinedValue = JS_UNDEFINED;
QT_WARNING_POP

QString stringValue(JSContext *ctx, JSValueConst value) {
    size_t length = 0;
    const auto *data = JS_ToCStringLen(ctx, &length, value);
    if (!data)
        return {};
    auto result = QString::fromUtf8(data, length);
    JS_FreeCString(ctx, data);
    return result;
}

JSValue logMessage(JSContext *ctx, JSValueConst, int count, JSValueConst *args) {
    QStringList parts;
    for (int i = 0; i < count; ++i)
        parts << stringValue(ctx, args[i]);
    qInfo().noquote() << parts.join(' ');
    return undefinedValue;
}

// Own one QuickJS reference, including on early returns from validation.
struct Value {
    JSContext *ctx;
    JSValue value;
    Value(JSContext *ctx, JSValue value) : ctx(ctx), value(value) {}
    Value(const Value &) = delete;
    Value &operator=(const Value &) = delete;
    ~Value() { JS_FreeValue(ctx, value); }
    operator JSValue() const { return value; }
    Value property(const char *name) const { return {ctx, JS_GetPropertyStr(ctx, value, name)}; }
    Value at(int i) const { return {ctx, JS_GetPropertyUint32(ctx, value, i)}; }
    QString text() const { return stringValue(ctx, value); }
    int length() const {
        if (JS_IsArray(ctx, value) != 1)
            return -1;
        auto size = property("length");
        int32_t result;
        return JS_IsNumber(size) && JS_ToInt32(ctx, &result, size) == 0 ? result : -1;
    }
};

class Engine {
    JSRuntime *rt = JS_NewRuntime();
    QDeadlineTimer deadline{QDeadlineTimer::Forever};

  public:
    JSContext *ctx;
    explicit Engine(int megabytes) {
        JS_SetMemoryLimit(rt, size_t(megabytes) * 1024 * 1024);
        // Android's Qt main thread can have a 1 MiB stack. Leave space for Qt and native frames.
#ifdef RPG_MOBILE_BUILD
        JS_SetMaxStackSize(rt, 512 * 1024);
#else
        JS_SetMaxStackSize(rt, 2 * 1024 * 1024);
#endif
        JS_SetInterruptHandler(
            rt,
            [](JSRuntime *, void *user) -> int { return static_cast<Engine *>(user)->deadline.hasExpired(); },
            this);
        ctx = JS_NewContext(rt);
    }
    ~Engine() {
        JS_FreeContext(ctx);
        JS_FreeRuntime(rt);
    }
    void limit(int milliseconds) { deadline.setRemainingTime(milliseconds); }
    Value eval(const QByteArray &source, const QByteArray &name) {
        return {ctx, JS_Eval(ctx, source.constData(), source.size(), name.constData(), JS_EVAL_TYPE_GLOBAL)};
    }
    JSValue json(const QJsonObject &object) {
        const auto bytes = QJsonDocument(object).toJson(QJsonDocument::Compact);
        return JS_ParseJSON(ctx, bytes.constData(), bytes.size(), "data.json");
    }
    QString exception(QString *stack = nullptr) {
        Value error(ctx, JS_GetException(ctx));
        if (deadline.hasExpired())
            return "Script exceeded the time limit.";
        if (stack && JS_IsObject(error))
            *stack = error.property("stack").text();
        auto message = error.text().left(4096);
        return message.isEmpty() ? "Script execution failed." : message;
    }
};

QString scriptId(const QString &source) {
    return QString::fromLatin1(QCryptographicHash::hash(source.toUtf8(), QCryptographicHash::Sha256).toHex());
}

#ifndef RPG_MOBILE_BUILD
// Only the compiler sees TypeScript's standard library and language service.
// Keeping this context alive lets it reuse unchanged source files across F11 edits.
class Compiler : public Engine {
    QString failure;
    QCache<QString, QJsonObject> cache{8 * 1024 * 1024};

  public:
    Compiler() : Engine(384) {
        initializeCompiler();
        QDir directory(":/ts");
        QJsonObject libraries;
        for (const auto &name : directory.entryList({"*.d.ts"}, QDir::Files)) {
            QFile file(directory.filePath(name));
            if (file.open(QIODevice::ReadOnly))
                libraries.insert(name, QString::fromUtf8(file.readAll()));
        }
        Value global(ctx, JS_GetGlobalObject(ctx));
        JS_SetPropertyStr(ctx, global, "libraries", json(libraries));
        for (auto path : {":/ts/typescript.js", ":/runtime/compiler.js"}) {
            QFile file(path);
            if (!file.open(QIODevice::ReadOnly)) {
                failure = "Missing TypeScript compiler resource.";
                break;
            }
            if (JS_IsException(eval(file.readAll(), path))) {
                failure = exception();
                break;
            }
        }
    }
    QJsonObject request(const QJsonObject &input) {
        if (!failure.isEmpty())
            return {{"error", failure}};
        limit(15000);
        auto fn = eval("compileRequest", "host");
        Value arg(ctx, json(input));
        if (JS_IsException(arg) || JS_IsException(fn))
            return {{"error", exception()}};
        Value result(ctx, JS_Call(ctx, fn, undefinedValue, 1, &arg.value));
        if (JS_IsException(result))
            return {{"error", exception()}};
        Value encoded(ctx, JS_JSONStringify(ctx, result, undefinedValue, undefinedValue));
        if (JS_IsException(encoded))
            return {{"error", exception()}};
        return QJsonDocument::fromJson(encoded.text().toUtf8()).object();
    }
    QJsonObject compile(const QString &text, int index) {
        if (auto *cached = cache.object(text))
            return *cached;
        auto result = request({{"mode", "emit"}, {"text", text}, {"index", index}});
        if (result.contains("code"))
            cache.insert(text, new QJsonObject(result),
                         int(text.size() + result["code"].toString().size()) + 1);
        return result;
    }
};

Compiler &compiler() {
    static thread_local Compiler instance;
    return instance;
}
#endif

QJsonObject executableScript(const QString &text, int index) {
#ifdef RPG_MOBILE_BUILD
    Q_UNUSED(index);
    static const auto compiled = [] {
        QFile file(":/Scripts.json");
        return file.open(QIODevice::ReadOnly) ? QJsonDocument::fromJson(file.readAll()).object()
                                              : QJsonObject{};
    }();
    const auto script = compiled.value(scriptId(text)).toObject();
    if (script.isEmpty())
        return {{"error", "Missing compiled script. Export this game again."}};
    return script;
#else
    return compiler().compile(text, index);
#endif
}

struct Source {
    int section;
    QString origin;
    QJsonArray lines;
    ScriptError error(const QString &message, int line) const {
        return {message, section, qMax(1, line - int(!origin.isEmpty())), origin};
    }
};
QString wrapEvent(const QString &key, const QString &code) {
    return "eventScripts[\"" + key + "\"] = function () {\n" + code + "\n};";
}

template <class F> ScriptError eachEvent(const Project &p, F visit) {
    for (auto map = p.maps.cbegin(); map != p.maps.cend(); ++map) {
        for (auto event = map->events.cbegin(); event != map->events.cend(); ++event) {
            for (int i = 0; i < event->commands.size(); ++i) {
                const auto &command = event->commands[i];
                if (command.type != CommandType::Script)
                    continue;
                const auto key = QString("%1/%2/%3").arg(map.key()).arg(event.key() + 1).arg(i);
                const auto label =
                    QString("Event %1 on %2, command %3").arg(event->name, map->name).arg(i + 1);
                if (auto error = visit(label, wrapEvent(key, command.text)))
                    return error;
            }
        }
    }
    return {};
}
#ifndef RPG_MOBILE_BUILD
ScriptError check(const QList<Script> &scripts, const QList<Script> &events) {
    QJsonArray sources;
    for (auto &s : scripts)
        sources.append(s.enabled ? QJsonValue(s.source) : QJsonValue());
    for (auto &s : events)
        sources.append(s.source);
    const auto result = compiler().request({{"mode", "check"}, {"sources", sources}});
    if (!result.contains("error"))
        return {};
    int index = result["index"].toInt(-1);
    Source origin{index, {}, {}};
    if (index >= scripts.size())
        origin = {-1, events.value(index - scripts.size()).name, {}};
    return origin.error(result["error"].toString(), result["line"].toInt(1));
}
#endif
} // namespace

QString ScriptError::describe(const QList<Script> &scripts) const {
    QString label = section >= 0 && section < scripts.size() ? scripts[section].name
                    : origin.isEmpty()                       ? QString("TypeScript")
                                                             : origin;
    return QString("%1, line %2\n%3").arg(label).arg(line).arg(message);
}

struct ScriptSession::Impl : Engine {
    QList<Source> sources;
    JSValue frame = undefinedValue;
    JSValue online = undefinedValue;
    Impl() : Engine(192) {}
    ~Impl() {
        limit(2000);
        eval("if (typeof Behaviour !== 'undefined') Behaviour.removeAll();", "shutdown");
        JS_FreeValue(ctx, frame);
        JS_FreeValue(ctx, online);
    }

    ScriptError runtimeError() {
        QString stack;
        const auto message = exception(&stack);
        static const QRegularExpression location(R"(script_(\d+)\.js:(\d+))");
        const auto match = location.match(stack);
        const int file = match.captured(1).toInt();
        if (match.hasMatch() && file < sources.size()) {
            const auto &source = sources.at(file);
            int line = match.captured(2).toInt();
            return source.error(message, source.lines.at(line - 1).toInt(line));
        }
        return {message, -1, 1, {}};
    }
    ScriptError load(const QString &text, int index, QString origin = {}) {
        if (text.trimmed().isEmpty())
            return {};
        auto output = executableScript(text, index);
        Source source{index, origin, output["lines"].toArray()};
        if (!output.contains("code"))
            return source.error(output["error"].toString("TypeScript compilation failed."),
                                output["line"].toInt(1));
        auto name = "script_" + QByteArray::number(sources.size()) + ".js";
        sources.append(source);
        limit(2000);
        if (JS_IsException(eval(output["code"].toString().toUtf8(), name)))
            return runtimeError();
        return {};
    }
    Value keys(const QStringList &keys) {
        auto array = JS_NewArray(ctx);
        for (int i = 0; i < keys.size(); ++i)
            JS_SetPropertyUint32(ctx, array, i, JS_NewString(ctx, keys[i].toUtf8().constData()));
        return {ctx, array};
    }
    Value invoke(JSValue object, const char *method, int argc, JSValue *args) {
        auto key = JS_NewAtom(ctx, method);
        auto result = JS_Invoke(ctx, object, key, argc, args);
        JS_FreeAtom(ctx, key);
        return {ctx, result};
    }
    ScriptError readObject(const Value &value, QJsonObject &out) {
        if (JS_IsException(value))
            return runtimeError();
        Value encoded(ctx, JS_JSONStringify(ctx, value, undefinedValue, undefinedValue));
        if (JS_IsException(encoded))
            return runtimeError();
        size_t size = 0;
        const char *text = JS_ToCStringLen(ctx, &size, encoded);
        if (!text)
            return runtimeError();
        QJsonDocument data;
        if (size <= maxOnlineSave)
            data = QJsonDocument::fromJson(QByteArray::fromRawData(text, size));
        JS_FreeCString(ctx, text);
        if (size > maxOnlineSave)
            return {"Online data exceeds 256 KiB.", -1, 1, "Online"};
        if (!data.isObject())
            return {"Expected a JSON object.", -1, 1, "Online"};
        out = data.object();
        return {};
    }
    ScriptError tick(Frame &out, const QStringList &pressed, const QStringList &held) {
        out = {};
        limit(JS_IsUndefined(online) ? 2000 : 100);
        if (JS_IsUndefined(frame)) {
            auto callback = eval("(pressed, held) => Main.frame(pressed, held)", "frame");
            if (JS_IsException(callback))
                return runtimeError();
            frame = JS_DupValue(ctx, callback);
        }
        auto taps = keys(pressed), down = keys(held);
        JSValue args[] = {taps, down};
        Value result(ctx, JS_Call(ctx, frame, undefinedValue, 2, args));
        if (JS_IsException(result))
            return runtimeError();
        if (JS_IsNull(result)) {
            out.finished = true;
            return {};
        }
        const int count = result.length();
        if (count < 0 || count > 8192)
            return {"Main.frame must return up to 8192 draw commands or null.", -1, 1, {}};
        qsizetype bytes = 0;
        for (int i = 0; i < count; ++i) {
            auto row = result.at(i);
            if (JS_IsException(row))
                return runtimeError();
            const int size = row.length();
            if (size < 1 || size > 16)
                return {"Invalid draw command.", -1, 1, {}};
            QJsonArray command;
            for (int j = 0; j < size; ++j) {
                auto field = row.at(j);
                if (JS_IsException(field))
                    return runtimeError();
                if (JS_IsString(field)) {
                    const auto text = field.text();
                    auto length = text.toUtf8().size();
                    bytes += length;
                    if (length > 4096 || bytes > 1048576)
                        return {"Too much text in one frame.", -1, 1, {}};
                    command.append(text);
                } else if (JS_IsNumber(field)) {
                    double number;
                    if (JS_ToFloat64(ctx, &number, field) != 0 || !qIsFinite(number))
                        return {"Invalid draw coordinate.", -1, 1, {}};
                    command.append(number);
                } else {
                    return {"Draw arguments must be numbers or strings.", -1, 1, {}};
                }
            }
            out.draws.append(command);
        }
        return {};
    }
};

ScriptSession::ScriptSession() : impl(std::make_unique<Impl>()) {}
ScriptSession::~ScriptSession() = default;
ScriptError ScriptSession::start(const Project &p) {
    auto &vm = *impl;
    Value global(vm.ctx, JS_GetGlobalObject(vm.ctx));
    auto console = JS_NewObject(vm.ctx);
    JS_SetPropertyStr(vm.ctx, console, "log", JS_NewCFunction(vm.ctx, logMessage, "log", 1));
    JS_SetPropertyStr(vm.ctx, global, "console", console);
    auto data = vm.json(runtimeData(p));
    if (JS_IsException(data) || JS_SetPropertyStr(vm.ctx, global, "dataProject", data) < 0 ||
        JS_SetPropertyStr(vm.ctx, global, "eventScripts", JS_NewObject(vm.ctx)) < 0)
        return vm.runtimeError();
    if (auto error =
            eachEvent(p, [&](const QString &label, const QString &text) { return vm.load(text, -1, label); }))
        return error;
    for (int i = 0; i < p.scripts.size(); ++i)
        if (auto error = run(p.scripts[i], i))
            return error;
    return {};
}
ScriptError ScriptSession::run(const Script &script, int index) {
    return script.enabled ? impl->load(script.source, index) : ScriptError{};
}
ScriptError ScriptSession::frame(Frame &out, const QStringList &pressed, const QStringList &held) {
    return impl->tick(out, pressed, held);
}

ScriptError ScriptSession::beginOnline(const QString &name, const QJsonObject &saved,
                                       const QJsonObject &world) {
    auto &vm = *impl;
    if (!JS_IsUndefined(vm.online))
        return {"This session is already online.", -1, 1, "Online"};
    auto bytes = QJsonDocument(saved).toJson(QJsonDocument::Compact);
    if (bytes.size() > maxOnlineSave)
        return {"Character data exceeds 256 KiB.", -1, 1, "Online"};

    // Projects saved before multiplayer keep their own script list. Supply the adapter only in this VM.
    vm.limit(2000);
    auto missing = vm.eval("typeof Online === 'undefined'", "online");
    if (JS_IsException(missing))
        return vm.runtimeError();
    if (JS_ToBool(vm.ctx, missing))
        if (auto error = vm.load(scriptTemplate("Online").source, -1))
            return error;
    auto adapter = vm.eval("Online", "online");
    if (JS_IsException(adapter))
        return vm.runtimeError();
    auto utf8 = name.toUtf8();
    Value player(vm.ctx, JS_NewStringLen(vm.ctx, utf8.constData(), utf8.size()));
    Value data(vm.ctx, JS_ParseJSON(vm.ctx, bytes.constData(), bytes.size(), "character.json"));
    Value initial(vm.ctx, vm.json(world));
    if (JS_IsException(player) || JS_IsException(data) || JS_IsException(initial))
        return vm.runtimeError();
    JSValue args[] = {player, data, initial};
    auto result = vm.invoke(adapter, "begin", 3, args);
    if (JS_IsException(result))
        return vm.runtimeError();
    vm.online = JS_DupValue(vm.ctx, adapter);
    return {};
}

ScriptError ScriptSession::setOnlineWorld(const QJsonObject &world) {
    auto &vm = *impl;
    if (JS_IsUndefined(vm.online))
        return {"The session is offline.", -1, 1, "Online"};
    if (world["count"].toInt(-1) < 0 || !world["players"].isArray() || !world["values"].isObject() ||
        !validWorldValues(world["values"].toObject()))
        return {"Invalid world update.", -1, 1, "Online"};
    vm.limit(100);
    Value data(vm.ctx, vm.json(world));
    if (JS_IsException(data))
        return vm.runtimeError();
    auto result = vm.invoke(vm.online, "updateWorld", 1, &data.value);
    return JS_IsException(result) ? vm.runtimeError() : ScriptError{};
}

ScriptError ScriptSession::administer(const QJsonObject &request, QJsonObject &result) {
    auto &vm = *impl;
    result = {};
    if (JS_IsUndefined(vm.online))
        return {"The session is offline.", -1, 1, "Online"};
    const auto action = request["action"].toString();
    if (action != "inspect" && action != "edit" && action != "teleport")
        return {"Unknown character action.", -1, 1, "Online"};
    vm.limit(action == "teleport" ? 500 : 100);
    Value handler(vm.ctx, JS_GetPropertyStr(vm.ctx, vm.online, "administer"));
    if (JS_IsException(handler))
        return vm.runtimeError();
    if (!JS_IsFunction(vm.ctx, handler))
        return {"The project's Online section does not support character administration.", -1, 1, "Online"};
    Value data(vm.ctx, vm.json(request));
    if (JS_IsException(data))
        return vm.runtimeError();
    Value reply(vm.ctx, JS_Call(vm.ctx, handler, vm.online, 1, &data.value));
    return vm.readObject(reply, result);
}

ScriptError ScriptSession::onlineState(QJsonObject &out, bool save) {
    auto &vm = *impl;
    out = {};
    if (JS_IsUndefined(vm.online))
        return {"The session is offline.", -1, 1, "Online"};
    vm.limit(100);
    JSValue arg = JS_NewBool(vm.ctx, save);
    auto state = vm.invoke(vm.online, "state", 1, &arg);
    if (JS_IsException(state))
        return vm.runtimeError();

    // Read pose fields directly. JSON encoding is only needed for saves and nonempty shared writes.
    static constexpr struct {
        const char *name;
        int low, high;
    } fields[] = {{"map", 1, 999999},
                  {"x", 0, MaxExtent - 1},
                  {"y", 0, MaxExtent - 1},
                  {"px", 0, MaxExtent * Tile - 1},
                  {"py", 0, MaxExtent * Tile - 1},
                  {"facing", 0, 3},
                  {"step", 0, 2},
                  {"graphic", 0, 6}};
    QJsonObject snapshot;
    for (const auto &field : fields) {
        auto value = state.property(field.name);
        if (JS_IsException(value))
            return vm.runtimeError();
        double number;
        if (!JS_IsNumber(value) || JS_ToFloat64(vm.ctx, &number, value) || !qIsFinite(number) ||
            number < field.low || number > field.high || int(number) != number)
            return {QString("Invalid character field %1.").arg(field.name), -1, 1, "Online"};
        snapshot.insert(field.name, int(number));
    }
    auto visible = state.property("onMap");
    if (JS_IsException(visible))
        return vm.runtimeError();
    if (!JS_IsBool(visible))
        return {"Invalid map visibility.", -1, 1, "Online"};
    snapshot.insert("onMap", bool(JS_ToBool(vm.ctx, visible)));
    auto battle = state.property("battle");
    if (!JS_IsUndefined(battle)) {
        QJsonObject fight;
        if (auto error = vm.readObject(battle, fight))
            return error;
        snapshot.insert("battle", fight);
    }
    auto pending = state.property("writes");
    QJsonObject writes;
    if (!JS_IsUndefined(pending)) {
        if (auto error = vm.readObject(pending, writes))
            return error;
        if (!validWorldValues(writes))
            return {"Invalid shared variables.", -1, 1, "Online"};
    }
    snapshot.insert("writes", writes);
    if (save) {
        QJsonObject character;
        if (auto error = vm.readObject(state.property("save"), character))
            return error;
        snapshot.insert("save", character);
    }
    out = snapshot;
    return {};
}

#ifndef RPG_MOBILE_BUILD
void DefinitionIndex::build(const QList<Script> &scripts) {
    sources = {};
    for (auto &script : scripts)
        sources.append(script.source);
}
ScriptLink DefinitionIndex::at(int section, int position) const {
    const auto result = compiler().request(
        {{"mode", "definition"}, {"sources", sources}, {"index", section}, {"position", position}});
    ScriptLink link{result["start"].toInt(), result["length"].toInt(), {}};
    for (auto entry : result["targets"].toArray()) {
        auto target = entry.toArray();
        link.targets.append(
            {target.at(0).toInt(), target.at(1).toInt(), target.at(2).toInt(), target.at(3).toString()});
    }
    return link;
}
QStringList DefinitionIndex::completions(int section, int position) const {
    const auto result = compiler().request(
        {{"mode", "complete"}, {"sources", sources}, {"index", section}, {"position", position}});
    QStringList names;
    for (auto name : result["names"].toArray())
        names.append(name.toString());
    return names;
}

ScriptError compileMobileScripts(const Project &project, QJsonObject &output) {
    output = {};
    auto add = [&](const QString &text, int index, const QString &origin) -> ScriptError {
        const auto id = scriptId(text);
        if (output.contains(id))
            return {};
        const auto result = compiler().compile(text, index);
        if (!result.contains("code"))
            return Source{index, origin, {}}.error(result["error"].toString("Cannot compile script."),
                                                   result["line"].toInt(1));
        output.insert(id, result);
        return {};
    };
    for (int i = 0; i < project.scripts.size(); ++i) {
        const auto &script = project.scripts.at(i);
        if (script.enabled)
            if (auto error = add(script.source, i, {}))
                return error;
    }
    return eachEvent(project,
                     [&](const QString &label, const QString &text) { return add(text, -1, label); });
}
#endif

QJsonObject loginTheme(const Project &project) {
    // Evaluate only the layout script, in its own VM, before starting any map or accepting input.
    for (int index = 0; index < project.scripts.size(); ++index) {
        const auto &section = project.scripts[index];
        if (section.name != "LoginScreen" || !section.enabled)
            continue;
        const auto js = executableScript(section.source, index);
        if (!js.contains("code"))
            return {};
        Engine vm(32);
        vm.limit(500);
        Value global(vm.ctx, JS_GetGlobalObject(vm.ctx));
        JS_SetPropertyStr(vm.ctx, global, "game", vm.json({{"title", project.title}}));
        if (JS_IsException(vm.eval(js["code"].toString().toUtf8(), "LoginScreen.js")))
            return {};
        const auto result = vm.eval("JSON.stringify(LoginScreen.create(game.title))", "layout");
        if (JS_IsException(result) || !JS_IsString(result))
            return {};
        return QJsonDocument::fromJson(result.text().toUtf8()).object();
    }
    return {};
}

#ifndef RPG_MOBILE_BUILD
ScriptError checkScripts(const QList<Script> &scripts) {
    return check(scripts, {});
}
ScriptError checkEventScript(const QList<Script> &scripts, const QString &source) {
    return check(scripts, {{"Event script", wrapEvent("preview", source)}});
}
ScriptError checkProjectScripts(const Project &p) {
    QList<Script> events;
    eachEvent(p, [&](const QString &label, const QString &text) {
        events.append({label, text});
        return ScriptError{};
    });
    return check(p.scripts, events);
}
#endif
} // namespace rpg
