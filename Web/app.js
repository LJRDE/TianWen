(function () {
  'use strict';

  const DATA = window.SITE_DATA;
  const contentEl = document.getElementById('content');

  if (!DATA) {
    contentEl.innerHTML =
      '<div class="page"><div class="empty-state">站点数据加载失败：请先运行 <code>node Web/build.mjs</code> 生成 <code>data.js</code>。</div></div>';
    return;
  }

  const sidebar = document.getElementById('sidebar');
  const overlay = document.getElementById('overlay');
  const crumbsEl = document.getElementById('crumbs');
  const progressBar = document.getElementById('progressBar');
  const toTopBtn = document.getElementById('toTop');
  const factionNavEl = document.getElementById('factionNav');
  const menuBtn = document.getElementById('menuBtn');
  const sidebarClose = document.getElementById('sidebarClose');

  const factionBySlug = new Map(DATA.factions.map((f) => [f.slug, f]));
  const factionIndex = new Map(DATA.factions.map((f, i) => [f.slug, i]));

  const VOLUMES = [
    { no: '卷一', tocKey: '第一卷', title: '舰政兴起', era: '2182—2267', desc: '量产护卫舰、护航体系与早期制度成形' },
    { no: '卷二', tocKey: '第二卷', title: '船团与列镇', era: '2268—2665', desc: '先行与南渡船团启程、联邦建立与外镇冲突' },
    { no: '卷三', tocKey: '第三卷', title: '双星形成', era: '2666—2922', desc: '先行船团抵岸、复序舰队启程、暮陆秩序成形' },
    { no: '卷四', tocKey: '第四卷', title: '抵岸者与迟到舰队', era: '2923—3051', desc: '南渡抵岸、三类居民危机与旧令战争' },
    { no: '卷五', tocKey: '第五卷', title: '异步共约', era: '3052—3060', desc: '《双星异步公约》与双星秩序定型' },
  ];

  let pendingScrollText = null;
  let tocLinks = [];
  let tocHeadings = [];
  let lastRouteKey = null;

  function escapeHtml(s) {
    return String(s)
      .replace(/&/g, '&amp;')
      .replace(/</g, '&lt;')
      .replace(/>/g, '&gt;')
      .replace(/"/g, '&quot;')
      .replace(/'/g, '&#39;');
  }

  /* ----------------------------- 侧边栏 ----------------------------- */

  DATA.factions.forEach((f) => {
    const a = document.createElement('a');
    a.className = 'nav-item faction-item';
    a.href = `#/faction/${f.slug}`;
    a.dataset.nav = `faction/${f.slug}`;
    a.style.setProperty('--item-accent', f.color);
    a.innerHTML = `<span class="nav-dot"></span><span class="nav-name">${escapeHtml(f.name)}</span>`;
    factionNavEl.appendChild(a);
  });

  function setActiveNav(route) {
    const key = route.name === 'faction' ? `faction/${route.slug}` : route.name;
    document.querySelectorAll('.nav-item').forEach((a) => {
      a.classList.toggle('active', a.dataset.nav === key);
    });
  }

  /* ----------------------------- 首页 ------------------------------- */

  function renderHome() {
    const factionCards = DATA.factions
      .map(
        (f) => `
      <a class="faction-card" href="#/faction/${f.slug}" style="--accent:${f.color}">
        <div class="faction-card-top">
          <span class="route-tag">${escapeHtml(f.route)}</span>
          <span class="card-arrow" aria-hidden="true">→</span>
        </div>
        <h3>${escapeHtml(f.name)}</h3>
        <p>${escapeHtml(f.summary)}</p>
      </a>`
      )
      .join('');

    const volumeCards = VOLUMES.map(
      (v) => `
      <button type="button" class="volume-card" data-volume="${v.tocKey}">
        <span class="volume-top"><span class="volume-no">${v.no}</span><span class="volume-era">${v.era}</span></span>
        <strong class="volume-title">${v.title}</strong>
        <span class="volume-desc">${v.desc}</span>
        <span class="volume-go" aria-hidden="true">阅读 →</span>
      </button>`
    ).join('');

    return `
      <div class="page home-page">
        <section class="hero">
          <div class="hero-deco" aria-hidden="true">
            <span class="hero-star hero-star-sun"></span>
            <span class="hero-star hero-star-proxima"></span>
            <span class="hero-orbit"></span>
          </div>
          <div class="hero-content">
            <div class="eyebrow">WENJIANG · TIANWEN ARCHIVE</div>
            <h1>双星纪</h1>
            <p class="hero-sub">太阳系—比邻星系时期架空设定与编年史。政令以光速追赶舰队，舰队以数百年追赶政令——共同文明可以没有共同现在。</p>
            <div class="hero-actions">
              <a class="btn btn-primary" href="#/chronicle">阅读编年史 <span aria-hidden="true">→</span></a>
              <a class="btn btn-ghost" href="#/factions">浏览势力总览</a>
            </div>
          </div>
          <div class="hero-stats">
            <div class="stat"><b>4.246</b><span>光年 · 双星距离</span></div>
            <div class="stat"><b>2182—3060</b><span>公元纪年跨度</span></div>
            <div class="stat"><b>09</b><span>主要势力</span></div>
            <div class="stat"><b>05</b><span>编年史卷目</span></div>
          </div>
        </section>

        <section class="home-section">
          <div class="section-head">
            <div>
              <span class="section-label">CHRONICLE</span>
              <h2>五卷编年史</h2>
            </div>
            <a class="section-link" href="#/chronicle">查看全文 →</a>
          </div>
          <div class="volume-grid">${volumeCards}</div>
        </section>

        <section class="home-section">
          <div class="section-head">
            <div>
              <span class="section-label">FACTIONS</span>
              <h2>九大势力</h2>
            </div>
            <a class="section-link" href="#/factions">势力总览 →</a>
          </div>
          <div class="faction-grid">${factionCards}</div>
        </section>

        <section class="home-quote">
          <p>“光邮可以更改会盟决议，不能替在航者重新出生。”</p>
          <span>—— 双星时代法律格言</span>
        </section>
      </div>`;
  }

  /* ----------------------------- 文档页 ----------------------------- */

  function splitTitle(title) {
    const idx = title.indexOf('：');
    if (idx === -1) return { main: title, sub: '' };
    return { main: title.slice(0, idx), sub: title.slice(idx + 1) };
  }

  function renderDocPage({ headerHtml, html, toc, articleClass = '', pagerHtml = '', withToc = false }) {
    const useToc = withToc && toc && toc.length >= 2;
    const tocRail = useToc
      ? `<aside class="toc-rail" aria-label="本页目录">
          <div class="toc-title">本页目录</div>
          <nav class="toc-nav">${toc
            .map(
              (item) =>
                `<a class="toc-link level-${item.level}" href="#${item.id}" data-anchor="${item.id}">${escapeHtml(item.text)}</a>`
            )
            .join('')}</nav>
        </aside>`
      : '';
    return `<div class="page doc-page ${useToc ? 'with-toc' : ''}">
      <div class="doc-main">
        ${headerHtml}
        <article class="markdown ${articleClass}">${html}</article>
        ${pagerHtml}
      </div>
      ${tocRail}
    </div>`;
  }

  function renderChronicle() {
    const page = DATA.chronicle;
    const parts = splitTitle(page.title);
    const header = `<header class="page-header chronicle-header">
      <div class="eyebrow">CHRONICLE · 公元 2182—3060</div>
      <h1>${escapeHtml(parts.main)}</h1>
      <p class="page-sub">${escapeHtml(parts.sub)}</p>
      <div class="meta-chips">
        <span class="chip">五卷编年史</span>
        <span class="chip">九百年跨度</span>
        <span class="chip">异步时代</span>
      </div>
    </header>`;
    return renderDocPage({
      headerHtml: header,
      html: page.html,
      toc: page.toc,
      articleClass: 'chronicle-article',
      withToc: true,
    });
  }

  function renderOverview() {
    const page = DATA.overview;
    const header = `<header class="page-header">
      <div class="eyebrow">FACTIONS · 日域联邦与双星世界</div>
      <h1>${escapeHtml(page.title)}</h1>
      <p class="page-sub">九大势力的定位、工业—技术路线与势力信息索引。</p>
    </header>`;
    return renderDocPage({
      headerHtml: header,
      html: page.html,
      toc: page.toc,
      withToc: true,
    });
  }

  function renderFaction(f) {
    const idx = factionIndex.get(f.slug);
    const n = DATA.factions.length;
    const prev = DATA.factions[(idx - 1 + n) % n];
    const next = DATA.factions[(idx + 1) % n];

    const header = `<header class="page-header faction-header" style="--accent:${f.color}">
      <div class="eyebrow">FACTION · ${escapeHtml(f.route)}</div>
      <div class="faction-title-row">
        <span class="faction-emblem" aria-hidden="true"></span>
        <h1>${escapeHtml(f.name)}</h1>
      </div>
      <p class="page-sub">${escapeHtml(f.summary)}</p>
      <div class="meta-chips">
        <span class="chip chip-accent">${escapeHtml(f.route)}</span>
        <a class="chip chip-link" href="#/factions">← 势力总览</a>
      </div>
    </header>`;

    const pagerHtml = `<nav class="pager" aria-label="势力切换">
      <a class="pager-card" href="#/faction/${prev.slug}" style="--accent:${prev.color}">
        <span class="pager-label">← 上一势力</span>
        <strong>${escapeHtml(prev.name)}</strong>
      </a>
      <a class="pager-card pager-next" href="#/faction/${next.slug}" style="--accent:${next.color}">
        <span class="pager-label">下一势力 →</span>
        <strong>${escapeHtml(next.name)}</strong>
      </a>
    </nav>`;

    return renderDocPage({
      headerHtml: header,
      html: f.html,
      toc: f.toc,
      pagerHtml,
      withToc: false,
    });
  }

  /* ----------------------------- 路由 ------------------------------- */

  function parseHash() {
    const raw = location.hash.replace(/^#\/?/, '');
    const parts = raw
      .split('/')
      .filter(Boolean)
      .map((p) => {
        try {
          return decodeURIComponent(p);
        } catch (_) {
          return p;
        }
      });
    if (parts[0] === 'chronicle') return { name: 'chronicle' };
    if (parts[0] === 'factions') return { name: 'factions' };
    if (parts[0] === 'faction' && parts[1]) return { name: 'faction', slug: parts[1] };
    return { name: 'home' };
  }

  function setCrumbs(route) {
    let html = '';
    if (route.name === 'home') {
      html = '<span class="crumb current">总览</span>';
    } else if (route.name === 'chronicle') {
      html = '<a class="crumb" href="#/home">档案</a><span class="crumb-sep">/</span><span class="crumb current">编年史</span>';
    } else if (route.name === 'factions') {
      html = '<a class="crumb" href="#/home">档案</a><span class="crumb-sep">/</span><span class="crumb current">势力总览</span>';
    } else if (route.name === 'faction') {
      const f = factionBySlug.get(route.slug);
      html = `<a class="crumb" href="#/factions">势力总览</a><span class="crumb-sep">/</span><span class="crumb current">${escapeHtml(f.name)}</span>`;
    }
    crumbsEl.innerHTML = html;
  }

  function renderRoute() {
    let route = parseHash();
    if (route.name === 'faction' && !factionBySlug.has(route.slug)) {
      route = { name: 'home' };
    }

    closeSidebar();
    setActiveNav(route);
    setCrumbs(route);

    if (route.name === 'home') {
      document.title = '天问 · 双星纪设定档案';
      contentEl.innerHTML = renderHome();
    } else if (route.name === 'chronicle') {
      document.title = '编年史 · 天问双星纪';
      contentEl.innerHTML = renderChronicle();
    } else if (route.name === 'factions') {
      document.title = '势力总览 · 天问双星纪';
      contentEl.innerHTML = renderOverview();
    } else if (route.name === 'faction') {
      const f = factionBySlug.get(route.slug);
      document.title = `${f.name} · 天问双星纪`;
      contentEl.innerHTML = renderFaction(f);
    }

    enhanceTimeline();
    initToc();

    const routeKey = route.name === 'faction' ? `faction/${route.slug}` : route.name;
    const isSameRoute = routeKey === lastRouteKey;
    lastRouteKey = routeKey;

    if (pendingScrollText && route.name === 'chronicle') {
      const key = pendingScrollText;
      pendingScrollText = null;
      const item = DATA.chronicle.toc.find((t) => t.text.startsWith(key));
      if (item) scrollToHeading(item.id, false);
    } else if (!isSameRoute) {
      window.scrollTo({ top: 0, left: 0, behavior: 'auto' });
    }

    updateScrollUI();
  }

  /* --------------------------- 编年史卡片 ---------------------------- */

  function enhanceTimeline() {
    contentEl.querySelectorAll('.chronicle-article > p').forEach((p) => {
      const first = p.firstElementChild;
      if (!first || first.tagName !== 'STRONG') return;
      const text = first.textContent;
      const idx = text.indexOf('｜');
      if (idx <= 0) return;
      const date = text.slice(0, idx).trim();
      const title = text.slice(idx + 1).trim();
      first.innerHTML = `<span class="event-date">${escapeHtml(date)}</span><span class="event-title">${escapeHtml(title)}</span>`;
      p.classList.add('timeline-event');
    });
  }

  function scrollToHeading(id, smooth = true) {
    const el = document.getElementById(id);
    if (!el) return;
    el.scrollIntoView({ behavior: smooth ? 'smooth' : 'auto', block: 'start' });
  }

  function scrollToVolume(key) {
    const item = DATA.chronicle.toc.find((t) => t.text.startsWith(key));
    if (item) scrollToHeading(item.id);
  }

  contentEl.addEventListener('click', (e) => {
    const btn = e.target.closest('.volume-card');
    if (!btn) return;
    const key = btn.dataset.volume;
    const route = parseHash();
    if (route.name === 'chronicle') {
      scrollToVolume(key);
    } else {
      pendingScrollText = key;
      if (location.hash === '#/chronicle') {
        renderRoute();
      } else {
        location.hash = '#/chronicle';
      }
    }
  });

  /* ----------------------------- 目录 ------------------------------- */

  function initToc() {
    tocLinks = Array.from(contentEl.querySelectorAll('.toc-link'));
    tocHeadings = tocLinks.map((a) => document.getElementById(a.dataset.anchor)).filter(Boolean);
    tocLinks.forEach((a) => {
      a.addEventListener('click', (e) => {
        e.preventDefault();
        scrollToHeading(a.dataset.anchor);
      });
    });
    updateScrollSpy();
  }

  function updateScrollSpy() {
    if (!tocHeadings.length) return;
    const offset = 120;
    let activeId = tocHeadings[0].id;
    for (const h of tocHeadings) {
      if (h.getBoundingClientRect().top <= offset) activeId = h.id;
      else break;
    }
    const doc = document.documentElement;
    if (window.innerHeight + window.scrollY >= doc.scrollHeight - 4) {
      activeId = tocHeadings[tocHeadings.length - 1].id;
    }
    tocLinks.forEach((a) => a.classList.toggle('active', a.dataset.anchor === activeId));
  }

  /* --------------------------- 侧边栏开关 ---------------------------- */

  function openSidebar() {
    sidebar.classList.add('open');
    overlay.classList.add('show');
    document.body.classList.add('nav-open');
  }

  function closeSidebar() {
    sidebar.classList.remove('open');
    overlay.classList.remove('show');
    document.body.classList.remove('nav-open');
  }

  menuBtn.addEventListener('click', openSidebar);
  sidebarClose.addEventListener('click', closeSidebar);
  overlay.addEventListener('click', closeSidebar);
  document.addEventListener('keydown', (e) => {
    if (e.key === 'Escape') closeSidebar();
  });

  /* --------------------------- 滚动相关 ----------------------------- */

  let scrollTicking = false;

  function updateScrollUI() {
    const doc = document.documentElement;
    const max = doc.scrollHeight - window.innerHeight;
    const progress = max > 0 ? Math.min(1, Math.max(0, window.scrollY / max)) : 0;
    progressBar.style.transform = `scaleX(${progress})`;
    toTopBtn.classList.toggle('show', window.scrollY > 480);
    updateScrollSpy();
  }

  window.addEventListener(
    'scroll',
    () => {
      if (scrollTicking) return;
      scrollTicking = true;
      requestAnimationFrame(() => {
        scrollTicking = false;
        updateScrollUI();
      });
    },
    { passive: true }
  );
  window.addEventListener('resize', updateScrollUI);

  toTopBtn.addEventListener('click', () => {
    window.scrollTo({ top: 0, behavior: 'smooth' });
  });

  window.addEventListener('hashchange', renderRoute);

  renderRoute();
})();
