// 通用格式化与转义工具

export const SIDE_NAMES = ['甲方', '乙方'];

export function escapeHtml(value) {
  return String(value ?? '')
    .replace(/&/g, '&amp;')
    .replace(/</g, '&lt;')
    .replace(/>/g, '&gt;')
    .replace(/"/g, '&quot;')
    .replace(/'/g, '&#39;');
}

// 数字格式化：保留至多 decimals 位小数并去掉末尾 0；无效值返回占位符
export function fmtNum(value, decimals = 1, fallback = '—') {
  if (value === null || value === undefined || value === '') return fallback;
  const n = Number(value);
  if (!Number.isFinite(n)) return fallback;
  let text = n.toFixed(decimals);
  if (text.includes('.')) {
    text = text.replace(/0+$/, '').replace(/\.$/, '');
  }
  return text === '-0' ? '0' : text;
}

// 整数（四舍五入），可带千分位
export function fmtInt(value, fallback = '—') {
  const n = Number(value);
  if (!Number.isFinite(n)) return fallback;
  return Math.round(n).toLocaleString('en-US');
}

export function fmtPercent(value, decimals = 1, fallback = '—') {
  const n = Number(value);
  if (!Number.isFinite(n) || n < 0) return fallback;
  return fmtNum(n, decimals) + '%';
}

export function clamp(v, lo, hi) {
  return v < lo ? lo : (v > hi ? hi : v);
}

export const FORMATION_NAMES = ['方形', '矩形', '圆形'];

// FormationType: 0 Square / 1 Rectangle / 2 Ring
export function formationLabel(type) {
  return FORMATION_NAMES[type] ?? '未知';
}

export const PHASE_NAMES = ['编成中', '演习中', '已暂停', '已结束'];
