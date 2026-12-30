// 天问 · 舰队演习（网页版）主控脚本：
// 与 Worker 中的 C++(wasm) 会话通信，负责编成界面、演习控制、Canvas 渲染调度与战报切换。

import { SceneRenderer } from './renderer.js';
import { renderReport } from './report.js';
import {
  escapeHtml, fmtNum, SIDE_NAMES, FORMATION_NAMES, PHASE_NAMES, formationLabel, clamp,
} from './format.js';

const $ = (id) => document.getElementById(id);

const SPEEDS = [1, 2, 4, 8, 16];
const FEED_CLASS = ['e-damage', 'e-miss', 'e-attack', 'e-attack', 'e-destroy', 'e-cancel'];
// 与 C++ ShipType 1~6 及武器 hitRateByShipType 的 6 项索引一一对应
const SHIP_CLASS_NAMES = ['驱逐舰', '护卫舰', '巡洋舰', '航空母舰', '战列巡洋舰', '战列舰'];

const app = {
  worker: null,
  rpcSeq: 0,
  pending: new Map(),
  blueprints: { ships: [], fighters: [] },
  shipsByIndex: new Map(),
  fightersByIndex: new Map(),
  state: null,
  snapshot: null,
  view: 'setup',
  reportReturnView: 'battle',
  resumeAfterReport: false,
  loadoutSide: 0,
  selectedMother: null,
  loadoutNotice: null,
  search: '',
  showMissiles: true,
  showIntercept: true,
  drag: null,
  pan: null,
  setupRenderer: null,
  battleRenderer: null,
  rafId: 0,
  lastTs: 0,
  pendingUpdate: false,
  epoch: 0,
  lastHudTs: 0,
  lastHudPhase: -1,
  dataLabel: '',
};

// ============================================================================
// Worker RPC
// ============================================================================

function initWorker() {
  app.worker = new Worker(new URL('./worker.js', import.meta.url), { type: 'module' });
  app.worker.onmessage = (event) => {
    const data = event.data || {};
    const entry = app.pending.get(data.id);
    if (!entry) return;
    app.pending.delete(data.id);
    if (data.ok) entry.resolve(data);
    else entry.reject(new Error(data.error || 'Worker 执行失败'));
  };
  app.worker.onerror = (event) => {
    const err = new Error(event.message || 'Worker 脚本加载失败');
    for (const entry of app.pending.values()) entry.reject(err);
    app.pending.clear();
  };
}

function rpc(cmd, ...args) {
  return new Promise((resolve, reject) => {
    const id = ++app.rpcSeq;
    app.pending.set(id, { resolve, reject });
    app.worker.postMessage({ id, cmd, args });
  });
}

function reportError(err) {
  console.error(err);
  setStatus('操作失败：' + ((err && err.message) || err), 'error');
}

function doAction(fn) {
  Promise.resolve().then(fn).catch(reportError);
}

// ============================================================================
// 基础 UI
// ============================================================================

function setStatus(text, cls = '') {
  const el = $('data-status');
  el.textContent = text;
  el.className = 'data-status' + (cls ? ' ' + cls : '');
  el.title = text;
}

function setView(name) {
  app.view = name;
  for (const v of ['setup', 'battle', 'report']) {
    $('view-' + v).classList.toggle('hidden', v !== name);
  }
  if (name !== 'battle' && app.rafId) {
    cancelAnimationFrame(app.rafId);
    app.rafId = 0;
  }
}

// ============================================================================
// 数据加载
// ============================================================================

async function loadDataText(text, label) {
  const res = await rpc('loadData', text);
  if (!res.loaded) {
    setStatus(res.error || '蓝图解析失败', 'error');
    return false;
  }
  app.blueprints = res.blueprints || { ships: [], fighters: [] };
  app.shipsByIndex = new Map(app.blueprints.ships.map(s => [s.index, s]));
  app.fightersByIndex = new Map(app.blueprints.fighters.map(f => [f.index, f]));
  app.state = res.state;
  app.dataLabel = label;
  app.selectedMother = null;
  app.loadoutNotice = null;
  app.loadoutSide = 0;
  app.search = '';
  $('blueprint-search').value = '';
  setStatus(`已加载蓝图：${app.blueprints.ships.length} 艘舰船 · ${app.blueprints.fighters.length} 种战机（${label}）`, 'ok');
  app.epoch++;
  app.pendingUpdate = false;
  setView('setup');
  refreshSetup(res, true);
  return true;
}

async function tryFetchData() {
  const urls = ['../rebuildbeta_data.json', './rebuildbeta_data.json'];
  for (const url of urls) {
    try {
      const resp = await fetch(url, { cache: 'no-store' });
      if (!resp.ok) continue;
      const text = await resp.text();
      if (text && text.trim().startsWith('{')) {
        if (await loadDataText(text, url)) return true;
      }
    } catch (err) {
      // 尝试下一个候选路径
    }
  }
  setStatus('未能自动读取 ../rebuildbeta_data.json（直接双击打开时浏览器会拦截 fetch），请点击右上角「打开本地 JSON」选择 Game/rebuildbeta_data.json', 'error');
  renderBlueprintList();
  return false;
}

// ============================================================================
// 编成界面
// ============================================================================

function shipName(bp) {
  const ship = app.shipsByIndex.get(bp);
  return ship ? ship.name : `#${bp}`;
}

function fighterName(bp) {
  const fighter = app.fightersByIndex.get(bp);
  return fighter ? fighter.name : `#${bp}`;
}

function findMother(side, bp, copy) {
  const loadouts = (app.state && app.state.loadouts && app.state.loadouts[side]) || [];
  return loadouts.find(slot => slot.bp === bp && slot.copy === copy) || null;
}

function getSelectedMother() {
  const m = app.selectedMother;
  if (!m || m.side !== app.loadoutSide) return null;
  const slot = findMother(m.side, m.bp, m.copy);
  if (!slot || slot.capacity <= 0) return null;
  return slot;
}

function sanitizeMother() {
  if (!app.selectedMother) return;
  const m = app.selectedMother;
  const slot = findMother(m.side, m.bp, m.copy);
  if (!slot || slot.capacity <= 0) app.selectedMother = null;
}

function refreshSetup(res, resetCamera = true) {
  if (res && res.state) app.state = res.state;
  sanitizeMother();
  if (resetCamera && app.setupRenderer) app.setupRenderer.camera.resetAutoFit();
  renderAllSetup();
}

function renderAllSetup() {
  renderBlueprintList();
  renderSetupPanels();
  renderLoadoutPanel();
  renderSetupCanvas();
}

function weaponHitRateParts(w) {
  const base = w.hitRate === undefined || w.hitRate === null ? 1 : Number(w.hitRate);
  const rates = Array.isArray(w.hitRateByShipType) ? w.hitRateByShipType : [];
  const overrides = [];
  rates.forEach((v, i) => {
    if (v === null || v === undefined || !Number.isFinite(Number(v))) return;
    const label = SHIP_CLASS_NAMES[i] || `舰级${i}`;
    overrides.push(`${label} ${fmtNum(v, 2)}`);
  });
  return { base, overrides };
}
function weaponLabel(w, withAntiAir = true) {
  const { base, overrides } = weaponHitRateParts(w);
  const rateText = `命中 ${fmtNum(base, 2)}${overrides.length ? ` *` : ''}`;
  const label = `${escapeHtml(w.name)}×${w.count}（${escapeHtml(w.ammoTypeLabel)}${withAntiAir && w.antiAir ? '·防空' : ''}·${rateText}）`;
  if (!overrides.length) return label;
  return `<span title="按舰级命中：${escapeHtml(overrides.join(' / '))}">${label}</span>`;
}

function renderBlueprintList() {
  const list = $('blueprint-list');
  const ships = app.blueprints.ships || [];
  $('blueprint-count').textContent = `共 ${ships.length} 艘 · 战机 ${(app.blueprints.fighters || []).length} 种`;
  if (ships.length === 0) {
    list.innerHTML = '<div class="lineup-empty">尚无蓝图数据：请确认 Game/rebuildbeta_data.json 存在并已通过 HTTP 访问，或点击右上角「打开本地 JSON」。</div>';
    return;
  }
  const q = app.search.trim().toLowerCase();
  const filtered = ships.filter(s => !q ||
    s.name.toLowerCase().includes(q) ||
    s.typeLabel.toLowerCase().includes(q));
  if (filtered.length === 0) {
    list.innerHTML = '<div class="lineup-empty">没有匹配的舰船</div>';
    return;
  }
  list.innerHTML = filtered.map(s => {
    const meta = [`结构 ${fmtNum(s.structure, 0)}`, `指挥值 ${s.commandValue}`];
    if (s.hasCommand) meta.push('指挥舰');
    if (s.hangarCapacity > 0) meta.push(`机库 ${s.hangarCapacity}`);
    const weapons = s.weapons.length
      ? s.weapons.map(w => weaponLabel(w)).join(' · ')
      : '无武器';
    return `<div class="bp-card ${s.hasCommand ? 'cmd' : ''}" data-bp="${s.index}">
      <div class="bp-top">
        <span class="bp-name" title="${escapeHtml(s.name)}">${escapeHtml(s.name)}</span>
        <span class="bp-type">${escapeHtml(s.typeLabel)}</span>
      </div>
      <div class="bp-meta">${meta.join(' · ')}</div>
      <div class="bp-weapons">${weapons}</div>
      <div class="bp-actions">
        <button type="button" class="btn side-a" data-add-side="0" data-bp="${s.index}">加入甲方 +</button>
        <button type="button" class="btn side-b" data-add-side="1" data-bp="${s.index}">加入乙方 +</button>
      </div>
    </div>`;
  }).join('');
}

function updateSetupBanner() {
  const el = $('setup-message');
  const st = app.state;
  const text = st ? (st.message || '') : '';
  if (!text) {
    el.className = 'stage-banner';
    el.textContent = '';
    return;
  }
  let cls = '';
  const hasBoth = st.totalCount && st.totalCount[0] > 0 && st.totalCount[1] > 0;
  if (!st.previewValid && hasBoth) cls = 'error';
  else if (text.startsWith('阵型校验警告')) cls = 'warn';
  el.className = `stage-banner show ${cls}`;
  el.textContent = text;
}

function renderSetupPanels() {
  const st = app.state;
  const has = !!(st && st.loaded);
  $('btn-start').disabled = !(has && st.canStart);
  $('deploy-summary').textContent = has && st.summary ? st.summary : '尚未形成有效部署';
  $('setup-stage-tag').textContent = has
    ? `阵型预览 · 甲 ${formationLabel(st.formation[0])} / 乙 ${formationLabel(st.formation[1])}`
    : '阵型预览';
  updateSetupBanner();

  for (const side of [0, 1]) {
    const box = $(side === 0 ? 'lineup-a' : 'lineup-b');
    const countEl = $(side === 0 ? 'lineup-a-count' : 'lineup-b-count');
    const items = has ? (st.selections[side] || []) : [];
    countEl.textContent = has ? st.totalCount[side] : 0;
    if (items.length === 0) {
      box.innerHTML = '<div class="lineup-empty">尚未编入舰船</div>';
    } else {
      box.innerHTML = items.map(item => {
        const name = shipName(item.bp);
        return `<div class="lineup-item">
          <span class="li-name" title="${escapeHtml(name)}">${escapeHtml(name)}</span>
          <span class="li-count">×${item.count}</span>
          <button type="button" class="li-minus" data-remove-side="${side}" data-bp="${item.bp}" title="移除一艘">−</button>
        </div>`;
      }).join('');
    }
    const seg = $(side === 0 ? 'formation-a' : 'formation-b');
    const current = has ? st.formation[side] : 1;
    seg.innerHTML = FORMATION_NAMES.map((label, type) =>
      `<button type="button" data-form-side="${side}" data-form-type="${type}" class="${current === type ? 'active' : ''}">${label}</button>`
    ).join('');
  }

  $('distance-value').textContent = has ? `${fmtNum(st.initialDistance, 0)} km` : '—';
  $('spacing-value').textContent = has
    ? (st.spacingOverride > 0 ? `${fmtNum(st.spacingOverride, 0)} km` : '自动')
    : '—';
}

function renderLoadoutPanel() {
  const st = app.state;
  if (!st || !st.loaded) {
    $('loadout-ships').innerHTML = '<div class="loadout-empty">尚无编成</div>';
    $('loadout-selected').innerHTML = '';
    $('loadout-fighters').innerHTML = '';
    $('loadout-message').textContent = '';
    return;
  }
  const side = app.loadoutSide;
  document.querySelectorAll('#loadout-side button').forEach(btn => {
    btn.classList.toggle('active', Number(btn.dataset.side) === side);
  });

  const loadouts = (st.loadouts && st.loadouts[side]) || [];
  if (loadouts.length === 0) {
    $('loadout-ships').innerHTML = '<div class="loadout-empty">该方尚未编入舰船</div>';
  } else {
    $('loadout-ships').innerHTML = loadouts.map(slot => {
      const active = app.selectedMother &&
        app.selectedMother.side === side &&
        app.selectedMother.bp === slot.bp &&
        app.selectedMother.copy === slot.copy;
      const hasHangar = slot.capacity > 0;
      const capText = hasHangar ? `${slot.used} / ${slot.capacity}` : '无机库';
      const capCls = !hasHangar ? 'none' : (slot.used >= slot.capacity ? 'full' : '');
      return `<div class="loadout-ship${active ? ' active' : ''}${hasHangar ? '' : ' disabled'}"
                   data-loadout-bp="${slot.bp}" data-loadout-copy="${slot.copy}" data-side="${side}">
        <span class="ls-name" title="${escapeHtml(slot.name)}">${escapeHtml(slot.name)}</span>
        <span class="ls-cap ${capCls}">${capText}</span>
      </div>`;
    }).join('');
  }

  const mother = getSelectedMother();
  if (!mother) {
    $('loadout-selected').innerHTML = '<div class="loadout-empty">先在①中选择一艘带机库的母舰</div>';
  } else {
    const chips = mother.fighters.length
      ? mother.fighters.map(fb => `<span class="equipped-chip">${escapeHtml(fighterName(fb))}</span>`).join('')
      : '<span class="loadout-empty">尚未装配战机</span>';
    $('loadout-selected').innerHTML = `<div class="ls-title">${escapeHtml(mother.name)} · 已装配 ${mother.used} / ${mother.capacity}</div>
      <div class="equipped-list">${chips}</div>
      ${mother.fighters.length > 0 ? '<button type="button" class="btn small ghost" id="btn-unequip">卸下一组 −</button>' : ''}`;
  }

  const notice = app.loadoutNotice;
  const msgEl = $('loadout-message');
  msgEl.textContent = notice ? notice.text : '';
  msgEl.className = 'loadout-message' + (notice && notice.cls ? ' ' + notice.cls : '');

  const fighters = app.blueprints.fighters || [];
  if (fighters.length === 0) {
    $('loadout-fighters').innerHTML = '<div class="loadout-empty">蓝图数据中没有战机</div>';
  } else {
    $('loadout-fighters').innerHTML = fighters.map(f => {
      const meta = [
        `机库 ${f.hangarCost}`, `编组 ${f.groupCount}`, `弹药 ${f.ammoCount}`,
        `轮数 ${f.attackRounds}`, `速度 ${fmtNum(f.flightSpeed, 0)}`, `攻击距 ${fmtNum(f.attackRange, 0)}`,
      ];
      const weapons = f.weapons.length
        ? f.weapons.map(w => weaponLabel(w, false)).join(' · ')
        : '无武器';
      return `<div class="fighter-card">
        <div class="fc-top">
          <span class="fc-name">${escapeHtml(f.name)}</span>
          <span class="fc-type">${escapeHtml(f.typeLabel)}</span>
        </div>
        <div class="fc-meta">${meta.join(' · ')}<br>${weapons}</div>
        <div class="fc-actions">
          <button type="button" class="btn small" data-equip-bp="${f.index}" ${mother ? '' : 'disabled'}>装配到母舰 +</button>
        </div>
      </div>`;
    }).join('');
  }
}

function renderSetupCanvas() {
  if (app.view !== 'setup' || !app.state || !app.state.loaded || !app.setupRenderer) return;
  const stage = $('setup-stage');
  const w = stage.clientWidth;
  const h = stage.clientHeight;
  if (w < 2 || h < 2) return;
  app.setupRenderer.resize(w, h, window.devicePixelRatio || 1);
  app.setupRenderer.renderPreview(app.state, { drag: app.drag });
}

async function buildDemoLineup() {
  const ships = app.blueprints.ships || [];
  if (ships.length === 0) return;
  await rpc('clearLineup');
  await rpc('setSpacing', 3600);
  await rpc('setInitialDistance', 12000);
  // 优先选择结构值合理、有武器的舰船；排除数值异常的测试舰
  const sensible = ships.filter(s => s.structure > 0 && s.structure <= 1000000 && (s.weapons || []).length > 0);
  const pool = sensible.length > 0 ? sensible : ships;
  const durable = pool.slice().sort((a, b) => b.structure - a.structure);
  const cmd = durable.find(s => s.hasCommand && s.hangarCapacity > 0) ||
              durable.find(s => s.hasCommand) || ships[0];
  const carrier = durable.find(s => s.hangarCapacity > 0) || ships.find(s => s.hangarCapacity > 0) || null;
  const picks = [cmd.index];
  // 再挑 2 艘结构值较高的主力舰，保证演习有足够观赏性（导弹/等离子/拦截都会出现）
  for (const ship of durable) {
    if (picks.length >= 3) break;
    if (!picks.includes(ship.index) && ship.structure >= cmd.structure * 0.4) {
      picks.push(ship.index);
    }
  }
  if (picks.length < 3) {
    for (const ship of pool) {
      if (picks.length >= 3) break;
      if (!picks.includes(ship.index)) picks.push(ship.index);
    }
  }

  for (const side of [0, 1]) {
    await rpc('addShip', side, cmd.index);
    await rpc('addShip', side, cmd.index);
    for (const bp of picks.slice(1)) {
      await rpc('addShip', side, bp);
    }
  }
  if (carrier && (app.blueprints.fighters || []).length > 0) {
    const fighter = app.blueprints.fighters.find(f => f.hangarCost <= carrier.hangarCapacity);
    if (fighter) {
      await rpc('equipFighter', 0, carrier.index, 0, fighter.index);
      await rpc('equipFighter', 1, carrier.index, 0, fighter.index);
    }
  }
  const res = await rpc('state');
  app.selectedMother = null;
  app.loadoutNotice = null;
  refreshSetup(res, true);
}

async function startBattle() {
  if (!app.state || !app.state.canStart) return;
  const res = await rpc('start');
  app.state = res.state || app.state;
  if (!res.ok || !res.snapshot) {
    renderAllSetup();
    return;
  }
  enterBattle(res.snapshot);
}

// ============================================================================
// 演习视图
// ============================================================================

function enterBattle(snapshot) {
  app.epoch++;
  app.pendingUpdate = false;
  app.snapshot = snapshot;
  app.battleRenderer.camera.resetAutoFit();
  app.lastHudPhase = -1;
  app.lastHudTs = 0;
  setView('battle');
  updateBattleHud();
  renderBattleCanvas();
  startBattleLoop();
}

function startBattleLoop() {
  if (app.rafId) cancelAnimationFrame(app.rafId);
  app.rafId = 0;
  app.lastTs = 0;
  app.pendingUpdate = false;
  app.rafId = requestAnimationFrame(battleFrame);
}

function battleFrame(ts) {
  if (app.view !== 'battle') {
    app.rafId = 0;
    return;
  }
  app.rafId = requestAnimationFrame(battleFrame);
  const dt = app.lastTs ? Math.min(0.1, (ts - app.lastTs) / 1000) : 0;
  app.lastTs = ts;

  const snap = app.snapshot;
  if (snap && snap.phase === 1 && !app.pendingUpdate) {
    const epoch = app.epoch;
    app.pendingUpdate = true;
    rpc('update', dt).then(res => {
      if (epoch !== app.epoch) return;
      app.pendingUpdate = false;
      app.snapshot = res.snapshot;
      maybeUpdateBattleHud(false);
    }).catch(err => {
      if (epoch === app.epoch) app.pendingUpdate = false;
      reportError(err);
    });
  }
  renderBattleCanvas();
}

function maybeUpdateBattleHud(force) {
  const snap = app.snapshot;
  if (!snap) return;
  const now = performance.now();
  const phaseChanged = snap.phase !== app.lastHudPhase;
  if (force || phaseChanged || now - app.lastHudTs >= 120) {
    app.lastHudTs = now;
    app.lastHudPhase = snap.phase;
    updateBattleHud();
  }
}

function applySnapshot(snapshot, force = false) {
  app.snapshot = snapshot;
  maybeUpdateBattleHud(force);
  renderBattleCanvas();
}

function updateBattleHud() {
  const snap = app.snapshot;
  const st = app.state;
  if (!snap) return;
  $('battle-time').textContent = `T+${fmtNum(snap.time || 0, 1)}s`;
  $('battle-phase').textContent = snap.phase === 3 ? (snap.resultText || '已结束') : (PHASE_NAMES[snap.phase] || '');
  $('battle-speed').textContent = `${fmtNum(snap.speedFactor || 1, 0)}x`;

  const pauseBtn = $('btn-pause');
  pauseBtn.textContent = snap.phase === 1 ? '暂停' : (snap.phase === 2 ? '继续' : '演习结束');
  pauseBtn.disabled = snap.phase !== 1 && snap.phase !== 2;

  document.querySelectorAll('#speed-row button').forEach(btn => {
    btn.classList.toggle('active', Number(btn.dataset.speed) === snap.speedIndex);
  });
  $('toggle-missiles').classList.toggle('active', app.showMissiles);
  $('toggle-intercept').classList.toggle('active', app.showIntercept);

  const total = st && st.totalCount ? st.totalCount : [0, 0];
  const ships = snap.ships || [];
  const alive0 = ships.filter(s => s.side === 0).length;
  const alive1 = ships.filter(s => s.side === 1).length;

  const banner = $('result-banner');
  if (snap.phase === 3) {
    const title = snap.resultText || '演习结束';
    const titleEl = $('result-title');
    titleEl.textContent = title;
    let cls = 'result-title';
    if (title.includes('甲')) cls += ' win-a';
    else if (title.includes('乙')) cls += ' win-b';
    titleEl.className = cls;
    $('result-sub').textContent = `战斗时间 ${fmtNum(snap.time, 1)} s · 甲方存活 ${alive0}/${total[0]} · 乙方存活 ${alive1}/${total[1]}`;
    banner.classList.remove('hidden');
  } else {
    banner.classList.add('hidden');
  }

  let fleetHtml = '';
  for (const side of [0, 1]) {
    const list = ships.filter(s => s.side === side);
    fleetHtml += `<div class="fleet-block">
      <div class="fleet-head">
        <span class="fleet-name ${side === 0 ? 'a' : 'b'}">${SIDE_NAMES[side]}</span>
        <span class="fleet-stat">存活 ${list.length} / ${total[side] ?? '—'}</span>
      </div>`;
    if (list.length === 0) {
      fleetHtml += '<div class="loadout-empty">无存活舰船</div>';
    } else {
      fleetHtml += list.map(s => {
        const frac = s.maxHp > 0 ? clamp(s.hp / s.maxHp, 0, 1) : 0;
        const cls = frac <= 0.25 ? 'low' : (frac <= 0.55 ? 'warn' : '');
        return `<div class="ship-row" title="${escapeHtml(s.name)}">
          <span class="sr-name">${s.commandShip ? '★ ' : ''}${escapeHtml(s.name)}</span>
          <span class="sr-bar"><i class="${cls}" style="width:${(frac * 100).toFixed(1)}%"></i></span>
          <span class="sr-hp">${fmtNum(s.hp, 0)}</span>
        </div>`;
      }).join('');
    }
    fleetHtml += '</div>';
  }
  $('battle-fleets').innerHTML = fleetHtml;

  const feed = (snap.feed || []).slice().reverse();
  $('battle-feed').innerHTML = feed.length
    ? feed.map(ev => `<div class="feed-line ${FEED_CLASS[ev.type] || ''}">${escapeHtml(ev.text)}</div>`).join('')
    : '<div class="feed-empty">暂无事件</div>';
}

function renderBattleCanvas() {
  if (app.view !== 'battle' || !app.snapshot) return;
  const stage = $('battle-stage');
  const w = stage.clientWidth;
  const h = stage.clientHeight;
  if (w < 2 || h < 2) return;
  app.battleRenderer.resize(w, h, window.devicePixelRatio || 1);
  app.battleRenderer.renderBattle(app.snapshot, {
    showMissiles: app.showMissiles,
    showIntercept: app.showIntercept,
  });
}

async function togglePause() {
  const res = await rpc('togglePause');
  if (res.state) app.state = res.state;
  applySnapshot(res.snapshot, true);
}

async function setSpeed(index) {
  const res = await rpc('setSpeed', index);
  applySnapshot(res.snapshot, true);
}

function toggleMissiles() {
  app.showMissiles = !app.showMissiles;
  updateBattleHud();
  renderBattleCanvas();
}

function toggleIntercept() {
  app.showIntercept = !app.showIntercept;
  updateBattleHud();
  renderBattleCanvas();
}

async function restartBattle() {
  app.epoch++;
  app.pendingUpdate = false;
  const res = await rpc('restart');
  if (!res.ok || !res.snapshot) {
    if (res.state) refreshSetup(res, true);
    setStatus('无法重新开始：' + ((res.state && res.state.message) || '未知原因'), 'error');
    return;
  }
  app.state = res.state;
  app.battleRenderer.camera.resetAutoFit();
  app.snapshot = res.snapshot;
  app.lastHudPhase = -1;
  app.lastHudTs = 0;
  if (app.view !== 'battle') setView('battle');
  updateBattleHud();
  renderBattleCanvas();
  startBattleLoop();
}

async function returnToSetup() {
  app.epoch++;
  app.pendingUpdate = false;
  setView('setup');
  const res = await rpc('returnToSetup');
  app.snapshot = null;
  refreshSetup(res, true);
}

async function openReport() {
  if (!app.snapshot) {
    setStatus('尚未开始演习，暂无战报', 'error');
    return;
  }
  app.reportReturnView = 'battle';
  app.resumeAfterReport = false;
  app.epoch++;
  app.pendingUpdate = false;
  if (app.snapshot.phase === 1) {
    app.resumeAfterReport = true;
    const paused = await rpc('togglePause');
    if (paused.state) app.state = paused.state;
    app.snapshot = paused.snapshot;
  }
  const res = await rpc('report');
  if (!res.report || !res.report.hasReport) {
    setStatus('暂无战报数据', 'error');
    if (app.view === 'battle') startBattleLoop();
    return;
  }
  setView('report');
  renderReport(res.report, $('report-content'), $('report-sub'));
  $('report-content').scrollTop = 0;
}

async function closeReport() {
  if (app.reportReturnView === 'battle' && app.snapshot) {
    app.epoch++;
    app.pendingUpdate = false;
    setView('battle');
    if (app.resumeAfterReport && app.snapshot.phase === 2) {
      const res = await rpc('togglePause');
      app.resumeAfterReport = false;
      if (res.state) app.state = res.state;
      app.snapshot = res.snapshot;
    }
    app.lastHudPhase = -1;
    app.lastHudTs = 0;
    updateBattleHud();
    renderBattleCanvas();
    startBattleLoop();
  } else {
    setView('setup');
    const res = await rpc('state');
    refreshSetup(res, true);
  }
}

// ============================================================================
// Canvas 交互（平移、缩放、阵型拖拽）
// ============================================================================

function localPoint(canvas, event) {
  const rect = canvas.getBoundingClientRect();
  return { x: event.clientX - rect.left, y: event.clientY - rect.top };
}

function attachCanvasControls(canvas, renderer, handlers = {}) {
  canvas.addEventListener('pointerdown', (event) => {
    if (event.button !== 0) return;
    const p = localPoint(canvas, event);
    try { canvas.setPointerCapture(event.pointerId); } catch (err) { /* ignore */ }
    if (handlers.onDown && handlers.onDown(p, event)) {
      return;
    }
    app.pan = { canvas, pointerId: event.pointerId, lastX: p.x, lastY: p.y };
    canvas.classList.add('dragging');
  });

  canvas.addEventListener('pointermove', (event) => {
    const p = localPoint(canvas, event);
    if (app.pan && app.pan.canvas === canvas && app.pan.pointerId === event.pointerId) {
      const dx = p.x - app.pan.lastX;
      const dy = p.y - app.pan.lastY;
      app.pan.lastX = p.x;
      app.pan.lastY = p.y;
      renderer.camera.panByPixels(dx, dy);
      if (handlers.onRender) handlers.onRender();
      return;
    }
    if (handlers.onMove) handlers.onMove(p, event);
  });

  const endPointer = (event) => {
    if (app.pan && app.pan.canvas === canvas && app.pan.pointerId === event.pointerId) {
      app.pan = null;
      canvas.classList.remove('dragging');
      return;
    }
    if (handlers.onUp) handlers.onUp(localPoint(canvas, event), event);
  };
  canvas.addEventListener('pointerup', endPointer);
  canvas.addEventListener('pointercancel', endPointer);

  canvas.addEventListener('wheel', (event) => {
    event.preventDefault();
    const p = localPoint(canvas, event);
    const factor = event.deltaY <= 0 ? 1.12 : 1 / 1.12;
    renderer.camera.zoomAt(p.x, p.y, factor);
    if (handlers.onRender) handlers.onRender();
  }, { passive: false });

  canvas.addEventListener('pointerleave', () => {
    if (handlers.onLeave) handlers.onLeave();
  });
}

function setupResizeObservers() {
  if (typeof ResizeObserver !== 'undefined') {
    new ResizeObserver(() => renderSetupCanvas()).observe($('setup-stage'));
    new ResizeObserver(() => renderBattleCanvas()).observe($('battle-stage'));
  }
  window.addEventListener('resize', () => {
    renderSetupCanvas();
    renderBattleCanvas();
  });
}

// ============================================================================
// 事件绑定
// ============================================================================

function initSpeedButtons() {
  $('speed-row').innerHTML = SPEEDS.map((v, i) =>
    `<button type="button" data-speed="${i}" title="快捷键 ${i + 1}">${v}x</button>`
  ).join('');
  $('speed-row').addEventListener('click', (event) => {
    const btn = event.target.closest('[data-speed]');
    if (!btn) return;
    doAction(() => setSpeed(Number(btn.dataset.speed)));
  });
}

function bindSetupEvents() {
  // 蓝图列表：加入甲方 / 乙方
  $('blueprint-list').addEventListener('click', (event) => {
    const btn = event.target.closest('button[data-add-side]');
    if (!btn) return;
    doAction(async () => {
      const res = await rpc('addShip', Number(btn.dataset.addSide), Number(btn.dataset.bp));
      refreshSetup(res, true);
    });
  });

  $('blueprint-search').addEventListener('input', (event) => {
    app.search = event.target.value || '';
    renderBlueprintList();
  });

  // 右侧面板统一事件委托：编成移除 / 清空 / 阵型 / 战机装配
  document.querySelector('.right-scroll').addEventListener('click', (event) => {
    const sideTab = event.target.closest('#loadout-side button[data-side]');
    if (sideTab) {
      app.loadoutSide = Number(sideTab.dataset.side);
      app.selectedMother = null;
      app.loadoutNotice = null;
      renderLoadoutPanel();
      return;
    }

    const minus = event.target.closest('[data-remove-side]');
    if (minus) {
      doAction(async () => {
        const res = await rpc('removeShip', Number(minus.dataset.removeSide), Number(minus.dataset.bp));
        app.loadoutNotice = null;
        refreshSetup(res, true);
      });
      return;
    }

    const clearBtn = event.target.closest('[data-clear-side]');
    if (clearBtn) {
      doAction(async () => {
        const res = await rpc('clearSide', Number(clearBtn.dataset.clearSide));
        app.loadoutNotice = null;
        refreshSetup(res, true);
      });
      return;
    }

    const formBtn = event.target.closest('[data-form-side]');
    if (formBtn) {
      doAction(async () => {
        const res = await rpc('setFormation', Number(formBtn.dataset.formSide), Number(formBtn.dataset.formType));
        refreshSetup(res, true);
      });
      return;
    }

    const shipSlot = event.target.closest('.loadout-ship');
    if (shipSlot) {
      if (shipSlot.classList.contains('disabled')) {
        app.loadoutNotice = { text: '该舰没有机库，无法搭载战机', cls: 'error' };
        renderLoadoutPanel();
        return;
      }
      app.selectedMother = {
        side: app.loadoutSide,
        bp: Number(shipSlot.dataset.loadoutBp),
        copy: Number(shipSlot.dataset.loadoutCopy),
      };
      app.loadoutNotice = null;
      renderLoadoutPanel();
      return;
    }

    const equipBtn = event.target.closest('[data-equip-bp]');
    if (equipBtn) {
      const mother = getSelectedMother();
      if (!mother) return;
      const fighterBp = Number(equipBtn.dataset.equipBp);
      doAction(async () => {
        const res = await rpc('equipFighter', app.loadoutSide, mother.bp, mother.copy, fighterBp);
        app.state = res.state;
        app.loadoutNotice = res.ok
          ? { text: `已装配：${fighterName(fighterBp)}`, cls: 'ok' }
          : { text: res.message || '装配失败', cls: 'error' };
        renderAllSetup();
      });
      return;
    }

    const unequipBtn = event.target.closest('#btn-unequip');
    if (unequipBtn) {
      const mother = getSelectedMother();
      if (!mother) return;
      doAction(async () => {
        const res = await rpc('unequipFighter', app.loadoutSide, mother.bp, mother.copy);
        app.state = res.state;
        app.loadoutNotice = res.ok
          ? { text: '已卸下一组战机', cls: 'ok' }
          : { text: res.message || '卸下失败', cls: 'error' };
        renderAllSetup();
      });
    }
  });

  // 初始距离 / 共用间距步进
  document.querySelectorAll('[data-step]').forEach(btn => {
    btn.addEventListener('click', () => {
      const step = btn.dataset.step;
      const dir = Number(btn.dataset.dir);
      doAction(async () => {
        const res = step === 'distance'
          ? await rpc('stepInitialDistance', dir)
          : await rpc('stepSpacing', dir);
        refreshSetup(res, true);
      });
    });
  });

  $('btn-demo').addEventListener('click', () => doAction(buildDemoLineup));
  $('btn-clear').addEventListener('click', () => doAction(async () => {
    const res = await rpc('clearLineup');
    app.selectedMother = null;
    app.loadoutNotice = null;
    refreshSetup(res, true);
  }));
  $('btn-start').addEventListener('click', () => doAction(startBattle));

  // 顶栏数据按钮
  $('btn-reload-data').addEventListener('click', () => doAction(async () => {
    const ok = await tryFetchData();
    if (!ok && app.state) {
      setStatus('重新读取失败，仍使用之前已加载的蓝图数据', 'error');
    }
  }));
  $('file-data').addEventListener('change', (event) => {
    const file = event.target.files && event.target.files[0];
    if (!file) return;
    file.text().then(text => doAction(async () => {
      await loadDataText(text, `本地文件 ${file.name}`);
    })).catch(reportError);
    event.target.value = '';
  });

  // 演习界面按钮
  $('btn-pause').addEventListener('click', () => doAction(togglePause));
  $('btn-restart').addEventListener('click', () => doAction(restartBattle));
  $('btn-result-restart').addEventListener('click', () => doAction(restartBattle));
  $('btn-setup').addEventListener('click', () => doAction(returnToSetup));
  $('btn-result-setup').addEventListener('click', () => doAction(returnToSetup));
  $('btn-report').addEventListener('click', () => doAction(openReport));
  $('btn-result-report').addEventListener('click', () => doAction(openReport));
  $('toggle-missiles').addEventListener('click', toggleMissiles);
  $('toggle-intercept').addEventListener('click', toggleIntercept);

  // 战报返回
  $('btn-report-back').addEventListener('click', () => doAction(closeReport));
}

function bindKeyboard() {
  window.addEventListener('keydown', (event) => {
    const tag = (event.target && event.target.tagName || '').toLowerCase();
    if (tag === 'input' || tag === 'textarea' || tag === 'select') return;

    if (app.view === 'battle') {
      if (event.code === 'Space') {
        event.preventDefault();
        doAction(togglePause);
      } else if (event.key >= '1' && event.key <= '5') {
        doAction(() => setSpeed(Number(event.key) - 1));
      } else if (event.key === 'r' || event.key === 'R') {
        doAction(restartBattle);
      } else if (event.key === 'f' || event.key === 'F' || event.key === 'Home') {
        app.battleRenderer.camera.resetAutoFit();
        renderBattleCanvas();
      } else if (event.key === 'b' || event.key === 'B') {
        doAction(openReport);
      } else if (event.key === 'Escape') {
        doAction(returnToSetup);
      } else if (event.key === 'v' || event.key === 'V') {
        toggleMissiles();
      } else if (event.key === 'i' || event.key === 'I') {
        toggleIntercept();
      }
    } else if (app.view === 'report') {
      if (event.key === 'Escape') doAction(closeReport);
    } else if (app.view === 'setup') {
      if (event.key === 'f' || event.key === 'F' || event.key === 'Home') {
        app.setupRenderer.camera.resetAutoFit();
        renderSetupCanvas();
      }
    }
  });
}

// ============================================================================
// 启动
// ============================================================================

async function boot() {
  app.setupRenderer = new SceneRenderer($('setup-canvas'));
  app.battleRenderer = new SceneRenderer($('battle-canvas'));

  initSpeedButtons();
  bindSetupEvents();
  bindKeyboard();
  setupResizeObservers();

  const setupCanvas = $('setup-canvas');
  attachCanvasControls(setupCanvas, app.setupRenderer, {
    onDown(p) {
      if (!app.state || !app.state.loaded) return false;
      const ships = app.setupRenderer.collectPreviewShips(app.state);
      const pick = app.setupRenderer.pickShip(ships, p.x, p.y);
      if (!pick) return false;
      app.drag = {
        side: pick.side,
        id: pick.id,
        world: app.setupRenderer.camera.screenToWorld(p.x, p.y),
      };
      renderSetupCanvas();
      return true;
    },
    onMove(p) {
      if (app.drag) {
        app.drag.world = app.setupRenderer.camera.screenToWorld(p.x, p.y);
        renderSetupCanvas();
        return;
      }
      if (!app.state || !app.state.loaded) return;
      const ships = app.setupRenderer.collectPreviewShips(app.state);
      const pick = app.setupRenderer.pickShip(ships, p.x, p.y);
      setupCanvas.classList.toggle('hover-ship', !!pick);
    },
    onUp(p) {
      const drag = app.drag;
      if (!drag) return;
      app.drag = null;
      const world = app.setupRenderer.camera.screenToWorld(p.x, p.y);
      doAction(async () => {
        const res = await rpc('moveShip', drag.side, drag.id, world.x, world.y);
        if (res.moved && res.state) {
          app.state = res.state;
          renderSetupPanels();
        }
        renderSetupCanvas();
      });
    },
    onLeave() {
      setupCanvas.classList.remove('hover-ship');
    },
    onRender() {
      renderSetupCanvas();
    },
  });

  const battleCanvas = $('battle-canvas');
  attachCanvasControls(battleCanvas, app.battleRenderer, {
    onRender() {
      renderBattleCanvas();
    },
  });

  initWorker();
  try {
    $('loading-text').textContent = '正在加载 WebAssembly 模块…';
    await rpc('init');
    $('loading-text').textContent = '正在读取蓝图数据…';
    await tryFetchData();
  } catch (err) {
    console.error(err);
    setStatus('WebAssembly 模块加载失败：请先运行 Game/WebGame/native/build.ps1（或 build.sh）生成 wasm 产物。', 'error');
    const banner = $('setup-message');
    banner.textContent = '无法加载 WebAssembly 模块，请先构建 native 下的 wasm 产物（见 Game/WebGame/README.md）。';
    banner.className = 'stage-banner show error';
    renderBlueprintList();
    setView('setup');
  }
  $('loading').classList.add('hidden');
  setView(app.view);
  renderSetupCanvas();
}

boot().catch((err) => {
  console.error(err);
  $('loading-text').textContent = '初始化失败：' + ((err && err.message) || err);
});
