// 模拟线程（模块 Worker）：加载 wasm32 战斗核心，执行指令并返回 JSON 快照。

import { loadWasmCore } from './wasm-loader.js';

let core = null;
let ready = false;

async function initModule() {
  if (ready) return;
  core = await loadWasmCore(new URL('../wasm/rebuildbeta.wasm', import.meta.url));
  ready = true;
}

function readJson(ptr) {
  return JSON.parse(core.UTF8ToString(ptr));
}

function getState() {
  return readJson(core._bb_state());
}

function getSnapshot() {
  return readJson(core._bb_snapshot());
}

function getReport() {
  return readJson(core._bb_report());
}

function loadData(text) {
  const byteLength = core.lengthBytesUTF8(text);
  const ptr = core._malloc(byteLength + 1);
  try {
    core.stringToUTF8(text, ptr, byteLength + 1);
    const ok = core._bb_load_data(ptr, byteLength);
    if (!ok) {
      return {
        loaded: false,
        error: '蓝图解析失败：没有找到可用的舰船数据',
        blueprints: { ships: [], fighters: [] },
        state: getState(),
      };
    }
    return {
      loaded: true,
      error: '',
      blueprints: readJson(core._bb_blueprints()),
      state: getState(),
      actionMessage: '',
    };
  } finally {
    core._free(ptr);
  }
}

function handle(cmd, args) {
  switch (cmd) {
    case 'loadData':
      return loadData(args[0]);

    case 'state':
      return { state: getState() };

    // ---------- 编成 ----------
    case 'addShip':
      core._bb_add_ship(args[0] | 0, args[1] | 0);
      return { state: getState() };
    case 'removeShip':
      core._bb_remove_ship(args[0] | 0, args[1] | 0);
      return { state: getState() };
    case 'removeLast':
      core._bb_remove_last(args[0] | 0);
      return { state: getState() };
    case 'clearSide':
      core._bb_clear_side(args[0] | 0);
      return { state: getState() };
    case 'clearLineup':
      core._bb_clear_lineup();
      return { state: getState() };
    case 'setFormation':
      core._bb_set_formation(args[0] | 0, args[1] | 0);
      return { state: getState() };
    case 'setInitialDistance':
      core._bb_set_initial_distance(Number(args[0]));
      return { state: getState() };
    case 'setSpacing':
      core._bb_set_spacing(Number(args[0]));
      return { state: getState() };
    case 'stepInitialDistance':
      core._bb_step_initial_distance(args[0] | 0);
      return { state: getState() };
    case 'stepSpacing':
      core._bb_step_spacing(args[0] | 0);
      return { state: getState() };
    case 'moveShip': {
      const moved = core._bb_move_ship(args[0] | 0, args[1] | 0, Number(args[2]), Number(args[3]));
      return { moved: !!moved, state: getState() };
    }
    case 'equipFighter': {
      const ok = core._bb_equip_fighter(args[0] | 0, args[1] | 0, args[2] | 0, args[3] | 0);
      return {
        ok: !!ok,
        message: core.UTF8ToString(core._bb_action_message()),
        state: getState(),
      };
    }
    case 'unequipFighter': {
      const ok = core._bb_unequip_last_fighter(args[0] | 0, args[1] | 0, args[2] | 0);
      return {
        ok: !!ok,
        message: core.UTF8ToString(core._bb_action_message()),
        state: getState(),
      };
    }

    // ---------- 演习控制 ----------
    case 'start': {
      const ok = core._bb_start();
      return { ok: !!ok, state: getState(), snapshot: ok ? getSnapshot() : null };
    }
    case 'restart': {
      const ok = core._bb_restart();
      return { ok: !!ok, state: getState(), snapshot: ok ? getSnapshot() : null };
    }
    case 'returnToSetup':
      core._bb_return_to_setup();
      return { state: getState() };
    case 'togglePause':
      core._bb_toggle_pause();
      return { state: getState(), snapshot: getSnapshot() };
    case 'setSpeed':
      core._bb_set_speed(args[0] | 0);
      return { snapshot: getSnapshot() };
    case 'update':
      core._bb_update(Number(args[0]));
      return { snapshot: getSnapshot() };
    case 'snapshot':
      return { snapshot: getSnapshot() };
    case 'report':
      return { report: getReport() };

    default:
      throw new Error('未知指令: ' + cmd);
  }
}

self.onmessage = async (event) => {
  const { id, cmd, args } = event.data || {};
  try {
    if (cmd === 'init') {
      await initModule();
      self.postMessage({ id, ok: true });
      return;
    }
    if (!ready) {
      throw new Error('WebAssembly 模块尚未初始化');
    }
    const result = handle(cmd, args || []);
    self.postMessage({ id, ok: true, ...result });
  } catch (err) {
    self.postMessage({
      id,
      ok: false,
      error: (err && (err.stack || err.message)) || String(err),
    });
  }
};
