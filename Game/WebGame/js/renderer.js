// Canvas 2D 战场渲染：网格、舰船、战机、导弹、拦截线与事件特效。
// 视觉规则与配色移植自 Game/Gui/BattleSceneRenderer.h 与 GuiTheme.h。

import { clamp } from './format.js';

const FONT_STACK = '"Segoe UI", "Microsoft YaHei", "PingFang SC", sans-serif';

const COLORS = {
  canvas: '#050505',
  grid: '#151515',
  gridStrong: '#272727',
  text: '#ececec',
  textMuted: '#a2a2a2',
  textDim: '#6d6d6d',
  accent: '#c6cbd0',
  sideA: '#8fb0cf',
  sideB: '#d98080',
  success: '#79bf8b',
  warning: '#d8b468',
  danger: '#d96c6c',
};

function hexToRgb(hex) {
  const value = parseInt(hex.replace('#', ''), 16);
  return [(value >> 16) & 255, (value >> 8) & 255, value & 255];
}

function rgba(hex, alpha) {
  const [r, g, b] = hexToRgb(hex);
  return `rgba(${r},${g},${b},${clamp(alpha, 0, 1)})`;
}

function mixColor(hexA, hexB, t) {
  const k = clamp(t, 0, 1);
  const a = hexToRgb(hexA);
  const b = hexToRgb(hexB);
  const c = a.map((v, i) => Math.round(v + (b[i] - v) * k));
  return `#${c.map(v => v.toString(16).padStart(2, '0')).join('')}`;
}

function sideColor(side) {
  return side === 0 ? COLORS.sideA : COLORS.sideB;
}

function ammoColor(type) {
  switch (type) {
    case 0:
    case 1: return '#ffa94d';
    case 2: return '#e07bff';
    case 3: return '#4effd2';
    case 4: return '#ffe066';
    case 5: return '#b8d8ff';
    default: return '#ffffff';
  }
}

function shipRadius(type) {
  switch (type) {
    case 1: return 8.0;   // 驱逐舰
    case 2: return 9.0;   // 护卫舰
    case 3: return 10.5;  // 巡洋舰
    case 4: return 13.5;  // 航空母舰
    case 5: return 12.0;  // 战列巡洋舰
    case 6: return 13.5;  // 战列舰
    default: return 9.0;
  }
}

function buildShipShape(type, cx, cy, r) {
  const regularPolygon = (count, rotation) => {
    const pts = [];
    for (let i = 0; i < count; ++i) {
      const angle = rotation + (2 * Math.PI * i) / count;
      pts.push([cx + Math.cos(angle) * r, cy + Math.sin(angle) * r]);
    }
    return pts;
  };
  switch (type) {
    case 1: // 驱逐舰：尖三角
      return [[cx + r * 1.15, cy], [cx - r * 0.85, cy - r * 0.78], [cx - r * 0.85, cy + r * 0.78]];
    case 2: // 护卫舰：菱形
      return [[cx, cy - r], [cx + r * 0.82, cy], [cx, cy + r], [cx - r * 0.82, cy]];
    case 3: // 巡洋舰：六边形
      return regularPolygon(6, 0);
    case 4: { // 航空母舰：五边形
      const w = r * 1.25;
      const h = r * 0.78;
      return [[cx - w, cy - h], [cx + w, cy - h], [cx + w * 0.78, cy], [cx + w, cy + h], [cx - w, cy + h]];
    }
    case 5: // 战列巡洋舰：五边形（顶角朝上）
      return regularPolygon(5, -Math.PI / 2);
    case 6: // 战列舰：八边形
      return regularPolygon(8, Math.PI / 8);
    default:
      return regularPolygon(6, 0);
  }
}

function niceStep(raw) {
  if (!(raw > 0) || !Number.isFinite(raw)) return 1;
  const magnitude = Math.pow(10, Math.floor(Math.log10(raw)));
  const normalized = raw / magnitude;
  let nice = 10;
  if (normalized <= 1) nice = 1;
  else if (normalized <= 2) nice = 2;
  else if (normalized <= 5) nice = 5;
  return nice * magnitude;
}

export class Camera {
  constructor() {
    this.width = 1;
    this.height = 1;
    this.centerX = 0;
    this.centerY = 0;
    this.scale = 1;
    this.fitScale = 1;
    this.hasFit = false;
    this.autoFit = true;
  }

  setViewport(width, height) {
    this.width = Math.max(1, width);
    this.height = Math.max(1, height);
  }

  fitBounds(minX, minY, maxX, maxY, padding = 96) {
    const viewW = this.width;
    const viewH = this.height;
    if (viewW <= 1 || viewH <= 1) return;

    let spanX = Math.max(1, maxX - minX);
    let spanY = Math.max(1, maxY - minY);
    const minSpan = 2000;
    if (spanX < minSpan) {
      const grow = (minSpan - spanX) * 0.5;
      minX -= grow;
      maxX += grow;
      spanX = minSpan;
    }
    if (spanY < minSpan) {
      const grow = (minSpan - spanY) * 0.5;
      minY -= grow;
      maxY += grow;
      spanY = minSpan;
    }

    const usableW = Math.max(1, viewW - padding * 2);
    const usableH = Math.max(1, viewH - padding * 2);
    let fit = Math.min(usableW / spanX, usableH / spanY);
    if (!Number.isFinite(fit) || fit <= 0) fit = 1;
    this.fitScale = fit;
    this.hasFit = true;

    if (this.autoFit) {
      this.scale = fit;
      this.centerX = (minX + maxX) * 0.5;
      this.centerY = (minY + maxY) * 0.5;
    }
  }

  worldToScreen(wx, wy) {
    return {
      x: (wx - this.centerX) * this.scale + this.width * 0.5,
      y: this.height * 0.5 - (wy - this.centerY) * this.scale,
    };
  }

  screenToWorld(sx, sy) {
    return {
      x: (sx - this.width * 0.5) / this.scale + this.centerX,
      y: this.centerY - (sy - this.height * 0.5) / this.scale,
    };
  }

  panByPixels(dx, dy) {
    if (this.scale <= 0) return;
    this.centerX -= dx / this.scale;
    this.centerY += dy / this.scale;
    this.autoFit = false;
  }

  zoomAt(screenX, screenY, factor) {
    if (this.scale <= 0 || factor <= 0) return;
    const before = this.screenToWorld(screenX, screenY);
    const minScale = this.hasFit ? this.fitScale * 0.05 : 1e-9;
    const maxScale = this.hasFit ? this.fitScale * 60 : 1e6;
    const nextScale = clamp(this.scale * factor, minScale, maxScale);
    if (nextScale === this.scale) return;
    this.scale = nextScale;
    this.centerX = before.x - (screenX - this.width * 0.5) / this.scale;
    this.centerY = before.y + (screenY - this.height * 0.5) / this.scale;
    this.autoFit = false;
  }

  resetAutoFit() {
    this.autoFit = true;
  }
}

export class SceneRenderer {
  constructor(canvas) {
    this.canvas = canvas;
    this.ctx = canvas.getContext('2d');
    this.camera = new Camera();
    this.cssW = 0;
    this.cssH = 0;
    this.dpr = 1;
  }

  resize(width, height, dpr) {
    const w = Math.max(1, Math.floor(width));
    const h = Math.max(1, Math.floor(height));
    const ratio = dpr || 1;
    if (w === this.cssW && h === this.cssH && ratio === this.dpr) return;
    this.cssW = w;
    this.cssH = h;
    this.dpr = ratio;
    this.canvas.width = Math.max(1, Math.round(w * ratio));
    this.canvas.height = Math.max(1, Math.round(h * ratio));
    this.camera.setViewport(w, h);
  }

  beginFrame() {
    const ctx = this.ctx;
    ctx.setTransform(this.dpr, 0, 0, this.dpr, 0, 0);
    ctx.globalAlpha = 1;
    ctx.clearRect(0, 0, this.cssW, this.cssH);
    ctx.fillStyle = COLORS.canvas;
    ctx.fillRect(0, 0, this.cssW, this.cssH);
    this.drawStarfield();
    this.drawGrid();
  }

  drawStarfield() {
    const ctx = this.ctx;
    const w = this.cssW;
    const h = this.cssH;
    for (let i = 0; i < 90; ++i) {
      const seed = i + 1;
      const nx = Math.abs(Math.sin(seed * 12.9898) * 43758.5453);
      const ny = Math.abs(Math.sin(seed * 78.233) * 24634.6345);
      const fx = nx - Math.floor(nx);
      const fy = ny - Math.floor(ny);
      const size = i % 11 === 0 ? 2 : 1;
      const alpha = (24 + ((i * 37) % 52)) / 255;
      ctx.fillStyle = rgba('#d6d9dc', alpha);
      ctx.fillRect(fx * w, fy * h, size, size);
    }
  }

  drawGrid() {
    const ctx = this.ctx;
    const cam = this.camera;
    if (cam.scale <= 0) return;
    const topLeft = cam.screenToWorld(0, 0);
    const bottomRight = cam.screenToWorld(this.cssW, this.cssH);
    const minX = bottomRight.x;
    const maxX = topLeft.x;
    const minY = bottomRight.y;
    const maxY = topLeft.y;
    const step = niceStep(70 / cam.scale);
    if (!(step > 0) || !Number.isFinite(step)) return;

    ctx.lineWidth = 1;
    let startX = Math.floor(minX / step) * step;
    let count = 0;
    for (let x = startX; x <= maxX + step * 0.5 && count < 400; x += step, ++count) {
      const sx = cam.worldToScreen(x, 0).x;
      if (sx < -1 || sx > this.cssW + 1) continue;
      const axis = Math.abs(x) < step * 1e-6;
      ctx.strokeStyle = axis ? COLORS.gridStrong : COLORS.grid;
      ctx.lineWidth = axis ? 1.4 : 1;
      ctx.beginPath();
      ctx.moveTo(sx, 0);
      ctx.lineTo(sx, this.cssH);
      ctx.stroke();
    }
    let startY = Math.floor(minY / step) * step;
    count = 0;
    for (let y = startY; y <= maxY + step * 0.5 && count < 400; y += step, ++count) {
      const sy = cam.worldToScreen(0, y).y;
      if (sy < -1 || sy > this.cssH + 1) continue;
      const axis = Math.abs(y) < step * 1e-6;
      ctx.strokeStyle = axis ? COLORS.gridStrong : COLORS.grid;
      ctx.lineWidth = axis ? 1.4 : 1;
      ctx.beginPath();
      ctx.moveTo(0, sy);
      ctx.lineTo(this.cssW, sy);
      ctx.stroke();
    }
  }

  // 通用：把预览坐标列表转换为可绘制舰船列表
  collectPreviewShips(state) {
    const ships = [];
    for (let side = 0; side < 2; ++side) {
      const list = (state.preview && state.preview[side]) || [];
      for (const ship of list) {
        ships.push({
          id: ship.id,
          side,
          name: ship.name,
          type: ship.type,
          x: ship.x,
          y: ship.y,
          hp: ship.maxHp,
          maxHp: ship.maxHp,
          commandShip: ship.commandShip,
          alive: true,
        });
      }
    }
    return ships;
  }

  pickShip(ships, sx, sy, threshold = 24) {
    let best = null;
    let bestDistance = threshold;
    for (const ship of ships) {
      const p = this.camera.worldToScreen(ship.x, ship.y);
      const d = Math.hypot(p.x - sx, p.y - sy);
      if (d <= bestDistance) {
        best = ship;
        bestDistance = d;
      }
    }
    return best;
  }

  renderPreview(state, options = {}) {
    this.beginFrame();
    const ships = this.collectPreviewShips(state);
    if (ships.length > 0) {
      let minX = Infinity, minY = Infinity, maxX = -Infinity, maxY = -Infinity;
      for (const ship of ships) {
        if (ship.x < minX) minX = ship.x;
        if (ship.x > maxX) maxX = ship.x;
        if (ship.y < minY) minY = ship.y;
        if (ship.y > maxY) maxY = ship.y;
      }
      this.camera.fitBounds(minX, minY, maxX, maxY, 96);
    } else {
      this.camera.fitBounds(-8000, -5000, 8000, 5000, 96);
    }
    this.drawShips(ships);
    if (options.drag) this.drawDragPreview(ships, options.drag);
    this.drawLegend();
  }

  drawDragPreview(ships, drag) {
    const ctx = this.ctx;
    const cam = this.camera;
    const side = sideColor(drag.side);
    const ghost = cam.worldToScreen(drag.world.x, drag.world.y);
    let nearest = null;
    let nearestDistance = 0;
    for (const ship of ships) {
      if (ship.side !== drag.side) continue;
      const d = Math.hypot(ship.x - drag.world.x, ship.y - drag.world.y);
      if (!nearest || d < nearestDistance) {
        nearest = ship;
        nearestDistance = d;
      }
    }
    if (nearest) {
      const target = cam.worldToScreen(nearest.x, nearest.y);
      ctx.strokeStyle = rgba(COLORS.accent, 110 / 255);
      ctx.lineWidth = 1.2;
      ctx.beginPath();
      ctx.moveTo(ghost.x, ghost.y);
      ctx.lineTo(target.x, target.y);
      ctx.stroke();
      ctx.strokeStyle = COLORS.accent;
      ctx.lineWidth = 1.8;
      ctx.beginPath();
      ctx.arc(target.x, target.y, 23, 0, Math.PI * 2);
      ctx.stroke();
      ctx.strokeStyle = rgba(COLORS.accent, 90 / 255);
      ctx.lineWidth = 1;
      ctx.beginPath();
      ctx.arc(target.x, target.y, 28, 0, Math.PI * 2);
      ctx.stroke();
    }
    ctx.fillStyle = rgba(side, 55 / 255);
    ctx.beginPath();
    ctx.arc(ghost.x, ghost.y, 12, 0, Math.PI * 2);
    ctx.fill();
    ctx.strokeStyle = rgba(side, 220 / 255);
    ctx.lineWidth = 1.8;
    ctx.beginPath();
    ctx.arc(ghost.x, ghost.y, 14, 0, Math.PI * 2);
    ctx.stroke();
    ctx.strokeStyle = rgba(side, 200 / 255);
    ctx.lineWidth = 1.2;
    ctx.beginPath();
    ctx.moveTo(ghost.x - 8, ghost.y);
    ctx.lineTo(ghost.x + 8, ghost.y);
    ctx.moveTo(ghost.x, ghost.y - 8);
    ctx.lineTo(ghost.x, ghost.y + 8);
    ctx.stroke();
  }

  drawShips(ships) {
    const ctx = this.ctx;
    const cam = this.camera;
    const sorted = ships.slice().sort((a, b) => (a.side - b.side) || (a.id - b.id));
    // 预计算屏幕坐标与最近邻距离：过于拥挤时只显示指挥舰/旗舰名称，避免文字糊成一团
    const views = sorted.map(ship => ({ ship, p: cam.worldToScreen(ship.x, ship.y), nearest: Infinity }));
    for (let i = 0; i < views.length; ++i) {
      for (let j = i + 1; j < views.length; ++j) {
        const d = Math.hypot(views[i].p.x - views[j].p.x, views[i].p.y - views[j].p.y);
        if (d < views[i].nearest) views[i].nearest = d;
        if (d < views[j].nearest) views[j].nearest = d;
      }
    }
    for (const view of views) {
      const ship = view.ship;
      const p = view.p;
      const side = sideColor(ship.side);
      const radius = shipRadius(ship.type);

      ctx.fillStyle = rgba(side, 26 / 255);
      ctx.beginPath();
      ctx.arc(p.x, p.y, radius + 7, 0, Math.PI * 2);
      ctx.fill();

      const points = buildShipShape(ship.type, p.x, p.y, radius);
      ctx.beginPath();
      points.forEach(([x, y], i) => (i === 0 ? ctx.moveTo(x, y) : ctx.lineTo(x, y)));
      ctx.closePath();
      ctx.fillStyle = rgba(side, 64 / 255);
      ctx.fill();
      ctx.strokeStyle = side;
      ctx.lineWidth = 1.8;
      ctx.stroke();

      ctx.fillStyle = mixColor(side, '#ffffff', 0.55);
      ctx.beginPath();
      ctx.arc(p.x, p.y, 1.8, 0, Math.PI * 2);
      ctx.fill();

      if (ship.commandShip) {
        ctx.strokeStyle = rgba(side, 190 / 255);
        ctx.lineWidth = 1.2;
        ctx.beginPath();
        ctx.arc(p.x, p.y, radius + 5, 0, Math.PI * 2);
        ctx.stroke();
      }

      if (ship.maxHp > 0) {
        const fraction = clamp((ship.hp ?? ship.maxHp) / ship.maxHp, 0, 1);
        const barX = p.x - 22;
        const barY = p.y - radius - 15;
        const barW = 44;
        const barH = 6;
        ctx.fillStyle = 'rgba(12,12,12,0.86)';
        ctx.beginPath();
        ctx.roundRect(barX, barY, barW, barH, 3);
        ctx.fill();
        let hpColor = COLORS.success;
        if (fraction <= 0.25) hpColor = COLORS.danger;
        else if (fraction <= 0.55) hpColor = COLORS.warning;
        if (fraction > 0.001) {
          ctx.fillStyle = hpColor;
          ctx.beginPath();
          ctx.roundRect(barX, barY, barW * fraction, barH, 3);
          ctx.fill();
        }
        ctx.strokeStyle = 'rgba(255,255,255,0.14)';
        ctx.lineWidth = 1;
        ctx.beginPath();
        ctx.roundRect(barX, barY, barW, barH, 3);
        ctx.stroke();
      }

      if (view.nearest >= 108) {
        ctx.font = `11px ${FONT_STACK}`;
        ctx.textAlign = 'center';
        ctx.textBaseline = 'middle';
        ctx.fillStyle = rgba(COLORS.text, 230 / 255);
        ctx.fillText(ship.name, p.x, p.y + radius + 12.5);
      }
    }
  }

  drawFighters(fighters) {
    const ctx = this.ctx;
    const cam = this.camera;
    for (const fighter of fighters) {
      if (!fighter.visible) continue;
      const side = sideColor(fighter.side);
      const p = cam.worldToScreen(fighter.x, fighter.y);
      ctx.beginPath();
      ctx.moveTo(p.x + 5, p.y);
      ctx.lineTo(p.x - 4, p.y - 3.5);
      ctx.lineTo(p.x - 4, p.y + 3.5);
      ctx.closePath();
      ctx.fillStyle = rgba(side, 90 / 255);
      ctx.fill();
      ctx.strokeStyle = side;
      ctx.lineWidth = 1.2;
      ctx.stroke();
    }
  }

  drawMissiles(missiles) {
    const ctx = this.ctx;
    const cam = this.camera;
    for (const missile of missiles) {
      const count = missile.count || 1;
      const bright = clamp((count - 1) / 6, 0, 1);
      const glowColor = mixColor('#d8c08a', '#ffe8b8', bright);
      const outlineColor = mixColor('#d8c08a', '#ffffff', bright);
      const coreColor = mixColor('#f0ddb4', '#ffffff', bright);
      const glowAlpha = Math.min(255, 44 + (count - 1) * 26) / 255;
      const outlineAlpha = Math.min(255, 150 + (count - 1) * 18) / 255;

      const to = cam.worldToScreen(missile.x, missile.y);
      ctx.fillStyle = rgba(glowColor, glowAlpha);
      ctx.beginPath();
      ctx.arc(to.x, to.y, 7, 0, Math.PI * 2);
      ctx.fill();
      ctx.strokeStyle = rgba(outlineColor, outlineAlpha);
      ctx.lineWidth = 1;
      ctx.beginPath();
      ctx.arc(to.x, to.y, 4, 0, Math.PI * 2);
      ctx.stroke();
      ctx.fillStyle = coreColor;
      ctx.beginPath();
      ctx.arc(to.x, to.y, 2.6, 0, Math.PI * 2);
      ctx.fill();
    }
  }

  drawInterceptLines(intercepts, now) {
    const ctx = this.ctx;
    const cam = this.camera;
    const lifetime = 1.6;
    for (const line of intercepts || []) {
      const age = now - line.time;
      if (age < -1e-6 || age > lifetime) continue;
      const life = 1 - clamp(age / lifetime, 0, 1);
      const color = line.destroyed ? '#ff5a5a' : '#4c9eff';
      const from = cam.worldToScreen(line.x1, line.y1);
      const to = cam.worldToScreen(line.x2, line.y2);
      ctx.strokeStyle = rgba(color, (105 / 255) * life);
      ctx.lineWidth = 3;
      ctx.beginPath();
      ctx.moveTo(from.x, from.y);
      ctx.lineTo(to.x, to.y);
      ctx.stroke();
      ctx.strokeStyle = rgba(color, (230 / 255) * life);
      ctx.lineWidth = 1.5;
      ctx.beginPath();
      ctx.moveTo(from.x, from.y);
      ctx.lineTo(to.x, to.y);
      ctx.stroke();
      ctx.fillStyle = rgba(color, (230 / 255) * life);
      ctx.beginPath();
      ctx.arc(to.x, to.y, 3.2, 0, Math.PI * 2);
      ctx.fill();
    }
  }

  drawExplosion(x, y, progress, id) {
    const ctx = this.ctx;
    const cam = this.camera;
    progress = clamp(progress, 0, 1);
    const center = cam.worldToScreen(x, y);
    const life = 1 - progress;
    const radius = 6 + 38 * progress;
    ctx.fillStyle = rgba(COLORS.danger, (100 / 255) * life);
    ctx.beginPath();
    ctx.arc(center.x, center.y, radius * 0.55, 0, Math.PI * 2);
    ctx.fill();
    ctx.strokeStyle = rgba(COLORS.warning, (220 / 255) * life);
    ctx.lineWidth = 2.2;
    ctx.beginPath();
    ctx.arc(center.x, center.y, radius, 0, Math.PI * 2);
    ctx.stroke();
    ctx.strokeStyle = rgba(COLORS.danger, (180 / 255) * life);
    ctx.lineWidth = 1.4;
    ctx.beginPath();
    ctx.arc(center.x, center.y, radius * 0.62, 0, Math.PI * 2);
    ctx.stroke();

    const baseAngle = ((id % 360) * Math.PI) / 180;
    ctx.strokeStyle = rgba(COLORS.warning, (180 / 255) * life);
    ctx.lineWidth = 1.2;
    for (let i = 0; i < 6; ++i) {
      const angle = baseAngle + i * 1.0471975512;
      const inner = radius * 0.7;
      const outer = radius + 6 * (1 - progress);
      ctx.beginPath();
      ctx.moveTo(center.x + Math.cos(angle) * inner, center.y + Math.sin(angle) * inner);
      ctx.lineTo(center.x + Math.cos(angle) * outer, center.y + Math.sin(angle) * outer);
      ctx.stroke();
    }
  }

  drawEffects(recentEvents, now) {
    const ctx = this.ctx;
    const cam = this.camera;
    for (const event of recentEvents || []) {
      const age = now - event.time;
      if (age < -1e-6) continue;
      if (age > 1.2) continue;

      if (event.type === 4) { // DestroyShip
        if (age <= 1.0 && event.hasDst) {
          this.drawExplosion(event.dstX, event.dstY, age / 1.0, event.dst);
        }
        continue;
      }
      if (event.type === 0) { // Damage
        if (age > 0.36) continue;
        const life = 1 - age / 0.36;
        const color = ammoColor(event.ammoType);
        const projectile = event.ammoType === 0 || event.ammoType === 1;
        if (!projectile && event.src !== 0 && event.dst !== 0 && event.hasSrc && event.hasDst) {
          const from = cam.worldToScreen(event.srcX, event.srcY);
          const to = cam.worldToScreen(event.dstX, event.dstY);
          ctx.strokeStyle = rgba(color, (200 / 255) * life);
          ctx.lineWidth = event.ammoType === 2 ? 2.3 : 1.6;
          ctx.beginPath();
          ctx.moveTo(from.x, from.y);
          ctx.lineTo(to.x, to.y);
          ctx.stroke();
        }
        if (event.dst !== 0 && event.hasDst) {
          const target = cam.worldToScreen(event.dstX, event.dstY);
          ctx.fillStyle = rgba(color, (150 / 255) * life);
          ctx.beginPath();
          ctx.arc(target.x, target.y, 3 + 5 * life, 0, Math.PI * 2);
          ctx.fill();
          ctx.strokeStyle = rgba(color, (210 / 255) * life);
          ctx.lineWidth = 1.4;
          ctx.beginPath();
          ctx.arc(target.x, target.y, 6 + 9 * (1 - life), 0, Math.PI * 2);
          ctx.stroke();
        }
        continue;
      }
      if (event.type === 2) { // Attack
        if (age <= 0.14 && event.src !== 0 && event.hasSrc) {
          const life = 1 - age / 0.14;
          const from = cam.worldToScreen(event.srcX, event.srcY);
          ctx.fillStyle = rgba('#fff0cc', (120 / 255) * life);
          ctx.beginPath();
          ctx.arc(from.x, from.y, 3 + 4 * (1 - life), 0, Math.PI * 2);
          ctx.fill();
        }
        continue;
      }
      if (event.type === 1) { // Miss
        if (age <= 0.38 && event.dst !== 0 && event.hasDst) {
          const life = 1 - age / 0.38;
          const target = cam.worldToScreen(event.dstX, event.dstY);
          ctx.strokeStyle = rgba(COLORS.textMuted, (140 / 255) * life);
          ctx.lineWidth = 1;
          ctx.beginPath();
          ctx.arc(target.x, target.y, 4 + 8 * (1 - life), 0, Math.PI * 2);
          ctx.stroke();
        }
      }
    }
  }

  drawScaleBar() {
    const ctx = this.ctx;
    const cam = this.camera;
    if (cam.scale <= 0) return;
    const step = niceStep(90 / cam.scale);
    const barPixels = step * cam.scale;
    if (!(barPixels > 4) || !Number.isFinite(barPixels)) return;

    const right = this.cssW - 20;
    const bottom = this.cssH - 22;
    const left = right - barPixels;
    ctx.fillStyle = 'rgba(10,10,10,0.75)';
    ctx.beginPath();
    ctx.roundRect(left - 40, bottom - 34, right + 12 - (left - 40), 46, 6);
    ctx.fill();
    ctx.strokeStyle = COLORS.textMuted;
    ctx.lineWidth = 1.6;
    ctx.beginPath();
    ctx.moveTo(left, bottom);
    ctx.lineTo(right, bottom);
    ctx.stroke();
    ctx.lineWidth = 1.4;
    ctx.beginPath();
    ctx.moveTo(left, bottom - 5);
    ctx.lineTo(left, bottom + 4);
    ctx.moveTo(right, bottom - 5);
    ctx.lineTo(right, bottom + 4);
    ctx.stroke();

    const decimals = step < 10 ? 2 : 1;
    let label = step.toFixed(decimals);
    if (label.includes('.')) label = label.replace(/0+$/, '').replace(/\.$/, '');
    label += ' km';
    ctx.font = `11px ${FONT_STACK}`;
    ctx.textAlign = 'center';
    ctx.textBaseline = 'middle';
    ctx.fillStyle = COLORS.textMuted;
    ctx.fillText(label, (left + right) / 2, bottom - 18);
  }

  drawLegend() {
    const ctx = this.ctx;
    const left = 16;
    const bottom = this.cssH - 18;
    if (this.cssH < 120) return;
    ctx.fillStyle = 'rgba(10,10,10,0.72)';
    ctx.beginPath();
    ctx.roundRect(left, bottom - 38, 246, 48, 6);
    ctx.fill();
    ctx.fillStyle = COLORS.sideA;
    ctx.beginPath();
    ctx.arc(left + 14, bottom - 24, 4, 0, Math.PI * 2);
    ctx.fill();
    ctx.fillStyle = COLORS.sideB;
    ctx.beginPath();
    ctx.arc(left + 80, bottom - 24, 4, 0, Math.PI * 2);
    ctx.fill();
    ctx.font = `11px ${FONT_STACK}`;
    ctx.textAlign = 'left';
    ctx.textBaseline = 'middle';
    ctx.fillStyle = COLORS.textMuted;
    ctx.fillText('甲方', left + 24, bottom - 24);
    ctx.fillText('乙方', left + 90, bottom - 24);
    ctx.font = `10px ${FONT_STACK}`;
    ctx.fillStyle = COLORS.textDim;
    ctx.fillText('拖拽平移 · 滚轮缩放', left + 8, bottom - 4);
  }

  renderBattle(snapshot, options = {}) {
    this.beginFrame();
    const cam = this.camera;
    const ships = snapshot.ships || [];
    const fighters = snapshot.fighters || [];
    const missiles = snapshot.missiles || [];
    const now = snapshot.time || 0;

    // 自动适配视野：包含存活舰船、可见战机与飞行中的导弹
    let minX = Infinity, minY = Infinity, maxX = -Infinity, maxY = -Infinity;
    const include = (x, y) => {
      if (x < minX) minX = x;
      if (x > maxX) maxX = x;
      if (y < minY) minY = y;
      if (y > maxY) maxY = y;
    };
    for (const ship of ships) include(ship.x, ship.y);
    for (const fighter of fighters) {
      if (fighter.visible) include(fighter.x, fighter.y);
    }
    if (minX !== Infinity) {
      cam.fitBounds(minX, minY, maxX, maxY, 96);
    }

    if (options.showMissiles !== false) this.drawMissiles(missiles);
    this.drawFighters(fighters);
    this.drawShips(ships);
    this.drawEffects(snapshot.recentEvents, now);
    if (options.showIntercept !== false) this.drawInterceptLines(snapshot.intercepts, now);
    this.drawScaleBar();
    this.drawLegend();
  }
}
