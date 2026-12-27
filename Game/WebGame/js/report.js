// 战报视图：把 C++ BattleReportView 生成的战报 JSON 渲染为 DOM。

import { escapeHtml, fmtNum, fmtInt, fmtPercent, SIDE_NAMES } from './format.js';

const EVENT_CLASS = ['e-damage', 'e-miss', 'e-attack', 'e-launch', 'e-destroy', 'e-cancel'];

let reportData = null;
let selectedShipId = null;
let reportContainer = null;

function resultClass(resultText) {
  if (resultText.includes('甲')) return 'win-a';
  if (resultText.includes('乙')) return 'win-b';
  return '';
}

function modelTableHtml(side) {
  const models = reportData.models.filter(m => m.side === side);
  if (models.length === 0) {
    return '<div class="empty-note">无参战型号</div>';
  }
  let totalShips = 0;
  let aliveShips = 0;
  let antiShip = 0;
  let antiAir = 0;
  let intercept = 0;
  let launched = 0;
  let intercepted = 0;
  const rows = models.map(m => {
    totalShips += m.totalShips;
    aliveShips += m.aliveShips;
    antiShip += m.antiShipOutput;
    antiAir += m.antiAirOutput;
    intercept += m.interceptCount;
    launched += m.missilesLaunched;
    intercepted += m.missilesIntercepted;
    const interceptRate = m.missilesLaunched > 0
      ? fmtPercent((100 * m.missilesIntercepted) / m.missilesLaunched, 1)
      : '—';
    return `<tr>
      <td class="name-cell" title="${escapeHtml(m.modelName)}">${escapeHtml(m.modelName)}</td>
      <td>${m.aliveShips} / ${m.totalShips}</td>
      <td>${fmtNum(m.antiShipOutput, 1)}</td>
      <td>${fmtNum(m.antiAirOutput, 1)}</td>
      <td>${fmtInt(m.interceptCount)}</td>
      <td>${interceptRate}</td>
      <td>${fmtPercent(m.survivalRate, 1)}</td>
    </tr>`;
  }).join('');
  const totalInterceptRate = launched > 0 ? fmtPercent((100 * intercepted) / launched, 1) : '—';
  const survival = totalShips > 0 ? (100 * aliveShips) / totalShips : 0;
  return `<div class="table-wrap"><table class="rp-table">
    <thead><tr>
      <th>型号</th><th>存活 / 总数</th><th>对舰输出</th><th>防空输出</th>
      <th>拦截</th><th>被拦截率</th><th>生存率</th>
    </tr></thead>
    <tbody>${rows}
      <tr class="total-row">
        <td>总计</td>
        <td>${aliveShips} / ${totalShips}</td>
        <td>${fmtNum(antiShip, 1)}</td>
        <td>${fmtNum(antiAir, 1)}</td>
        <td>${fmtInt(intercept)}</td>
        <td>${totalInterceptRate}</td>
        <td>${fmtPercent(survival, 1)}</td>
      </tr>
    </tbody>
  </table></div>`;
}

function shipCardHtml(ship) {
  const active = ship.id === selectedShipId ? ' active' : '';
  const dead = ship.alive ? '' : ' dead';
  const tags = [];
  if (ship.fighter) tags.push('<span class="sc-tag">战机</span>');
  if (ship.commandShip) tags.push('<span class="sc-tag">指挥舰</span>');
  tags.push(ship.alive
    ? '<span class="sc-tag">存活</span>'
    : '<span class="sc-tag dead">已击毁</span>');
  return `<button type="button" class="ship-card${active}${dead}" data-ship-id="${ship.id}" data-side="${ship.side}">
    <div class="sc-top">
      <span class="sc-name" title="${escapeHtml(ship.name)}">${escapeHtml(ship.name)}</span>
      ${tags.join('')}
    </div>
    <div class="sc-meta">
      <span>结构 ${fmtNum(ship.hp, 0)} / ${fmtNum(ship.maxHp, 0)}</span>
      <span>对舰 ${fmtNum(ship.antiShipOutput, 1)}</span>
      <span>防空 ${fmtNum(ship.antiAirOutput, 1)}</span>
      <span>拦截 ${fmtInt(ship.interceptCount)}</span>
      <span>击杀 ${fmtInt(ship.shipKills)}</span>
    </div>
  </button>`;
}

function shipDetailHtml(ship) {
  if (!ship) {
    return '<div class="empty-note">点击上方任意舰船查看详细信息</div>';
  }
  const interceptRate = ship.missilesLaunched > 0
    ? fmtPercent((100 * ship.missilesIntercepted) / ship.missilesLaunched, 1)
    : '—';
  const stateText = ship.alive ? '存活' : '已击毁';
  return `<h4>${escapeHtml(ship.name)} <span class="panel-sub">· ${SIDE_NAMES[ship.side] || ''}${ship.commandShip ? ' · 指挥舰' : ''}${ship.fighter ? ' · 战机' : ''}</span></h4>
  <div class="detail-grid">
    <div><span>状态</span><b>${stateText}</b></div>
    <div><span>结构值</span><b>${fmtNum(ship.hp, 1)} / ${fmtNum(ship.maxHp, 1)}</b></div>
    <div><span>存活时长</span><b>${fmtNum(ship.surviveTime, 1)} s</b></div>
    <div><span>生存时间占比</span><b>${fmtPercent(ship.surviveRatio, 1)}</b></div>
    <div><span>对舰输出</span><b>${fmtNum(ship.antiShipOutput, 1)}</b></div>
    <div><span>防空输出</span><b>${fmtNum(ship.antiAirOutput, 1)}</b></div>
    <div><span>承受伤害</span><b>${fmtNum(ship.damageTaken, 1)}</b></div>
    <div><span>拦截数量</span><b>${fmtInt(ship.interceptCount)}</b></div>
    <div><span>发射导弹</span><b>${fmtInt(ship.missilesLaunched)}</b></div>
    <div><span>被拦截导弹</span><b>${fmtInt(ship.missilesIntercepted)}</b></div>
    <div><span>被拦截率</span><b>${interceptRate}</b></div>
    <div><span>击毁舰船</span><b>${fmtInt(ship.shipKills)}</b></div>
  </div>`;
}

function updateShipDetail() {
  if (!reportContainer) return;
  const detail = reportContainer.querySelector('#ship-detail');
  if (detail) {
    const ship = reportData.ships.find(s => s.id === selectedShipId) || null;
    detail.innerHTML = shipDetailHtml(ship);
  }
  reportContainer.querySelectorAll('.ship-card').forEach(card => {
    const id = Number(card.dataset.shipId);
    card.classList.toggle('active', id === selectedShipId);
  });
}

export function renderReport(report, container, subtitleEl) {
  reportData = report;
  reportContainer = container;
  selectedShipId = null;
  if (!report || !report.hasReport) {
    container.innerHTML = '<div class="report-section"><div class="empty-note">暂无战报数据</div></div>';
    if (subtitleEl) subtitleEl.textContent = '';
    return;
  }
  if (report.ships.length > 0) {
    selectedShipId = report.ships[0].id;
  }
  if (subtitleEl) {
    subtitleEl.textContent = `${report.result || ''} · ${fmtNum(report.time, 1)} s · 共 ${fmtInt(report.totalEvents)} 条事件`;
  }

  const destroyLines = report.destroys.length > 0
    ? report.destroys.map(r => `<div class="record-line"><span class="rec-time">[${fmtNum(r.time, 1)}s]</span><span class="rec-target">${escapeHtml(r.target)}</span> 被 ${escapeHtml(r.source)} 使用 ${escapeHtml(r.weapon || '未知武器')} 击毁</div>`).join('')
    : '<div class="empty-note">无击毁记录</div>';
  const cancelLines = report.cancels.length > 0
    ? report.cancels.map(r => `<div class="record-line"><span class="rec-time">[${fmtNum(r.time, 1)}s]</span>${escapeHtml(r.source)} 使用 ${escapeHtml(r.weapon || '未知武器')} 取消了导弹事件 #${r.missileEventId}</div>`).join('')
    : '<div class="empty-note">无取消记录</div>';

  const shipCards = [0, 1].map(side => {
    const ships = report.ships.filter(s => s.side === side);
    if (ships.length === 0) return '';
    return `<div class="side-title ${side === 0 ? 'a' : 'b'}">${SIDE_NAMES[side]}（${ships.filter(s => s.alive).length} / ${ships.length} 存活）</div>
      <div class="ship-grid">${ships.map(shipCardHtml).join('')}</div>`;
  }).join('');

  const eventLines = report.eventLines.length > 0
    ? report.eventLines.map(line => `<div class="event-line ${EVENT_CLASS[line.type] || ''}">${escapeHtml(line.text)}</div>`).join('')
    : '<div class="empty-note">无事件</div>';

  container.innerHTML = `
    <div class="report-banner">
      <div>
        <div class="report-result ${resultClass(report.result)}">${escapeHtml(report.result || '演习结束')}</div>
        <div class="report-time">战斗时间 ${fmtNum(report.time, 2)} s · 事件总数 ${fmtInt(report.totalEvents)}</div>
      </div>
      <div class="report-banner-stats">
        <div class="stat-chip"><b>${fmtInt(report.attack)}</b><span>攻击</span></div>
        <div class="stat-chip"><b>${fmtInt(report.damage)}</b><span>伤害</span></div>
        <div class="stat-chip"><b>${fmtInt(report.miss)}</b><span>未命中</span></div>
        <div class="stat-chip"><b>${fmtInt(report.destroy)}</b><span>击毁</span></div>
        <div class="stat-chip"><b>${fmtInt(report.cancel)}</b><span>取消</span></div>
        <div class="stat-chip"><b>${fmtInt(report.launch)}</b><span>放飞</span></div>
      </div>
    </div>

    <div class="report-section">
      <h3>型号统计</h3>
      <div class="report-cols">
        <div>
          <div class="side-title a">甲方</div>
          ${modelTableHtml(0)}
        </div>
        <div>
          <div class="side-title b">乙方</div>
          ${modelTableHtml(1)}
        </div>
      </div>
    </div>

    <div class="report-section">
      <h3>击毁 / 取消记录</h3>
      <div class="report-cols">
        <div>
          <div class="side-title">击毁记录（${report.destroys.length}）</div>
          <div class="record-list">${destroyLines}</div>
        </div>
        <div>
          <div class="side-title">取消记录（${report.cancels.length}）</div>
          <div class="record-list">${cancelLines}</div>
        </div>
      </div>
    </div>

    <div class="report-section">
      <h3>参战舰船</h3>
      ${shipCards || '<div class="empty-note">无参战舰船</div>'}
      <div class="ship-detail" id="ship-detail">${shipDetailHtml(report.ships.find(s => s.id === selectedShipId) || null)}</div>
    </div>

    <div class="report-section">
      <h3>事件明细（${fmtInt(report.eventLines.length)}）</h3>
      <div class="event-list">${eventLines}</div>
    </div>
  `;

  container.onclick = (event) => {
    const card = event.target.closest('.ship-card');
    if (!card || !container.contains(card)) return;
    const id = Number(card.dataset.shipId);
    if (Number.isFinite(id)) {
      selectedShipId = id;
      updateShipDetail();
    }
  };
}
