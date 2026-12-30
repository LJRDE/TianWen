// Node 冒烟测试：直接加载 wasm 桥接层，跑通「读蓝图 → 编成 → 部署 → 演习 → 战报」。
// 用法：node Game/WebGame/native/smoke_test.cjs
'use strict';

const fs = require('fs');
const path = require('path');
const assert = require('assert');
const { pathToFileURL } = require('url');

const wasmDir = path.resolve(__dirname, '..', 'wasm');
const wasmPath = path.join(wasmDir, 'rebuildbeta.wasm');
const loaderPath = path.resolve(__dirname, '..', 'js', 'wasm-loader.js');
const dataPath = path.resolve(__dirname, '..', '..', 'rebuildbeta_data.json');

async function main() {
  // 复用网页端同一份 wasm 加载器，确保测试覆盖真实运行路径
  const { loadWasmCore } = await import(pathToFileURL(loaderPath).href);
  const mod = await loadWasmCore(fs.readFileSync(wasmPath));
  const readJson = (ptr) => JSON.parse(mod.UTF8ToString(ptr));

  const loadData = (text) => {
    const bytes = mod.lengthBytesUTF8(text);
    const ptr = mod._malloc(bytes + 1);
    try {
      mod.stringToUTF8(text, ptr, bytes + 1);
      return mod._bb_load_data(ptr, bytes);
    } finally {
      mod._free(ptr);
    }
  };

  const dataText = fs.readFileSync(dataPath, 'utf8');
  assert.strictEqual(loadData(dataText), 1, '蓝图应能成功加载');

  const blueprints = readJson(mod._bb_blueprints());
  assert(blueprints.ships.length > 0, '应解析到舰船蓝图');
  assert(blueprints.fighters.length > 0, '应解析到战机蓝图');
  const allWeapons = [...blueprints.ships, ...blueprints.fighters].flatMap(s => s.weapons || []);
  assert(allWeapons.length > 0, '应解析到武器');
  assert(allWeapons.every(w => typeof w.hitRate === 'number'), '武器应导出基础命中率 hitRate');
  assert(allWeapons.every(w => Array.isArray(w.hitRateByShipType) && w.hitRateByShipType.length === 6),
    '武器应导出 6 项按舰级命中率 hitRateByShipType');
  console.log(`加载蓝图: ${blueprints.ships.length} 艘舰船, ${blueprints.fighters.length} 种战机`);

  let state = readJson(mod._bb_state());
  assert.strictEqual(state.loaded, true);
  assert.strictEqual(state.canStart, false, '空编成时不应允许开始');

  // 与网页端“示例编成”一致的选船思路：耐打的指挥母舰 + 2 艘高结构主力舰
  const sensible = blueprints.ships.filter(s => s.structure > 0 && s.structure <= 1000000 && (s.weapons || []).length > 0);
  const pool = sensible.length > 0 ? sensible : blueprints.ships;
  const durable = pool.slice().sort((a, b) => b.structure - a.structure);
  const commandShip = durable.find(s => s.hasCommand && s.hangarCapacity > 0) ||
                      durable.find(s => s.hasCommand) || blueprints.ships[0];
  const carrier = durable.find(s => s.hangarCapacity > 0) || null;
  const picks = [commandShip.index];
  for (const ship of durable) {
    if (picks.length >= 3) break;
    if (!picks.includes(ship.index) && ship.structure >= commandShip.structure * 0.4) {
      picks.push(ship.index);
    }
  }

  for (const side of [0, 1]) {
    mod._bb_add_ship(side, commandShip.index);
    mod._bb_add_ship(side, commandShip.index);
    for (const bp of picks.slice(1)) mod._bb_add_ship(side, bp);
  }
  mod._bb_set_formation(0, 1); // 矩形
  mod._bb_set_formation(1, 2); // 圆形
  mod._bb_set_initial_distance(14000);
  mod._bb_set_spacing(1000);

  if (carrier) {
    const fighter = blueprints.fighters.find(f => f.hangarCost <= carrier.hangarCapacity);
    if (fighter) {
      const ok0 = mod._bb_equip_fighter(0, carrier.index, 0, fighter.index);
      const ok1 = mod._bb_equip_fighter(1, carrier.index, 0, fighter.index);
      console.log(`装配战机 ${fighter.name}: 甲=${ok0 ? '成功' : '失败'} 乙=${ok1 ? '成功' : '失败'}`);
    }
  }

  state = readJson(mod._bb_state());
  assert.strictEqual(state.canStart, true, `编成应有效: message=${state.message}`);
  assert(state.preview[0].length > 0 && state.preview[1].length > 0, '预览应有双方舰船');
  const preview0 = state.preview[0];
  const moveOk = mod._bb_move_ship(0, preview0[0].id, preview0[1] ? preview0[1].x : preview0[0].x, preview0[1] ? preview0[1].y : preview0[0].y);
  console.log(`阵型预览: 甲 ${state.preview[0].length} 艘 / 乙 ${state.preview[1].length} 艘; ${state.summary}; 交换站位=${moveOk ? '成功' : '跳过'}`);

  assert.strictEqual(mod._bb_start(), 1, '应能开始演习');
  let snapshot = readJson(mod._bb_snapshot());
  assert.strictEqual(snapshot.phase, 1, '开始后应处于运行阶段');
  assert(snapshot.ships.length > 0, '开始后应有存活舰船');

  mod._bb_set_speed(4); // 16x
  let steps = 0;
  let sawMissiles = false;
  let sawIntercept = false;
  while (snapshot.phase === 1 && steps < 4000) {
    mod._bb_update(0.1);
    snapshot = readJson(mod._bb_snapshot());
    if (snapshot.missiles.length > 0) sawMissiles = true;
    if (snapshot.intercepts.length > 0) sawIntercept = true;
    ++steps;
  }
  assert(snapshot.phase === 3, `演习应在限定步数内结束（steps=${steps}, phase=${snapshot.phase}）`);
  console.log(`演习结束: ${snapshot.resultText} · 时间 ${snapshot.time.toFixed(1)}s · 步数 ${steps} · 导弹=${sawMissiles} 拦截=${sawIntercept}`);

  const report = readJson(mod._bb_report());
  assert(report.hasReport, '应生成战报');
  assert(report.eventLines.length > 0, '战报应包含事件明细');
  assert(report.ships.length >= state.totalCount[0] + state.totalCount[1], '战报舰船数应不少于双方参战舰船数');
  console.log(`战报: 攻击=${report.attack} 伤害=${report.damage} 未命中=${report.miss} 击毁=${report.destroy} 取消=${report.cancel} 事件=${report.eventLines.length}`);
  console.log(`        型号统计 ${report.models.length} 组, 舰船 ${report.ships.length} 艘`);

  // 重开与返回编成
  assert.strictEqual(mod._bb_restart(), 1, '应能重新开始');
  snapshot = readJson(mod._bb_snapshot());
  assert(snapshot.time === 0 && snapshot.phase === 1, '重开后时间应归零');
  mod._bb_return_to_setup();
  state = readJson(mod._bb_state());
  assert.strictEqual(state.phase, 0, '应返回编成阶段');
  assert.strictEqual(state.canStart, true, '返回编成后编成仍应有效');

  console.log('SMOKE TEST PASSED');
}

main().catch((err) => {
  console.error(err);
  process.exit(1);
});
