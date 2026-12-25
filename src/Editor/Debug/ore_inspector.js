// ore_inspector.js - development-only game inspection library for Open RPG Editor.
//
// DO NOT SHIP THIS FILE. It is never part of a project: the editor injects it
// into a running test play over the Chrome DevTools Protocol (NW.js started
// with --remote-debugging-port) and it disappears when the game closes. It is
// not an RPG Maker plugin and must not be added to js/plugins.js.
//
// Transport: the editor calls OREInspector.handle(method, params) through
// Runtime.evaluate and gets a JSON string back. Pushed events (switch and
// variable changes, scene/map/player changes) go through the CDP binding
// `__oreInspectorEmit`, which the editor registers before injecting this file.
//
// Requests:
//   hello                          -> protocol, installed, active topics, current state
//   state                          -> scene, map, player, party, gold, playtime
//   get   {path, depth, maxItems}  -> JSON-safe snapshot of a value
//   set   {path, value}            -> assigns a JSON value
//   call  {path, args, depth}      -> calls a method with JSON arguments
//   subscribe/unsubscribe {topics} -> "switches", "variables", "selfSwitches", "state"
//   dump  {depth, maxItems, maxNodes, includeDatabase, exclude}
//                                  -> every global the game defined, static state on
//                                     engine/plugin classes, and the current scene
//
// Paths are property chains from a global: `$gameVariables._data[5]`,
// `$gameParty.members()[0]._hp`, `$dataMap["events"]`. Calls take no arguments.
(function (root) {
  "use strict";

  const EMIT_BINDING = "__oreInspectorEmit";

  // Initialization messages; GameInspector forwards the page console, so these
  // show up in the editor (and in ore_inspect as "[game log] ...").
  function log(message) {
    try {
      console.log("[ore_inspector] " + message);
    } catch (e) {}
  }

  // Only the game's top-level page. DevTools injects into every new document,
  // including iframes (dump() creates one); those must stay inert.
  try {
    if (root.top && root.top !== root) {
      return;
    }
  } catch (e) {
    return; // Cross-origin parent: certainly not the game page
  }

  // Bump when this file changes, so a newer copy replaces an older one already
  // running in the page instead of deferring to it.
  const BUILD = "2026-12-05.3";

  if (root.OREInspector && root.OREInspector.protocol === 1) {
    if (root.OREInspector.build === BUILD) {
      // Already injected (e.g. the editor re-attached to the same page): just
      // tell the new session it's ready.
      try {
        console.log("[ore_inspector] already present in this page, re-announcing");
      } catch (e) {}
      root.OREInspector.announce();
      return;
    }
    try {
      console.log("[ore_inspector] replacing build " + (root.OREInspector.build || "(unknown)") + " with " + BUILD);
      root.OREInspector.uninstall();
    } catch (e) {}
  }

  // -------------------------------------------------------------------------
  // Paths and snapshots
  // -------------------------------------------------------------------------
  function parsePath(path) {
    const steps = [];
    const re = /\s*(?:\.?([A-Za-z_$][\w$]*)|\[\s*(\d+)\s*\]|\[\s*("(?:[^"\\]|\\.)*"|'(?:[^'\\]|\\.)*')\s*\]|(\(\s*\)))/y;
    const text = String(path).trim();
    let index = 0;
    while (index < text.length) {
      re.lastIndex = index;
      const m = re.exec(text);
      if (!m || m[0].length === 0) {
        throw new Error("Bad path near: " + text.slice(index));
      }
      if (m[1] !== undefined) {
        steps.push({ key: m[1] });
      } else if (m[2] !== undefined) {
        steps.push({ key: Number(m[2]) });
      } else if (m[3] !== undefined) {
        const quoted = m[3][0] === "'" ? '"' + m[3].slice(1, -1).replace(/"/g, '\\"') + '"' : m[3];
        steps.push({ key: JSON.parse(quoted) });
      } else {
        steps.push({ call: true });
      }
      index = re.lastIndex;
    }
    if (steps.length === 0 || steps[0].call || typeof steps[0].key !== "string") {
      throw new Error("Path must start with a global name");
    }
    return steps;
  }

  // Walks the path. With `untilLast`, stops at the object owning the last step.
  function resolve(path, untilLast) {
    const steps = parsePath(path);
    let owner = root;
    let value = root;
    const count = untilLast ? steps.length - 1 : steps.length;
    for (let i = 0; i < count; i++) {
      const step = steps[i];
      if (value === null || value === undefined) {
        throw new Error("Cannot read " + (step.call ? "()" : JSON.stringify(step.key)) + " of " + value + " in " + path);
      }
      if (step.call) {
        if (typeof value !== "function") {
          throw new Error("Not a function in " + path);
        }
        value = value.call(owner);
      } else {
        owner = value;
        value = value[step.key];
      }
    }
    return { value: value, owner: owner, last: steps[steps.length - 1] };
  }

  // JSON-safe copy: depth limit, cycle detection, class names, no functions.
  function snapshot(value, depth, maxItems) {
    const seen = new Set();
    const walk = function (v, d) {
      if (v === null || typeof v === "boolean" || typeof v === "string") {
        return v;
      }
      if (typeof v === "number") {
        return Number.isFinite(v) ? v : { __type: "number", value: String(v) };
      }
      if (v === undefined) {
        return { __type: "undefined" };
      }
      if (typeof v === "function") {
        return { __type: "function", name: v.name || "" };
      }
      if (typeof v === "bigint" || typeof v === "symbol") {
        return { __type: typeof v, value: String(v) };
      }
      if (seen.has(v)) {
        return { __type: "cycle" };
      }
      const className = v.constructor && v.constructor.name ? v.constructor.name : "Object";
      if (d <= 0) {
        return Array.isArray(v) ? { __type: "array", length: v.length } : { __type: "object", class: className };
      }
      // Sprites, bitmaps and DOM nodes are huge graphs of renderer/browser internals.
      if ((typeof PIXI !== "undefined" && PIXI.DisplayObject && v instanceof PIXI.DisplayObject) || (typeof Bitmap !== "undefined" && v instanceof Bitmap) ||
          (typeof Node !== "undefined" && v instanceof Node)) {
        return { __type: "object", class: className };
      }
      seen.add(v);
      let out;
      if (Array.isArray(v) || ArrayBuffer.isView(v)) {
        out = [];
        const n = Math.min(v.length, maxItems);
        for (let i = 0; i < n; i++) {
          out.push(walk(v[i], d - 1));
        }
        if (v.length > n) {
          out.push({ __type: "truncated", remaining: v.length - n });
        }
      } else {
        out = className !== "Object" ? { __class: className } : {};
        const keys = Object.keys(v);
        const n = Math.min(keys.length, maxItems);
        for (let i = 0; i < n; i++) {
          let child;
          try {
            child = v[keys[i]];
          } catch (e) {
            child = { __type: "error", message: String(e && e.message) };
          }
          if (typeof child !== "function") {
            out[keys[i]] = walk(child, d - 1);
          }
        }
        if (keys.length > n) {
          out.__truncated = keys.length - n;
        }
      }
      seen.delete(v);
      return out;
    };
    return walk(value, depth);
  }

  function defined(name) {
    return typeof root[name] !== "undefined" && root[name] !== null;
  }

  function sceneName() {
    const scene = defined("SceneManager") ? root.SceneManager._scene : null;
    return scene && scene.constructor ? scene.constructor.name : null;
  }

  function gameState() {
    const state = {
      engine: defined("Utils") ? root.Utils.RPGMAKER_NAME || null : null,
      version: defined("Utils") ? root.Utils.RPGMAKER_VERSION || null : null,
      title: defined("$dataSystem") ? root.$dataSystem.gameTitle : null,
      scene: sceneName(),
      frameCount: defined("Graphics") ? root.Graphics.frameCount : null,
    };
    if (defined("$gameMap")) {
      state.mapId = root.$gameMap.mapId();
    }
    if (defined("$gamePlayer")) {
      state.player = { x: root.$gamePlayer.x, y: root.$gamePlayer.y, direction: root.$gamePlayer.direction() };
    }
    if (defined("$gameParty")) {
      state.gold = root.$gameParty.gold();
      state.party = root.$gameParty.members().map(function (actor) {
        return { id: actor.actorId(), name: actor.name(), level: actor.level, hp: actor.hp, mp: actor.mp };
      });
    }
    if (defined("$gameSystem")) {
      state.playtime = root.$gameSystem.playtime();
    }
    return state;
  }

  // -------------------------------------------------------------------------
  // Events
  // -------------------------------------------------------------------------
  const topics = new Set();
  let warnedNoBinding = false;

  function emit(topic, event, params) {
    if (topic && !topics.has(topic)) {
      return;
    }
    const send = root[EMIT_BINDING];
    if (typeof send === "function") {
      send(JSON.stringify({ event: event, params: params }));
    } else if (!warnedNoBinding) {
      warnedNoBinding = true;
      log("binding " + EMIT_BINDING + " is missing; events (including \"ready\") can't reach the editor");
    }
  }

  // Wraps Class.prototype.setValue so changes are reported; runs once per class.
  function hookSetter(className, topic, event, makeParams) {
    const Class = root[className];
    if (typeof Class !== "function" || Class.prototype.setValue.__oreInspector) {
      return;
    }
    const original = Class.prototype.setValue;
    const hooked = function (key, value) {
      const before = this.value(key);
      const result = original.apply(this, arguments);
      const after = this.value(key);
      // Report through whichever copy of the library is current (a newer build
      // may have replaced the one that installed this hook).
      const current = root.OREInspector;
      if (before !== after && current && typeof current._notify === "function") {
        current._notify(topic, event, makeParams(key, after));
      }
      return result;
    };
    hooked.__oreInspector = true;
    Class.prototype.setValue = hooked;
  }

  let installed = false;
  let pollTimer = null;
  let lastSummary = "";

  // Installs hooks once the engine's classes exist. When injected into a fresh
  // page (before rpg_objects.js has run) this waits for the load event.
  function install() {
    if (installed) {
      return true;
    }
    if (typeof root.Game_Switches !== "function") {
      return false;
    }
    installed = true;
    log("installing hooks (" + (defined("Utils") ? root.Utils.RPGMAKER_NAME + " " + root.Utils.RPGMAKER_VERSION : "unknown engine") + ", scene " + sceneName() + ")");
    hookSetter("Game_Switches", "switches", "switch", function (id, value) {
      return { id: id, value: value };
    });
    hookSetter("Game_Variables", "variables", "variable", function (id, value) {
      return { id: id, value: snapshot(value, 2, 100) };
    });
    hookSetter("Game_SelfSwitches", "selfSwitches", "selfSwitch", function (key, value) {
      return { key: key, value: value };
    });
    // Scene, map and player change through too many paths to hook; poll them.
    pollTimer = setInterval(function () {
      if (!topics.has("state")) {
        return;
      }
      const summary = { scene: sceneName() };
      if (defined("$gameMap")) {
        summary.mapId = root.$gameMap.mapId();
      }
      if (defined("$gamePlayer")) {
        summary.player = { x: root.$gamePlayer.x, y: root.$gamePlayer.y, direction: root.$gamePlayer.direction() };
      }
      const text = JSON.stringify(summary);
      if (text !== lastSummary) {
        lastSummary = text;
        emit("state", "state", summary);
      }
    }, 100);
    // Tell the editor this page is ready (also fires again after a reload).
    emit(null, "ready", hello());
    log("ready");
    return true;
  }

  function hello() {
    return { protocol: 1, library: "ore_inspector.js", installed: installed, topics: Array.from(topics), url: root.location ? String(root.location.href) : null, state: gameState() };
  }


  // -------------------------------------------------------------------------
  // Full dump of the live game state
  // -------------------------------------------------------------------------
  // Globals that belong to the browser, NW.js/Node or this library, not the game.
  // Third-party libraries RPG Maker ships; their internals aren't game state.
  const LIBRARY_GLOBALS = ["PIXI", "LZString", "FPSMeter", "makeVideoPlayableInline", "Mojo"];
  const HOST_GLOBALS = new Set(["require", "process", "global", "Buffer", "nw", "module", "exports", "__filename", "__dirname",
    "setImmediate", "clearImmediate", "OREInspector", EMIT_BINDING, "chrome", "webkitStorageInfo"]);

  // Names the page defined: everything on window that a blank document doesn't have.
  function pageGlobalNames() {
    let builtins = null;
    try {
      const frame = root.document.createElement("iframe");
      frame.style.display = "none";
      root.document.documentElement.appendChild(frame);
      builtins = new Set(Object.getOwnPropertyNames(frame.contentWindow));
      frame.remove();
    } catch (e) {
      builtins = new Set();
    }
    return Object.getOwnPropertyNames(root).filter(function (name) {
      return !builtins.has(name) && !HOST_GLOBALS.has(name) && !/^webkit|^on[a-z]/.test(name);
    }).sort();
  }

  function isOpaque(v) {
    return (typeof PIXI !== "undefined" && PIXI.DisplayObject && v instanceof PIXI.DisplayObject) || (typeof Bitmap !== "undefined" && v instanceof Bitmap) ||
      (typeof Node !== "undefined" && v instanceof Node) || (typeof Window !== "undefined" && v instanceof Window) ||
      (typeof HTMLMediaElement !== "undefined" && v instanceof HTMLMediaElement) || (typeof WebGLRenderingContext !== "undefined" && v instanceof WebGLRenderingContext) ||
      (typeof CanvasRenderingContext2D !== "undefined" && v instanceof CanvasRenderingContext2D) || (typeof AudioNode !== "undefined" && v instanceof AudioNode) ||
      (typeof AudioContext !== "undefined" && v instanceof AudioContext) || (typeof XMLHttpRequest !== "undefined" && v instanceof XMLHttpRequest);
  }

  // Like snapshot(), but an object reached a second time is written as
  // {"__ref": "<path of the first occurrence>"} instead of being copied again,
  // and renderer/browser objects are summarized.
  function dumpValue(value, path, depth, ctx) {
    const v = value;
    if (v === null || typeof v === "boolean" || typeof v === "string") {
      return v;
    }
    if (typeof v === "number") {
      return Number.isFinite(v) ? v : { __type: "number", value: String(v) };
    }
    if (v === undefined) {
      return { __type: "undefined" };
    }
    if (typeof v === "bigint" || typeof v === "symbol") {
      return { __type: typeof v, value: String(v) };
    }
    if (typeof v === "function") {
      return { __type: "function", name: v.name || "" };
    }
    const className = v.constructor && v.constructor.name ? v.constructor.name : "Object";
    if (ctx.seen.has(v)) {
      return { __ref: ctx.seen.get(v) };
    }
    if (isOpaque(v)) {
      return { __type: "object", class: className, opaque: true };
    }
    if (depth <= 0) {
      ctx.truncated++;
      return Array.isArray(v) ? { __type: "array", length: v.length, truncated: true } : { __type: "object", class: className, truncated: true };
    }
    if (++ctx.nodes > ctx.maxNodes) {
      ctx.truncated++;
      return { __type: "object", class: className, truncated: "node limit" };
    }
    ctx.seen.set(v, path);
    if (Array.isArray(v) || ArrayBuffer.isView(v)) {
      const out = [];
      const n = Math.min(v.length, ctx.maxItems);
      for (let i = 0; i < n; i++) {
        out.push(dumpValue(v[i], path + "[" + i + "]", depth - 1, ctx));
      }
      if (v.length > n) {
        out.push({ __type: "truncated", remaining: v.length - n });
        ctx.truncated++;
      }
      return out;
    }
    if (v instanceof Map || v instanceof Set) {
      const entries = [];
      let i = 0;
      v.forEach(function (val, key) {
        if (i < ctx.maxItems) {
          entries.push(v instanceof Map ? [dumpValue(key, path + ".<key " + i + ">", depth - 1, ctx), dumpValue(val, path + ".get(" + i + ")", depth - 1, ctx)]
                                        : dumpValue(val, path + ".<item " + i + ">", depth - 1, ctx));
        }
        i++;
      });
      return { __class: className, entries: entries, size: v.size };
    }
    const out = className !== "Object" ? { __class: className } : {};
    const keys = Object.keys(v);
    const n = Math.min(keys.length, ctx.maxItems);
    for (let i = 0; i < n; i++) {
      const key = keys[i];
      let child;
      try {
        child = v[key];
      } catch (e) {
        out[key] = { __type: "error", message: String(e && e.message) };
        continue;
      }
      if (typeof child !== "function") {
        out[key] = dumpValue(child, path + (/^[A-Za-z_$][\w$]*$/.test(key) ? "." + key : "[" + JSON.stringify(key) + "]"), depth - 1, ctx);
      }
    }
    if (keys.length > n) {
      out.__truncated = keys.length - n;
      ctx.truncated++;
    }
    return out;
  }

  // Own data of a display object (e.g. the current scene) without its renderer internals.
  function dumpOwnFields(obj, path, depth, ctx) {
    if (!obj) {
      return null;
    }
    const out = { __class: obj.constructor && obj.constructor.name };
    Object.keys(obj).forEach(function (key) {
      // PIXI's own bookkeeping starts with "_" too, but lives on these known keys.
      if (/^(children|parent|transform|worldTransform|localTransform|_bounds|_localBounds|_boundsRect|_localBoundsRect|_mask|_filters|filterArea|_events|_eventsCount|vertexData|_texture|_textureID|_transformID|_transformTrimmedID)$/.test(key)) {
        return;
      }
      let child;
      try {
        child = obj[key];
      } catch (e) {
        return;
      }
      if (typeof child !== "function") {
        out[key] = dumpValue(child, path + "." + key, depth - 1, ctx);
      }
    });
    return out;
  }

  function dump(params) {
    const started = Date.now();
    const includeDatabase = params.includeDatabase === true;
    const ctx = {
      seen: new Map(),
      maxItems: Math.max(1, Number(params.maxItems || 100000)),
      maxNodes: Math.max(1000, Number(params.maxNodes || 5000000)),
      nodes: 0,
      truncated: 0,
    };
    const depth = Math.max(1, Math.min(Number(params.depth || 64), 1000));
    const exclude = new Set(Array.isArray(params.exclude) ? params.exclude.map(String) : LIBRARY_GLOBALS);
    const names = pageGlobalNames().filter(function (name) {
      return !exclude.has(name);
    });
    const values = {};
    const statics = {};
    const skipped = [];

    // The current scene first, so references into it point at "scene".
    const scene = defined("SceneManager") ? root.SceneManager._scene : null;
    const sceneDump = dumpOwnFields(scene, "scene", depth, ctx);

    names.forEach(function (name) {
      let v;
      try {
        v = root[name];
      } catch (e) {
        return;
      }
      if (!includeDatabase && (/^\$data/.test(name) || name === "$plugins")) {
        skipped.push(name);
        return;
      }
      if (typeof v === "function") {
        // Static state on engine/plugin classes (SceneManager._scene, BattleManager._phase, ...).
        const own = Object.keys(v).filter(function (key) {
          return key !== "prototype" && typeof v[key] !== "function";
        });
        if (own.length > 0) {
          const s = {};
          own.forEach(function (key) {
            s[key] = dumpValue(v[key], name + "." + key, depth - 1, ctx);
          });
          statics[name] = s;
        }
        return;
      }
      values[name] = dumpValue(v, name, depth, ctx);
    });

    return {
      meta: {
        engine: defined("Utils") ? root.Utils.RPGMAKER_NAME || null : null,
        version: defined("Utils") ? root.Utils.RPGMAKER_VERSION || null : null,
        title: defined("$dataSystem") ? root.$dataSystem.gameTitle : null,
        scene: sceneName(),
        frameCount: defined("Graphics") ? root.Graphics.frameCount : null,
        time: new Date().toISOString(),
        url: root.location ? String(root.location.href) : null,
        depth: depth,
        objects: ctx.nodes,
        truncated: ctx.truncated,
        databaseIncluded: includeDatabase,
        skipped: skipped,
        milliseconds: Date.now() - started,
      },
      scene: sceneDump,
      globals: values,
      statics: statics,
    };
  }

  // -------------------------------------------------------------------------
  // Requests
  // -------------------------------------------------------------------------
  const methods = {
    hello: hello,
    state: gameState,
    get: function (params) {
      const depth = Math.max(0, Math.min(Number(params.depth === undefined ? 2 : params.depth), 16));
      const maxItems = Math.max(1, Math.min(Number(params.maxItems || 1000), 100000));
      return snapshot(resolve(params.path).value, depth, maxItems);
    },
    set: function (params) {
      const target = resolve(params.path, true);
      if (target.last.call || target.value === null || (typeof target.value !== "object" && typeof target.value !== "function")) {
        throw new Error("Cannot assign to " + params.path);
      }
      target.value[target.last.key] = params.value;
      return true;
    },
    call: function (params) {
      const target = resolve(params.path, true);
      const fn = target.value === null || target.value === undefined ? undefined : target.value[target.last.key];
      if (typeof fn !== "function") {
        throw new Error(params.path + " is not a function");
      }
      return snapshot(fn.apply(target.value, params.args || []), Number(params.depth === undefined ? 1 : params.depth), 1000);
    },
    // Everything the running game holds: see dump() above.
    dump: dump,
    subscribe: function (params) {
      (params.topics || []).forEach(function (topic) {
        topics.add(String(topic));
      });
      return Array.from(topics);
    },
    unsubscribe: function (params) {
      (params.topics || []).forEach(function (topic) {
        topics.delete(String(topic));
      });
      return Array.from(topics);
    },
  };

  // Entry point used by the editor. Always returns a JSON string, never throws.
  function handle(method, params) {
    try {
      if (!Object.prototype.hasOwnProperty.call(methods, method)) {
        throw new Error("Unknown method: " + method);
      }
      install();
      const result = methods[method](params || {});
      return JSON.stringify({ result: result === undefined ? null : result });
    } catch (e) {
      return JSON.stringify({ error: { message: String((e && e.message) || e) } });
    }
  }

  root.OREInspector = {
    protocol: 1,
    build: BUILD,
    handle: handle,
    // Called by the setValue hooks.
    _notify: function (topic, event, params) {
      if (topics.has(topic)) {
        emit(topic, event, params);
      }
    },
    methods: methods, // Extension point: add methods for project-specific tooling
    emit: function (event, params) {
      emit(null, event, params);
    },
    snapshot: snapshot,
    // Re-sends "ready" once hooks are installed (used when re-injected).
    announce: function () {
      if (installed) {
        emit(null, "ready", hello());
      } else {
        install();
      }
    },
    uninstall: function () {
      if (pollTimer) {
        clearInterval(pollTimer);
      }
      topics.clear();
    },
  };

  // Startup. The engine's classes may not exist yet: either this runs at the
  // start of a new document (before rpg_objects.js / rmmz_objects.js), or the
  // game defines them late or under other names. Retry until they appear, and
  // announce "ready" as soon as the page has loaded either way, so the editor
  // can still make requests (state/get/call work without the hooks).
  log("injected into " + (root.location ? root.location.href : "(no location)") + ", document " + (root.document ? root.document.readyState : "n/a"));
  let readyWithoutHooks = false;
  function announceWithoutHooks() {
    if (installed || readyWithoutHooks) {
      return;
    }
    readyWithoutHooks = true;
    log("page loaded but Game_Switches isn't defined yet; ready without change events, still waiting for the engine");
    emit(null, "ready", hello());
  }
  function tryInstall() {
    try {
      return install();
    } catch (e) {
      log("install failed: " + ((e && e.stack) || e));
      return false;
    }
  }
  if (!tryInstall()) {
    log("waiting for the engine (Game_Switches not defined yet)");
    const retry = setInterval(function () {
      if (tryInstall()) {
        clearInterval(retry);
      }
    }, 250);
    if (root.document && root.document.readyState === "complete") {
      announceWithoutHooks();
    } else if (typeof root.addEventListener === "function") {
      root.addEventListener("load", function () {
        if (!tryInstall()) {
          announceWithoutHooks();
        }
      });
    }
  }
})(typeof window !== "undefined" ? window : globalThis);
