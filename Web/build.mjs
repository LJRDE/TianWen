#!/usr/bin/env node
/**
 * 静态站点数据构建脚本
 * 读取 Docs-文档 下的 Markdown，渲染为 HTML 并生成 Web/data.js。
 * 用法：node Web/build.mjs
 */
import fs from 'node:fs';
import path from 'node:path';
import { fileURLToPath } from 'node:url';

const WEB_DIR = path.dirname(fileURLToPath(import.meta.url));
const ROOT_DIR = path.resolve(WEB_DIR, '..');
const DOCS_DIR = path.join(ROOT_DIR, 'Docs-文档');
const FACTION_DOC_DIR = path.join(DOCS_DIR, '势力信息');
const CHRONICLE_FILE = path.join(DOCS_DIR, '编年史', '历史V0.1.md');
const OVERVIEW_FILE = path.join(FACTION_DOC_DIR, 'README.md');

const FACTION_DEFS = [
  { slug: 'tianwen', dir: '天问集团', name: '天问集团', route: '体系化优势', color: '#f6a723' },
  { slug: 'shenkong', dir: '深空科技', name: '深空科技', route: '体系化优势 · 防御专精', color: '#38bdf8' },
  { slug: 'flvaether', dir: 'Flvaether家族', name: 'Flvaether 家族', route: '重工重甲 · 外镇精工', color: '#b8c4d9' },
  { slug: 'mit', dir: 'MIT公约', name: 'MIT 公约', route: '顶尖技术研发', color: '#b482ff' },
  { slug: 'shihuangzhe', dir: '拾荒者', name: '拾荒者', route: '非标混装', color: '#fb7185' },
  { slug: 'shenpanzhe', dir: '审判者委员会', name: '审判者委员会', route: '特许代工与跨港仲裁', color: '#eab308' },
  { slug: 'yinghuo', dir: '荧惑船政', name: '荧惑船政', route: '重工重甲 · 火星船政', color: '#fb923c' },
  { slug: 'keyibo', dir: '柯伊伯矿业', name: '柯伊伯矿业', route: '工程船军改', color: '#2dd4bf' },
  { slug: 'mulu', dir: '暮陆诸城', name: '暮陆诸城', route: '比邻星抗耀斑路线', color: '#ef4444' },
];

/* ------------------------------------------------------------------ */
/* 路径 -> 站内路由映射（用于重写 Markdown 内部链接）                    */
/* ------------------------------------------------------------------ */
const routeMap = new Map();
routeMap.set(path.resolve(OVERVIEW_FILE), '#/factions');
routeMap.set(path.resolve(CHRONICLE_FILE), '#/chronicle');
for (const def of FACTION_DEFS) {
  const file = path.join(FACTION_DOC_DIR, def.dir, '势力信息.md');
  routeMap.set(path.resolve(file), `#/faction/${def.slug}`);
}

function escapeHtml(s) {
  return String(s)
    .replace(/&/g, '&amp;')
    .replace(/</g, '&lt;')
    .replace(/>/g, '&gt;')
    .replace(/"/g, '&quot;');
}

function rewriteHref(href, filePath) {
  if (!href) return { href: '#', external: false };
  if (/^(https?:)?\/\//i.test(href) || /^mailto:/i.test(href)) {
    return { href, external: true };
  }
  if (href.startsWith('#')) return { href, external: false };
  const [filePart, anchor] = href.split('#');
  if (filePart.endsWith('.md')) {
    const resolved = path.resolve(path.dirname(filePath), decodeURIComponent(filePart));
    if (routeMap.has(resolved)) {
      return { href: routeMap.get(resolved) + (anchor ? '' : ''), external: false };
    }
    return { href: '#/home', external: false };
  }
  if (href === '/factions') return { href: '#/factions', external: false };
  if (href.startsWith('/')) return { plain: true, text: href };
  return { href, external: false };
}

function renderInline(text, filePath) {
  const codes = [];
  let s = text.replace(/`([^`]+)`/g, (_, code) => {
    codes.push(code);
    return `\u0000${codes.length - 1}\u0000`;
  });

  s = s.replace(/&/g, '&amp;').replace(/</g, '&lt;').replace(/>/g, '&gt;').replace(/"/g, '&quot;');

  s = s.replace(/\[([^\]]+)\]\(([^)\s]+)\)/g, (_, label, href) => {
    const target = rewriteHref(href, filePath);
    if (target.plain) {
      return `<span class="plain-ref" title="${target.text}">${label}</span>`;
    }
    const ext = target.external ? ' target="_blank" rel="noopener noreferrer"' : '';
    return `<a href="${escapeHtml(target.href)}"${ext}>${label}</a>`;
  });

  s = s.replace(/\*\*([^*]+?)\*\*/g, '<strong>$1</strong>');

  s = s.replace(/\u0000(\d+)\u0000/g, (_, i) => `<code>${escapeHtml(codes[Number(i)])}</code>`);
  return s;
}

function stripInline(raw) {
  return String(raw)
    .replace(/`([^`]*)`/g, '$1')
    .replace(/\*\*([^*]+)\*\*/g, '$1')
    .replace(/\[([^\]]+)\]\([^)]+\)/g, '$1')
    .trim();
}

function splitTableRow(line) {
  let s = line.trim();
  if (s.startsWith('|')) s = s.slice(1);
  if (s.endsWith('|')) s = s.slice(0, -1);
  return s.split('|').map((cell) => cell.trim());
}

/**
 * 轻量 Markdown -> HTML 渲染器
 * 支持文档中实际用到的语法：标题、段落、硬换行、引用、表格、有序/无序列表、
 * 分隔线、行内代码、粗体、链接。
 */
function renderMarkdown(markdown, filePath) {
  const lines = markdown.replace(/^\uFEFF/, '').replace(/\r\n?/g, '\n').split('\n');
  const html = [];
  const toc = [];
  let headingCounter = 0;
  let title = '';
  let firstHeadingSkipped = false;
  let i = 0;

  const isBlank = (l) => /^\s*$/.test(l);
  const isHeading = (l) => /^(#{1,6})\s+/.test(l);
  const isHr = (l) => /^\s*(-{3,}|\*{3,}|_{3,})\s*$/.test(l);
  const isUl = (l) => /^\s*[-*+]\s+/.test(l) && !isHr(l);
  const isOl = (l) => /^\s*\d+\.\s+/.test(l);
  const isQuote = (l) => /^\s*>/.test(l);
  const isTableSep = (l) => /^\s*\|?\s*:?-{2,}:?\s*(\|\s*:?-{2,}:?\s*)+\|?\s*$/.test(l);
  const isTableStart = (idx) =>
    idx + 1 < lines.length && lines[idx].includes('|') && isTableSep(lines[idx + 1]);

  const hardBreak = (s) => s.replace(/ {2,}\n/g, '<br>\n');

  while (i < lines.length) {
    const line = lines[i];

    if (isBlank(line)) {
      i++;
      continue;
    }

    // 标题
    let m = line.match(/^(#{1,6})\s+(.*?)\s*#*\s*$/);
    if (m) {
      const level = m[1].length;
      const raw = m[2];
      if (level === 1 && !firstHeadingSkipped) {
        title = stripInline(raw);
        firstHeadingSkipped = true;
        i++;
        continue;
      }
      firstHeadingSkipped = true;
      headingCounter++;
      const id = `sec-${headingCounter}`;
      const text = stripInline(raw);
      if (level >= 2 && level <= 4) toc.push({ id, text, level });
      html.push(`<h${level} id="${id}">${renderInline(raw, filePath)}</h${level}>`);
      i++;
      continue;
    }

    if (isHr(line)) {
      html.push('<hr>');
      i++;
      continue;
    }

    // 引用块
    if (isQuote(line)) {
      const quoteLines = [];
      while (i < lines.length && isQuote(lines[i])) {
        quoteLines.push(lines[i].replace(/^\s*>\s?/, ''));
        i++;
      }
      const groups = [];
      let current = [];
      for (const q of quoteLines) {
        if (/^\s*$/.test(q)) {
          if (current.length) {
            groups.push(current);
            current = [];
          }
        } else {
          current.push(q);
        }
      }
      if (current.length) groups.push(current);
      const inner = groups
        .map((g) => {
          const text = g.join('\n').replace(/[ \t]+$/, '');
          return `<p>${hardBreak(renderInline(text, filePath))}</p>`;
        })
        .join('\n');
      html.push(`<blockquote>${inner}</blockquote>`);
      continue;
    }

    // 表格
    if (isTableStart(i)) {
      const headers = splitTableRow(lines[i]);
      const aligns = splitTableRow(lines[i + 1]).map((cell) => {
        const left = cell.startsWith(':');
        const right = cell.endsWith(':');
        if (left && right) return 'center';
        if (right) return 'right';
        if (left) return 'left';
        return '';
      });
      i += 2;
      const rows = [];
      while (i < lines.length && !isBlank(lines[i]) && lines[i].includes('|')) {
        rows.push(splitTableRow(lines[i]));
        i++;
      }
      const alignAttr = (idx) => (aligns[idx] ? ` style="text-align:${aligns[idx]}"` : '');
      let table = '<div class="table-wrap"><table><thead><tr>';
      headers.forEach((cell, idx) => {
        table += `<th${alignAttr(idx)}>${renderInline(cell, filePath)}</th>`;
      });
      table += '</tr></thead><tbody>';
      for (const row of rows) {
        table += '<tr>';
        headers.forEach((_, idx) => {
          table += `<td${alignAttr(idx)}>${renderInline(row[idx] ?? '', filePath)}</td>`;
        });
        table += '</tr>';
      }
      table += '</tbody></table></div>';
      html.push(table);
      continue;
    }

    // 无序列表
    if (isUl(line)) {
      const items = [];
      while (i < lines.length && isUl(lines[i])) {
        const mm = lines[i].match(/^\s*[-*+]\s+(.*)$/);
        items.push(`<li>${renderInline((mm[1] || '').replace(/[ \t]+$/, ''), filePath)}</li>`);
        i++;
      }
      html.push(`<ul>${items.join('')}</ul>`);
      continue;
    }

    // 有序列表
    if (isOl(line)) {
      const items = [];
      while (i < lines.length && isOl(lines[i])) {
        const mm = lines[i].match(/^\s*\d+\.\s+(.*)$/);
        items.push(`<li>${renderInline((mm[1] || '').replace(/[ \t]+$/, ''), filePath)}</li>`);
        i++;
      }
      html.push(`<ol>${items.join('')}</ol>`);
      continue;
    }

    // 段落
    const paragraph = [];
    while (
      i < lines.length &&
      !isBlank(lines[i]) &&
      !isHeading(lines[i]) &&
      !isHr(lines[i]) &&
      !isQuote(lines[i]) &&
      !isUl(lines[i]) &&
      !isOl(lines[i]) &&
      !isTableStart(i)
    ) {
      paragraph.push(lines[i]);
      i++;
    }
    if (paragraph.length) {
      const text = paragraph.join('\n').replace(/[ \t]+$/, '');
      html.push(`<p>${hardBreak(renderInline(text, filePath))}</p>`);
    } else {
      i++;
    }
  }

  return { title, html: html.join('\n'), toc };
}

function extractSummary(markdown) {
  const m = markdown.match(/^-\s*定位：(.+)$/m);
  if (!m) return '';
  return stripInline(m[1]);
}

/* ------------------------------------------------------------------ */
/* 读取与构建                                                          */
/* ------------------------------------------------------------------ */
function readFileSafe(file) {
  if (!fs.existsSync(file)) {
    throw new Error(`找不到文档：${file}`);
  }
  return fs.readFileSync(file, 'utf8');
}

const factions = FACTION_DEFS.map((def) => {
  const file = path.join(FACTION_DOC_DIR, def.dir, '势力信息.md');
  const markdown = readFileSafe(file);
  const parsed = renderMarkdown(markdown, file);
  return {
    slug: def.slug,
    name: def.name,
    route: def.route,
    color: def.color,
    summary: extractSummary(markdown),
    title: parsed.title,
    html: parsed.html,
    toc: parsed.toc,
  };
});

const overviewMarkdown = readFileSafe(OVERVIEW_FILE);
const overviewParsed = renderMarkdown(overviewMarkdown, OVERVIEW_FILE);

const chronicleMarkdown = readFileSafe(CHRONICLE_FILE);
const chronicleParsed = renderMarkdown(chronicleMarkdown, CHRONICLE_FILE);

const data = {
  generatedAt: new Date().toISOString(),
  factions,
  overview: {
    title: overviewParsed.title || '势力总览',
    html: overviewParsed.html,
    toc: overviewParsed.toc,
  },
  chronicle: {
    title: chronicleParsed.title || '双星纪',
    html: chronicleParsed.html,
    toc: chronicleParsed.toc,
  },
};

const outFile = path.join(WEB_DIR, 'data.js');
const output = `/* 本文件由 Web/build.mjs 根据 Docs-文档 自动生成，请勿手动编辑。 */\nwindow.SITE_DATA = ${JSON.stringify(data, null, 1)};\n`;
fs.writeFileSync(outFile, output, 'utf8');

console.log(`已生成 ${path.relative(ROOT_DIR, outFile)}`);
console.log(`  势力：${factions.length} 个`);
console.log(`  编年史目录项：${chronicleParsed.toc.length} 个`);
console.log(`  势力总览目录项：${overviewParsed.toc.length} 个`);
