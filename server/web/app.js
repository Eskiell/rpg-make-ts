"use strict";

const byId = id => document.getElementById(id);
const all = selector => document.querySelectorAll(selector);
const tabs = [...all("nav a")];
const keyName = "rpg-server-key";
const controls = byId("rules");
const playerDialog = byId("player");
const confirmDialog = byId("confirm");
const worldButtons = "#power-button, [data-action], #moderate button, #command button, #rules [type=submit]";
const runningOnly = "[data-action=save]";
const samples = { cpu: [], memory: [], latency: [] };
const signature = new Map();
let statusData, selected, key;
let pendingRead, actionPending = false, online = false, rulesDirty = false;
let timer, noticeTimeout;

function node(tag, className, text) {
    const e = document.createElement(tag);
    if (className) e.className = className;
    if (text != null) e.textContent = text;
    return e;
}

function group(className, ...children) {
    const e = node("div", className);
    e.append(...children);
    return e;
}

function svg(name) {
    return document.createElementNS("http://www.w3.org/2000/svg", name);
}

function icon(id) {
    const e = svg("svg");
    const use = svg("use");
    use.setAttribute("href", "#icon-" + id);
    e.append(use);
    e.setAttribute("aria-hidden", "true");
    return e;
}

function button(text, onClick, className) {
    const b = node("button", className, text);
    b.type = "button";
    b.addEventListener("click", onClick);
    return b;
}

function empty(iconId, title, text) {
    return group("empty", icon(iconId), node("strong", "", title), text);
}

function label(id, text) {
    byId(id).textContent = text;
}

function message(id, text) {
    byId(id).hidden = !text;
    label(id, text);
}

function notify(text, error = false) {
    const box = byId("notice");
    // Place notices above the active modal even when it is in the browser's top layer.
    const parent = playerDialog.open ? playerDialog : document.body;
    parent.append(box);
    box.classList.toggle("failure", error);
    message("notice", text);
    clearTimeout(noticeTimeout);
    noticeTimeout = setTimeout(() => box.hidden = true, error ? 7500 : 4500);
}

function confirmAction(question, detail, verb, dangerous = true) {
    label("question", question);
    label("detail", detail);
    label("proceed", verb);
    byId("proceed").className = dangerous ? "danger" : "primary";
    confirmDialog.returnValue = "";
    return new Promise(resolve => {
        confirmDialog.addEventListener("close", () => resolve(confirmDialog.returnValue === "yes"), { once: true });
        confirmDialog.showModal();
    });
}

function localDate(value, short = false) {
    const date = new Date(value);
    if (!Number.isFinite(date.getTime())) return "—";
    return short ? date.toLocaleTimeString() : date.toLocaleString();
}

function duration(seconds) {
    const parts = [];
    const days = Math.floor(seconds / 86400);
    const hours = Math.floor(seconds / 3600) % 24;
    const minutes = Math.floor(seconds / 60) % 60;
    if (days) parts.push(days + "d");
    if (hours || days) parts.push(hours + "h");
    if (minutes || hours || days) parts.push(minutes + "m");
    if (!hours && !days) parts.push(Math.floor(seconds % 60) + "s");
    return parts.join(" ");
}

function number(value) {
    return Number.isFinite(value) ? value.toLocaleString(undefined, { maximumFractionDigits: 1 }) : "—";
}

function mapName(id) {
    return statusData.maps.find(m => m.id === id)?.name || "Map " + id;
}

function matches(values, query) {
    return values.join(" ").toLocaleLowerCase().includes(query.trim().toLocaleLowerCase());
}

// Skip unchanged lists to keep keyboard focus stable while polling.
function updateList(id, data, render) {
    const next = JSON.stringify(data);
    if (signature.get(id) === next) return;
    const container = byId(id);
    const focused = document.activeElement;
    const previous = container.contains(focused) ? focused.getAttribute("aria-label") : null;
    const rows = render();
    container.replaceChildren(...rows);
    container.classList.add("entries");
    signature.set(id, next);
    if (previous) {
        const current = [...container.querySelectorAll("button")].find(b => b.getAttribute("aria-label") === previous);
        current?.focus({ preventScroll: true });
    }
}

function metric(id, value, unit) {
    const box = byId(id);
    box.replaceChildren(node("strong", "", number(value)), node("span", "", unit));
    if (id === "online") {
        const slots = node("progress");
        slots.max = Math.max(1, statusData.capacity);
        slots.value = value;
        slots.setAttribute("aria-label", "Player slots in use");
        box.append(slots);
        return;
    }
    // Plot only samples actually observed since sign-in.
    const history = samples[id];
    if (!Number.isFinite(value)) {
        history.length = 0;
        return;
    }
    history.push(value);
    if (history.length > 40) history.shift();
    if (history.length < 2) return;
    const chart = svg("svg");
    chart.setAttribute("viewBox", "0 0 80 28");
    chart.setAttribute("preserveAspectRatio", "none");
    chart.setAttribute("class", "spark");
    chart.setAttribute("aria-hidden", "true");
    const max = Math.max(1, ...history);
    const line = svg("polyline");
    const points = history.map((n, i) => (2 + i * 76 / (history.length - 1)) + "," + (25 - n * 22 / max));
    line.setAttribute("points", points.join(" "));
    line.setAttribute("vector-effect", "non-scaling-stroke");
    chart.append(line);
    box.append(chart);
}

function overview() {
    const s = statusData;
    label("running", s.running ? "Running" : "Stopped");
    byId("running").classList.toggle("online", s.running);
    label("uptime", "Uptime " + duration(s.uptime));
    label("world-title", s.title);
    byId("world-title").title = s.worldId;
    const host = s.bind.includes(":") ? "[" + s.bind + "]" : s.bind;
    label("address", host + ":" + s.port);
    label("backend", s.backend);
    const power = byId("power-button");
    power.className = s.running ? "danger" : "primary";
    power.querySelector("span").textContent = s.running ? "Stop server" : "Start server";
    metric("online", s.players.length, "/ " + s.capacity);
    metric("cpu", s.cpu, "%");
    metric("memory", s.memory, "MiB");
    metric("latency", s.latency, "ms");
    byId("latency").title = s.latency == null ? "No latency samples yet" : "Player round-trip time";
}

function avatar(p) {
    return node("span", "avatar a" + Number(p.graphic), Array.from(p.name)[0]?.toUpperCase());
}

function description(title, subtitle) {
    return group("meta", node("strong", "", title), node("small", "", subtitle));
}

function locationText(p) {
    return mapName(p.map) + " (" + p.x + ", " + p.y + ")";
}

function playerButton(name, text, className = "") {
    const b = button(text, () => openPlayer(name), className);
    b.setAttribute("aria-label", "Manage " + name);
    return b;
}

function playerRow(p, compact) {
    const manage = playerButton(p.name, "Manage", "end");
    const state = p.battle ? node("span", "badge warning", p.battle)
        : p.muted ? node("span", "badge error", "Muted")
        : node("span", "badge info", p.hp == null ? "Online" : "HP " + p.hp + " / " + p.maxHp);
    if (compact) {
        return group("entry", avatar(p), description(p.name, locationText(p)), state, manage);
    }
    const name = group("row start person", avatar(p), node("strong", "", p.name));
    const location = description(mapName(p.map), "X " + p.x + "   ·   Y " + p.y);
    const condition = group("meta", state, node("small", "", "XP " + number(p.xp) + " · " + number(p.gold) + " gold"));
    const latency = node("span", "mono", number(p.latency) + " ms");
    return group("entry tall", name, location, condition, latency, manage);
}

function players(compact) {
    const id = compact ? "roster" : "all-players";
    const query = compact ? "" : byId("player-search").value.trim();
    const list = compact ? statusData.players.slice(0, 5)
        : statusData.players.filter(p => matches([p.name, mapName(p.map)], query));
    updateList(id, [list, query, statusData.running], () => {
        if (list.length) return list.map(p => playerRow(p, compact));
        if (query) return [empty("search", "No matching players", "Try another character or map name.")];
        return [empty("people", "No players online", statusData.running
            ? "New arrivals will appear here." : "Start the server to accept players.")];
    });
}

function restrictions() {
    const { bans, mutes } = statusData;
    updateList("restrictions", [bans, mutes], () => {
        const rows = [];
        for (const [names, state, action] of [[bans, "Banned", "unban"], [mutes, "Muted", "unmute"]]) {
            for (const name of names) {
                const b = button(action === "unban" ? "Unban" : "Unmute", () => moderate(action, name), "end");
                b.dataset.action = action;
                b.setAttribute("aria-label", b.textContent + " " + name);
                rows.push(group("entry", node("strong", "", name), node("span", "badge warning", state), b));
            }
        }
        return rows.length ? rows : [empty("people", "No restrictions", "Muted and banned characters will appear here.")];
    });
}

function battles(compact) {
    const id = compact ? "encounters" : "all-battles";
    const list = compact ? statusData.battles.slice(0, 3) : statusData.battles;
    label("fight-summary", statusData.battles.length + " active");
    updateList(id, list, () => {
        if (!list.length) return [empty("swords", "No active battles", "Shared encounters will appear here.")];
        return list.map(fight => {
            const health = node("span", "", "HP " + number(fight.hp) + " / " + number(fight.maxHp));
            const header = group("row", node("strong", "", fight.enemy), health);
            const progress = node("progress");
            progress.max = Math.max(1, fight.maxHp);
            progress.value = fight.hp;
            progress.setAttribute("aria-label", fight.enemy + " HP");
            const area = node("small");
            area.append(icon("pin"), mapName(fight.map) + " · Event " + fight.event);
            const team = group("fighters");
            for (const name of fight.fighters) team.append(playerButton(name, name));
            return group("fight", header, progress, area, team);
        });
    });
}

function logs(compact) {
    const query = compact ? "" : byId("log-search").value;
    const list = statusData.logs.filter(l => matches([l.at, l.level, l.message], query))
        .reverse().sort((a, b) => Date.parse(b.at) - Date.parse(a.at));
    const rows = compact ? list.slice(0, 5) : list;
    updateList(compact ? "activity" : "all-logs", [rows, query], () => {
        if (!rows.length) return [empty("list", query ? "No matching events" : "No log entries", "")];
        return rows.map(entry => {
            const time = node("time", "", localDate(entry.at, compact));
            time.title = localDate(entry.at);
            time.dateTime = entry.at;
            const level = entry.level.toLowerCase();
            const style = /warn/.test(level) ? "warning" : /error|fail/.test(level) ? "error" : "info";
            return group("log", time, node("span", "badge " + style, level), node("span", "message", entry.message));
        });
    });
}

function backups() {
    const { backups, running } = statusData;
    updateList("all-backups", [backups, running], () => {
        if (!backups.length) return [empty("database", "No backups yet", "Create a backup to preserve the current world.")];
        return [...backups].sort((a, b) => Date.parse(b.at) - Date.parse(a.at)).map(file => {
            const restore = button("Restore", async () => {
                if (statusData.running) return;
                if (await confirmAction("Restore this backup?", file.name + "\nCurrent world data will be replaced.", "Restore")) {
                    await action({ action: "restore", name: file.name });
                }
            }, "danger");
            restore.dataset.action = "restore";
            restore.setAttribute("aria-label", "Restore " + file.name);
            const size = file.size >= 1048576 ? number(file.size / 1048576) + " MiB"
                : file.size >= 1024 ? number(file.size / 1024) + " KiB" : file.size + " bytes";
            return group("entry", icon("database"), description(file.name, localDate(file.at)), node("span", "mono", size), restore);
        });
    });
}

function showPage() {
    const name = location.hash.slice(1);
    const current = tabs.find(t => t.hash.slice(1) === name) || tabs[0];
    for (const tab of tabs) {
        const selected = tab === current;
        byId(tab.hash.slice(1)).hidden = !selected;
        if (selected) tab.setAttribute("aria-current", "page");
        else tab.removeAttribute("aria-current");
    }
    const title = current.childNodes[1].textContent.trim();
    label("page-title", title);
    document.title = title + " · RPG Make TS Server";
    closeMenu();
    if (playerDialog.open) playerDialog.close();
    if (statusData) {
        renderPage();
        byId("page-title").focus();
        window.scrollTo(0, 0);
    }
}

function renderPage() {
    switch (document.querySelector("nav a[aria-current]").hash) {
    case "#players": players(false); restrictions(); break;
    case "#battles": battles(false); break;
    case "#logs": logs(false); break;
    case "#backups": backups(); break;
    case "#settings": if (!rulesDirty) setRules(); break;
    case "#overview": players(true); battles(true); logs(true); break;
    }
    setEnabled();
}

function closeMenu() {
    byId("sidebar").classList.remove("open");
    byId("menu-button").setAttribute("aria-expanded", "false");
    byId("shade").hidden = true;
    document.querySelector(".content").inert = false;
}

byId("menu-button").onclick = () => {
    byId("sidebar").classList.add("open");
    byId("menu-button").setAttribute("aria-expanded", "true");
    byId("shade").hidden = false;
    document.querySelector(".content").inert = true;
    document.querySelector("nav a[aria-current]").focus();
};
byId("shade").onclick = closeMenu;
for (const tab of tabs) tab.onclick = closeMenu;
window.matchMedia("(max-width: 930px)").addEventListener("change", closeMenu);
window.addEventListener("keydown", event => {
    if (event.key === "Escape" && byId("sidebar").classList.contains("open")) {
        closeMenu();
        byId("menu-button").focus();
    }
});
window.addEventListener("hashchange", showPage);
showPage();

function field(name, caption, value, min, max) {
    const label = node("label", "", caption);
    const input = node("input");
    Object.assign(input, { type: "number", required: true, name, min, max, value: value ?? "" });
    label.append(input);
    return label;
}

const edit = byId("character");
const warp = byId("warp");
const destination = warp.elements.namedItem("map");

function updatePosition() {
    const map = statusData.maps.find(m => m.id === Number(destination.value));
    if (!map) return;
    const here = map.id === selected.map;
    byId("position").replaceChildren(
        field("x", "X (0–" + (map.width - 1) + ")", here ? selected.x : 0, 0, map.width - 1),
        field("y", "Y (0–" + (map.height - 1) + ")", here ? selected.y : 0, 0, map.height - 1)
    );
}
destination.onchange = updatePosition;

function selectTab(id) {
    for (const tab of all("[data-tab]")) {
        const active = tab.dataset.tab === id;
        tab.setAttribute("aria-pressed", active);
        byId(tab.dataset.tab).hidden = !active;
    }
}
for (const tab of all("[data-tab]")) tab.onclick = () => selectTab(tab.dataset.tab);

function openPlayer(name) {
    selected = statusData.players.find(p => p.name === name);
    if (!selected) return notify("That character has left the server.", true);
    label("profile-title", selected.name);
    byId("attributes").replaceChildren(
        field("hp", "HP (max " + selected.maxHp + ")", selected.hp, 1, selected.maxHp),
        field("gold", "Gold", selected.gold, 0, 999999999),
        field("xp", "Experience", selected.xp, 0, 999999999)
    );
    const items = statusData.items.map(item =>
        field("item-" + item.id, item.name + " (#" + item.id + ")", selected.items?.[item.id] ?? 0, 0, 999999));
    byId("inventory").replaceChildren(...items);
    if (!items.length) byId("inventory").append("This project has no items.");
    destination.replaceChildren(...statusData.maps.map(m => new Option(m.name + " (#" + m.id + ")", String(m.id))));
    destination.value = selected.map;
    updatePosition();
    selectTab(selected.editable ? "character" : "discipline");
    playerDialog.showModal();
    updateProfile();
    setEnabled();
}

function editableState(player) {
    return JSON.stringify([player.hp, player.maxHp, player.gold, player.xp, player.items]);
}

function updateProfile() {
    const current = statusData.players.find(p => p.name === selected.name);
    if (!current) {
        playerDialog.close();
        confirmDialog.close();
        notify(selected.name + " disconnected.");
        return;
    }
    const changed = editableState(current) !== editableState(selected);
    const detail = current.hp == null ? "Character data unavailable"
        : "Attack " + current.attack + " · " + (current.battle || "HP " + current.hp + " / " + current.maxHp);
    byId("identity").replaceChildren(avatar(current), description(locationText(current), detail));
    updateList("discipline", [current.name, current.muted], () => {
        const actions = [
            current.muted ? ["Unmute", "Allow this character to chat again."] : ["Mute", "Prevent this character from sending chat messages."],
            ["Kick", "Disconnect this character now."],
            ["Ban", "Disconnect this character and block future joins."]
        ];
        return actions.map(([text, description]) => {
            const b = button(text, () => moderate(text.toLowerCase(), current.name), text === "Ban" ? "danger" : "");
            b.dataset.action = text.toLowerCase();
            return group("row", node("p", "", description), b);
        });
    });
    message("busy-player", !current.editable ? "Editing and teleporting are unavailable until this character is idle on the map."
        : changed ? "Character data changed. Reopen this panel to edit the latest values." : "");
    edit.querySelector("button").disabled = !online || actionPending || !current.editable || changed;
    warp.querySelector("button").disabled = !online || actionPending || !current.editable;
}

byId("close-player").onclick = () => playerDialog.close();
playerDialog.addEventListener("close", () => {
    if (playerDialog.contains(byId("notice"))) document.body.append(byId("notice"));
    selected = null;
});

edit.onsubmit = async event => {
    event.preventDefault();
    if (!selected || edit.querySelector("button").disabled) return;
    const request = { action: "edit", name: selected.name, items: {} };
    for (const [key, value] of new FormData(edit)) {
        if (key.startsWith("item-")) {
            const id = key.slice(5);
            if (Number(value) !== (selected.items?.[id] ?? 0)) request.items[id] = Number(value);
        } else if (Number(value) !== selected[key]) request[key] = Number(value);
    }
    if (!Object.keys(request.items).length && Object.keys(request).length === 3) {
        notify("Change at least one value before saving.");
        return;
    }
    const accepted = await confirmAction("Save changes to " + selected.name + "?",
        "The new values will apply immediately.", "Save changes", false);
    if (accepted && selected && !edit.querySelector("button").disabled) await action(request);
};

warp.onsubmit = async event => {
    event.preventDefault();
    if (!selected || warp.querySelector("button").disabled) return;
    const request = { action: "teleport", name: selected.name };
    for (const [key, value] of new FormData(warp)) request[key] = Number(value);
    const accepted = await confirmAction("Teleport " + request.name + "?",
        "Move this character to " + locationText(request) + ".", "Teleport", false);
    if (accepted && selected && !warp.querySelector("button").disabled) await action(request);
};

async function moderate(verb, name) {
    const text = verb[0].toUpperCase() + verb.slice(1);
    const prompts = {
        ban: "This character will be disconnected and blocked from joining.",
        kick: "This character can reconnect after being disconnected.",
        mute: "This character will be unable to send chat messages.",
        unban: "This character will be allowed to join again.",
        unmute: "This character will be allowed to send chat messages again."
    };
    if (await confirmAction(text + " " + name + "?", prompts[verb], text, !verb.startsWith("un"))) {
        if (await action({ action: verb, name })) byId("moderate").reset();
    }
}
byId("moderate").onsubmit = event => {
    event.preventDefault();
    const name = event.target.elements.namedItem("player").value.trim();
    if (name) moderate("ban", name);
};

function setRules() {
    for (const field of controls.querySelectorAll("input")) field.value = statusData.rates[field.name];
}
controls.oninput = () => rulesDirty = true;
controls.onreset = event => {
    event.preventDefault();
    rulesDirty = false;
    setRules();
};
controls.onsubmit = async event => {
    event.preventDefault();
    const request = { action: "rates" };
    for (const [field, value] of new FormData(controls)) request[field] = Number(value);
    if (await confirmAction("Update world rules?", "The new settings apply to this world.", "Save rules", false)) {
        if (await action(request)) {
            rulesDirty = false;
            setRules();
        }
    }
};

function output(text, style) {
    const terminal = byId("output");
    terminal.append(node("div", style, text));
    while (terminal.childElementCount > 200) terminal.firstElementChild.remove();
    terminal.scrollTop = terminal.scrollHeight;
}
const command = byId("command");
const promptInput = command.elements.namedItem("command");
for (const example of all(".examples button")) {
    example.onclick = () => {
        promptInput.value = example.textContent;
        const match = /<[^>]+>/.exec(promptInput.value);
        promptInput.focus();
        if (match) promptInput.setSelectionRange(match.index, match.index + match[0].length);
    };
}
byId("clear").onclick = () => byId("output").replaceChildren();
command.onsubmit = async event => {
    event.preventDefault();
    const text = promptInput.value.trim();
    if (!text || actionPending) return;
    if (!/^(help|players|status|save|backup)$/i.test(text) &&
        !await confirmAction("Run this command?", text, "Run command")) return;
    output("> " + text, "input");
    if (await action({ action: "console", command: text })) promptInput.value = "";
    promptInput.focus();
};

byId("power-button").onclick = async () => {
    if (!statusData.running) return action({ action: "start" });
    if (await confirmAction("Stop the game server?", "Online players will be disconnected. This panel will remain available.", "Stop server")) {
        await action({ action: "stop" });
    }
};
for (const verb of ["save", "backup"]) {
    document.querySelector('[data-action="' + verb + '"]').onclick = () => action({ action: verb });
}

function setEnabled() {
    const busy = !online || actionPending;
    for (const e of all(worldButtons)) e.disabled = busy;
    for (const e of all(runningOnly)) e.disabled = busy || !statusData?.running;
    for (const e of all('[data-action="restore"]')) e.disabled = busy || statusData?.running;
    if (playerDialog.open && selected && statusData) updateProfile();
    byId("refresh").disabled = !!pendingRead || actionPending;
}

function remember(token) {
    try {
        if (token) sessionStorage.setItem(keyName, token);
        else sessionStorage.removeItem(keyName);
    } catch {
        // A private browsing policy may disable storage. Keep only the in-memory key.
    }
}

function signedOut(error = "") {
    pendingRead?.abort();
    clearTimeout(timer);
    key = "";
    remember("");
    confirmDialog.close();
    playerDialog.close();
    byId("app").hidden = true;
    byId("login").hidden = false;
    byId("notice").hidden = true;
    byId("auth").reset();
    message("login-message", error);
    byId("key").focus();
    document.title = "RPG Make TS Server";
    statusData = null;
    online = rulesDirty = false;
    for (const history of Object.values(samples)) history.length = 0;
    signature.clear();
    byId("output").replaceChildren();
    for (const id of ["command", "moderate"]) byId(id).reset();
    for (const id of ["player-search", "log-search"]) byId(id).value = "";
}

// Only the panel API receives the key. Never include it in URLs, markup or logs.
async function request(path, controller, payload) {
    const deadline = setTimeout(() => controller.abort(), payload ? 60000 : 10000);
    try {
        const response = await fetch("/api/" + path, {
            method: payload ? "POST" : "GET",
            headers: {
                Authorization: "Bearer " + key,
                ...(payload ? { "Content-Type": "application/json" } : {})
            },
            redirect: "error", cache: "no-store", credentials: "omit", signal: controller.signal,
            body: payload ? JSON.stringify(payload) : undefined
        });
        if (response.status === 401) {
            signedOut("The admin key was rejected. Check admin.token and sign in again.");
            return;
        }
        if (response.status === 429 && !statusData) {
            signedOut("Too many failed sign-ins. Wait one minute before trying again.");
            return;
        }
        const data = await response.json();
        if (!response.ok || !data.ok) throw new Error(data.error || "The server could not complete this request.");
        return data;
    } finally {
        clearTimeout(deadline);
    }
}

async function refresh(afterAction = false) {
    if (pendingRead || (actionPending && afterAction !== true) || !key) return;
    clearTimeout(timer);
    const read = pendingRead = new AbortController();
    setEnabled();
    try {
        const next = await request("status", read);
        if (!next || read !== pendingRead) return;
        const first = !statusData;
        statusData = next;
        online = true;
        if (first) {
            remember(key);
            byId("app").hidden = false;
            byId("login").hidden = true;
            byId("auth").reset();
            output("Enter help to list available commands.");
            showPage();
        }
        message("connection", "");
        label("online-count", next.players.length);
        label("battle-count", next.battles.length);
        label("sync-status", "Updated " + localDate(Date.now(), true));
        overview();
        renderPage();
    } catch (error) {
        if (!key || read !== pendingRead) return;
        if (!statusData) {
            signedOut("Could not connect to the server. Check that the panel is available and try again.");
            return;
        }
        online = false;
        label("sync-status", "Offline");
        message("connection", "Live updates unavailable. Showing the last known state. Retrying automatically.");
    } finally {
        if (read === pendingRead) {
            pendingRead = null;
            setEnabled();
            if (key) timer = setTimeout(refresh, 3000);
        }
    }
}

async function action(payload) {
    if (actionPending || !online || !key) return false;
    const session = key;
    actionPending = true;
    pendingRead?.abort();
    pendingRead = null;
    clearTimeout(timer);
    setEnabled();
    try {
        const data = await request("action", new AbortController(), payload);
        if (!data || key !== session) return false;
        if (playerDialog.open) playerDialog.close();
        const text = data.message || "Action completed.";
        if (payload.action === "console") output(text);
        else notify(text);
        return true;
    } catch (error) {
        if (key !== session) return false;
        const text = error.name === "AbortError" || error instanceof TypeError
            ? "No response. Check server logs before retrying this action." : error.message;
        if (payload.action === "console") output(text, "failure");
        else notify(text, true);
        return false;
    } finally {
        // Keep controls disabled until the new authoritative world state arrives.
        if (key) await refresh(true);
        actionPending = false;
        setEnabled();
    }
}

byId("auth").onsubmit = async event => {
    event.preventDefault();
    const token = byId("key").value.trim();
    if (!token || pendingRead || actionPending) return;
    key = token;
    message("login-message", "");
    const submit = event.target.querySelector("button");
    submit.disabled = true;
    try { await refresh(); } finally { submit.disabled = false; }
};
byId("logout").onclick = () => {
    signedOut();
    window.location.reload();
};
byId("refresh").onclick = refresh;
document.addEventListener("visibilitychange", () => {
    if (!document.hidden) refresh();
});
try { key = sessionStorage.getItem(keyName); } catch { key = ""; }
if (key) refresh();
