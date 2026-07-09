#!/usr/bin/env node
/*
 * md2html.cjs — 把 docs/stepN-detail.md 轉成深色主題、自包含(單檔、無外部資源)的 HTML。
 *
 * 產出:
 *   docs/stepN-detail.html   (每份教學文件,含上一步/下一步導覽)
 *   docs/index.html          (目錄頁,列出所有 step)
 *
 * 相依套件(不進版控,用時再裝):
 *   npm install --no-save marked highlight.js
 *
 * 用法(在 repo 根目錄):
 *   node scripts/md2html.cjs
 */
'use strict';

const fs = require('fs');
const path = require('path');
const { Marked } = require('marked');
const hljs = require('highlight.js');

const ROOT = path.join(__dirname, '..');
const DOCS = path.join(ROOT, 'docs');

/* ---------- Markdown 轉換設定 ---------- */

// 我們的 code fence 語言 → highlight.js 語言名
const LANG_MAP = { asm: 'x86asm' }; // GAS 語法借用 x86asm,著色不完美但堪用;ld 無對應、走 plain

function escapeHtml(s) {
  return s.replace(/&/g, '&amp;').replace(/</g, '&lt;')
          .replace(/>/g, '&gt;').replace(/"/g, '&quot;');
}

// GitHub 風格 slug(保留中日韓字元),同頁重複時加 -1、-2…
function makeSlugger() {
  const used = new Map();
  return (raw) => {
    let s = raw.trim().toLowerCase()
      .replace(/[`*_~]/g, '')
      .replace(/[^\p{L}\p{N}\s-]/gu, '')
      .replace(/\s+/g, '-');
    const n = used.get(s) ?? 0;
    used.set(s, n + 1);
    return n === 0 ? s : `${s}-${n}`;
  };
}

function newMarked() {
  const slugger = makeSlugger();
  const m = new Marked({ gfm: true });
  m.use({
    renderer: {
      heading(token) {
        const id = slugger(token.text);
        const inner = this.parser.parseInline(token.tokens);
        return `<h${token.depth} id="${id}">${inner}</h${token.depth}>\n`;
      },
      code(token) {
        const lang = (token.lang || '').trim().split(/\s+/)[0];
        const hlLang = LANG_MAP[lang] || lang;
        const body = (hlLang && hljs.getLanguage(hlLang))
          ? hljs.highlight(token.text, { language: hlLang }).value
          : escapeHtml(token.text);
        const cls = lang ? ` class="language-${escapeHtml(lang)}"` : '';
        return `<pre><code${cls}>${body}\n</code></pre>\n`;
      },
    },
  });
  return m;
}

/* ---------- 深色主題(全部 inline,單檔可離線開啟) ---------- */

const CSS = `
:root{
  --bg:#0d1117; --bg-soft:#161b22; --border:#30363d;
  --fg:#e6edf3; --muted:#9198a1; --accent:#58a6ff; --accent2:#79c0ff;
}
*{box-sizing:border-box}
html{color-scheme:dark}
body{margin:0;background:var(--bg);color:var(--fg);
  font:16px/1.85 system-ui,-apple-system,"Segoe UI",Roboto,
       "Noto Sans TC","PingFang TC","Microsoft JhengHei",sans-serif;
  -webkit-font-smoothing:antialiased}
main{max-width:52rem;margin:0 auto;padding:1rem 1.5rem 3rem}
h1{font-size:1.85rem;line-height:1.4;margin:1.2rem 0 1rem;
   padding-bottom:.6rem;border-bottom:1px solid var(--border)}
h2{font-size:1.4rem;margin:2.4rem 0 .9rem;padding-bottom:.4rem;
   border-bottom:1px solid var(--border)}
h3{font-size:1.12rem;margin:1.8rem 0 .6rem;color:var(--accent2)}
p{margin:.8rem 0}
a{color:var(--accent);text-decoration:none}
a:hover{text-decoration:underline}
strong{color:#fff}
hr{border:none;border-top:1px solid var(--border);margin:2.2rem 0}
ul,ol{padding-left:1.7em;margin:.8rem 0}
li{margin:.3rem 0}
code{font-family:ui-monospace,SFMono-Regular,Menlo,Consolas,"Courier New",monospace;
     font-size:.88em}
:not(pre)>code{background:#2d333b;padding:.12em .4em;border-radius:6px}
pre{background:var(--bg-soft);border:1px solid var(--border);border-radius:8px;
    padding:.9rem 1.1rem;overflow-x:auto;line-height:1.65;margin:1rem 0}
pre code{font-size:.85rem}
blockquote{margin:1rem 0;padding:.55rem 1.1rem;border-left:4px solid var(--accent);
    background:rgba(88,166,255,.07);border-radius:0 8px 8px 0;color:#c9d1d9}
blockquote p{margin:.35rem 0}
table{border-collapse:collapse;margin:1.1rem 0;display:block;
      width:max-content;max-width:100%;overflow-x:auto}
th,td{border:1px solid var(--border);padding:.45rem .85rem}
th{background:var(--bg-soft)}
tr:nth-child(2n) td{background:rgba(110,118,129,.08)}
nav.pagenav{display:flex;justify-content:space-between;gap:1rem;
    font-size:.92rem;color:var(--muted);
    border:1px solid var(--border);border-radius:8px;
    padding:.5rem 1rem;margin:1.2rem 0;background:var(--bg-soft)}
nav.pagenav span{min-width:6rem}
nav.pagenav .next{text-align:right}
nav.pagenav .home{text-align:center}
footer{margin-top:2.5rem;padding-top:1rem;border-top:1px solid var(--border);
    font-size:.85rem;color:var(--muted)}
.toc{list-style:none;padding:0}
.toc li{margin:.9rem 0;padding:.9rem 1.1rem;background:var(--bg-soft);
    border:1px solid var(--border);border-radius:8px}
.toc a{font-size:1.08rem;font-weight:600}
.toc p{margin:.4rem 0 0;font-size:.92rem;color:var(--muted)}
/* highlight.js — GitHub Dark 配色(節選) */
.hljs-comment,.hljs-quote{color:#8b949e}
.hljs-keyword,.hljs-selector-tag,.hljs-doctag{color:#ff7b72}
.hljs-string,.hljs-regexp,.hljs-char.escape_{color:#a5d6ff}
.hljs-number,.hljs-literal{color:#79c0ff}
.hljs-built_in,.hljs-attr,.hljs-attribute,.hljs-operator{color:#79c0ff}
.hljs-title,.hljs-title.function_{color:#d2a8ff}
.hljs-type,.hljs-title.class_,.hljs-variable,.hljs-template-variable{color:#ffa657}
.hljs-meta,.hljs-meta .hljs-keyword{color:#d2a8ff}
.hljs-section,.hljs-name{color:#7ee787}
.hljs-symbol,.hljs-bullet{color:#79c0ff}
.hljs-emphasis{font-style:italic}
.hljs-strong{font-weight:bold}
`;

function pageHtml({ title, nav, body }) {
  return `<!DOCTYPE html>
<html lang="zh-Hant">
<head>
<meta charset="utf-8">
<meta name="viewport" content="width=device-width, initial-scale=1">
<title>${escapeHtml(title)}</title>
<style>${CSS}</style>
</head>
<body>
<main>
${nav}${body}
<footer>${nav}<p>myVibeOS — 本頁由 <code>docs/*.md</code> 產生(<code>scripts/md2html.cjs</code>),深色主題、單檔離線可讀。</p></footer>
</main>
</body>
</html>
`;
}

function navHtml(prev, next) {
  const left  = prev ? `<a href="${prev.html}">← Step ${prev.num}</a>` : '';
  const right = next ? `<a href="${next.html}">Step ${next.num} →</a>` : '';
  return `<nav class="pagenav"><span>${left}</span>` +
         `<span class="home"><a href="index.html">📚 目錄</a></span>` +
         `<span class="next">${right}</span></nav>\n`;
}

/* ---------- 主流程 ---------- */

// 收集 docs/stepN-detail.md,依 step 編號排序
const files = fs.readdirSync(DOCS)
  .map((f) => { const m = f.match(/^step(\d+)-detail\.md$/); return m && { num: +m[1], md: f }; })
  .filter(Boolean)
  .sort((a, b) => a.num - b.num);

if (files.length === 0) { console.error('docs/ 下找不到 stepN-detail.md'); process.exit(1); }

for (const f of files) {
  const src = fs.readFileSync(path.join(DOCS, f.md), 'utf8');
  f.html = f.md.replace(/\.md$/, '.html');
  f.title = (src.match(/^#\s+(.+)$/m) || [, `Step ${f.num}`])[1].trim();
  // 描述 = H1 之後第一個 blockquote(每份文件開頭的「本文詳解…」)
  const quote = src.match(/^#\s.+\n+((?:>.*\n)+)/m);
  f.desc = quote ? quote[1].replace(/^> ?/gm, '').replace(/\n/g, ' ').trim() : '';
  f.body = src;
}

for (let i = 0; i < files.length; i++) {
  const f = files[i];
  const nav = navHtml(files[i - 1], files[i + 1]);
  const body = newMarked().parse(f.body);
  fs.writeFileSync(path.join(DOCS, f.html),
    pageHtml({ title: `${f.title} | myVibeOS`, nav, body }));
  console.log(`✓ docs/${f.html}`);
}

// 目錄頁
{
  const m = newMarked();
  const items = files.map((f) =>
    `<li><a href="${f.html}">${escapeHtml(f.title)}</a>` +
    (f.desc ? `<p>${m.parseInline(f.desc)}</p>` : '') + `</li>`).join('\n');
  const body = `<h1>myVibeOS 教學文件目錄</h1>
<p>從 bootloader 到互動式終端機的逐步詳解。每一個 step 對應一個 PR,路線圖見
repo 根目錄的 <code>ROADMAP.md</code>。</p>
<ol class="toc">
${items}
</ol>`;
  fs.writeFileSync(path.join(DOCS, 'index.html'),
    pageHtml({ title: 'myVibeOS 教學文件目錄', nav: '', body }));
  console.log('✓ docs/index.html');
}
