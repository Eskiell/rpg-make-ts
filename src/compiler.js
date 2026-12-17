// This VM hosts the compiler only. Project code runs in a separate QuickJS runtime.
const compileRequest = (() => {
    // QuickJS omits Intl. The language service only needs a stable order for suggestions.
    globalThis.Intl ??= {
        Collator: class {
            compare(a, b) { return a < b ? -1 : a > b ? 1 : 0; }
        }
    };
    const options = {
        target: ts.ScriptTarget.ES2020,
        module: ts.ModuleKind.ESNext,
        strict: true,
        skipLibCheck: true,
        sourceMap: true,
        types: [],
        newLine: ts.NewLineKind.LineFeed
    };
    const files = new Map();
    let version = 0;
    const host = {
        getCompilationSettings: () => options,
        getScriptFileNames: () => [...files.keys()],
        getScriptVersion: name => String(files.get(name)?.version ?? 0),
        getScriptSnapshot: name => {
            const text = host.readFile(name);
            return text === undefined ? undefined : ts.ScriptSnapshot.fromString(text);
        },
        getCurrentDirectory: () => "",
        getDefaultLibFileName: () => "lib.es2020.d.ts",
        fileExists: name => files.has(name) || Object.hasOwn(libraries, name),
        readFile: name => files.get(name)?.text ?? libraries[name]
    };
    const service = ts.createLanguageService(host);
    const fileName = index => "section" + index + ".ts";
    function sync(sources) {
        const next = new Set();
        sources.forEach((text, index) => {
            if (text === null) return;
            const name = fileName(index);
            next.add(name);
            if (files.get(name)?.text !== text) files.set(name, {text, version: ++version, index});
        });
        for (const name of files.keys()) if (!next.has(name)) files.delete(name);
    }

    function error(diagnostic, index) {
        const line = diagnostic.file?.getLineAndCharacterOfPosition(diagnostic.start ?? 0).line ?? 0;
        const message = ts.flattenDiagnosticMessageText(diagnostic.messageText, "\n");
        return {error: "TS" + diagnostic.code + " " + message, index, line: line + 1};
    }

    function emit(text, index) {
        const output = ts.transpileModule(text, {
            fileName: fileName(index), compilerOptions: options, reportDiagnostics: true
        });
        if (output.diagnostics.length) return error(output.diagnostics[0], index);
        const lines = [];
        for (const entry of ts.decodeMappings(JSON.parse(output.sourceMapText).mappings)) {
            if (entry.sourceLine !== undefined) lines[entry.generatedLine] ??= entry.sourceLine + 1;
        }
        return {code: output.outputText, lines};
    }

    function definition(name, position) {
        const program = service.getProgram();
        const node = ts.getTokenAtPosition(program.getSourceFile(name), position);
        if (!ts.isIdentifier(node) || position < node.getStart() || position >= node.end) return {};
        const symbol = program.getTypeChecker().getSymbolAtLocation(node);
        const targets = [];
        // A union of scene types can expose several implementations of the same method.
        for (const decl of symbol?.getDeclarations() ?? []) {
            const file = files.get(decl.getSourceFile().fileName);
            if (!file || !decl.name || !ts.isIdentifier(decl.name)) continue;
            const owner = decl.parent.name?.text;
            const label = (owner ? owner + "." : "") + decl.name.text +
                (ts.isMethodDeclaration(decl) || ts.isFunctionDeclaration(decl) ? "()" : "");
            targets.push([file.index, decl.name.getStart(), decl.name.getWidth(), label]);
        }
        return {start: node.getStart(), length: node.getWidth(), targets};
    }

    return request => {
        const {mode, index, position, sources} = request;
        if (mode === "emit") return emit(request.text, index);
        sync(sources);
        if (mode === "check") {
            for (const name of files.keys()) {
                const syntax = service.getSyntacticDiagnostics(name);
                if (syntax.length) return error(syntax[0], files.get(name).index);
                const source = service.getProgram().getSourceFile(name);
                if (ts.isExternalModule(source)) {
                    return {error: "Use shared script sections without imports or exports.",
                            index: files.get(name).index, line: 1};
                }
            }
            for (const [name, file] of files) {
                const diagnostics = service.getSemanticDiagnostics(name);
                if (diagnostics.length) return error(diagnostics[0], file.index);
            }
            return {};
        }
        const name = fileName(index);
        if (!files.has(name)) return {};
        if (mode === "definition") return definition(name, position);
        const result = service.getCompletionsAtPosition(name, position, {});
        return {names: result?.entries.map(entry => entry.name) ?? []};
    };
})();
