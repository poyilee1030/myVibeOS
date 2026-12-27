/* 共用：顏色、畫圖小工具、載入一場、渲染一格、版面檢查。章的內容在 ../<章>/ */
const C={bg:'#0d1618',panel:'#13201f',p2:'#182927',hair:'#2c4243',fg:'#dce6e2',mut:'#92a6a1',cop:'#d99358',ok:'#73cf91',bad:'#f0857b',user:'#6fb2ee',hw:'#e0875a',boot:'#e2bd5c',shell:'#091112'};
const NS='http://www.w3.org/2000/svg', V=document.getElementById('v');
const E=(tag,a,p,txt)=>{const e=document.createElementNS(NS,tag);for(const k in a)e.setAttribute(k,a[k]);if(txt!=null)e.textContent=txt;(p||V).appendChild(e);return e};
const set=(e,a)=>{for(const k in a)e.setAttribute(k,a[k])};
const cl=(x,a=0,b=1)=>Math.min(b,Math.max(a,x));
const ez=(t,a,d=.5)=>{const x=cl((t-a)/d);return x*x*(3-2*x)};
const G=(p)=>E('g',{},p);
const show=(g,t,a,d=.45,dy=14)=>{const k=ez(t,a,d);g.setAttribute('opacity',k);g.setAttribute('transform',`translate(0 ${(1-k)*dy})`)};
const T=(p,x,y,s,txt,o={})=>E('text',{x,y,'font-size':s,...o},p,txt);
const M=(p,x,y,s,txt,o={})=>T(p,x,y,s,txt,{class:'m',...o});
const B=(p,x,y,w,h,o={})=>E('rect',{x,y,width:w,height:h,rx:8,fill:C.p2,stroke:C.hair,'stroke-width':2.5,...o},p);
const P=(p,d,col,w=5,o={})=>E('path',{d,fill:'none',stroke:col,'stroke-width':w,'stroke-linecap':'round','stroke-linejoin':'round',pathLength:1,...o},p);
const draw=(e,t,a,d=.7)=>{const k=ez(t,a,d);set(e,{'stroke-dasharray':'1 1','stroke-dashoffset':1-k,opacity:k>0?1:0})};
const mid={'text-anchor':'middle'};
const term=(p,x,y,w,h)=>{E('rect',{x,y,width:w,height:h,rx:8,fill:C.shell,stroke:'#2f5a3d','stroke-width':2},p);E('rect',{x,y,width:7,height:h,rx:3,fill:C.ok},p)};
const typed=(e,s,t,a,cps=34)=>{const n=Math.floor(cl((t-a)*cps,0,s.length));e.textContent='$ '+s.slice(0,n)+(n<s.length&&t>a-.4?'▌':'')};

const KERN='#b49cf0';
const card=(p,x,y,w,h,col)=>B(p,x,y,w,h,{stroke:col||C.hair});
const chars=(p,x,y,size,s,o={})=>M(p,x,y,size,s,{'xml:space':'preserve',...o,style:'white-space:pre;'+(o.style||'')});
const hash=n=>{let x=Math.imul(n^0x5bd1e995,0x9E3779B1);x^=x>>>15;x=Math.imul(x,0x85EBCA6B);x^=x>>>13;return x>>>0};
/* 常用元件：方塊（標題 + 小字）、箭頭、會亮的 LED（回傳 on=>{}）、整組淡出。掛在 globalThis：章的 scenes.js 可以宣告同名的 const 換成自己的 */
globalThis.node=(p,x,y,w,h,a,b,col,fs=31)=>{const k=G(p),r=card(k,x,y,w,h,col);T(k,x+w/2,y+h/2+(b?-8:fs*.36),fs,a,{...mid,'font-weight':700});if(b)T(k,x+w/2,y+h/2+32,26,b,{...mid,style:'fill:'+C.mut});return{k,r}};
globalThis.arrow=(p,x1,y1,x2,y2,col,w=5)=>{const k=G(p),a=Math.atan2(y2-y1,x2-x1),L=w*3.2,q=d=>`${x2-L*Math.cos(a+d)},${y2-L*Math.sin(a+d)}`;P(k,`M${x1},${y1} L${x2-L*.7*Math.cos(a)},${y2-L*.7*Math.sin(a)}`,col,w);E('path',{d:`M${x2},${y2} L${q(.45)} L${q(-.45)} Z`,fill:col},k);return k};
globalThis.led=(p,x,y,r=90)=>{const gl=E('circle',{cx:x,cy:y,r,fill:'url(#glow)'},p),bd=E('rect',{x:x-24,y:y-15,width:48,height:30,rx:5},p);return on=>{set(gl,{opacity:on?1:0});set(bd,{fill:on?'#d8ffe3':'#2f5a42'})}};
globalThis.fade=(e,v)=>e.setAttribute('opacity',v);
const scenes={};
let CUR,upd,root,sub;
/* 一次只建一場：時間從這一場的 0 秒起算。sceneKey() 給快取用：這一場的內容沒變就不重畫 */
function load(s,parts){V.querySelectorAll(':scope>:not(defs)').forEach(e=>e.remove());CUR=s;E('rect',{width:1920,height:1080,fill:C.bg});root=G();upd=scenes[s.name](root,s.cues,0);
  const h=G();const lb=T(h,120,72,30,STEP,{style:'fill:'+C.cop,'font-weight':700});T(h,120+lb.getComputedTextLength()+24,72,28,s.title,{style:'fill:'+C.mut});
  const dx=76,x0=1794-(parts.length-1)*dx,k=s.part;E('line',{x1:x0,x2:x0+(parts.length-1)*dx,y1:52,y2:52,stroke:C.hair,'stroke-width':5},h);E('line',{x1:x0,x2:x0+k*dx,y1:52,y2:52,stroke:C.cop,'stroke-width':5},h);
  parts.forEach((p,i)=>{E('circle',{cx:x0+i*dx,cy:52,r:9,'stroke-width':4,fill:i<k?C.cop:i===k?C.fg:C.bg,stroke:i<=k?C.cop:C.hair},h);T(h,x0+i*dx,94,24,p,{...mid,style:'fill:'+(i===k?C.fg:i<k?C.cop:C.mut)})});
  sub=T(null,960,1010,46,'',{...mid,'font-weight':500})}
function render(t){let o=CUR.first?1:ez(t,0,.3);o=Math.min(o,CUR.last?1-ez(t,CUR.dur-.7,.6):1-ez(t,CUR.dur-.28,.26));root.setAttribute('opacity',o);upd(t);let s='';for(const [a,x] of CUR.subs)if(t>=a-.05)s=x;if(t>CUR.end+.3)s='';sub.textContent=s}
const sceneKey=n=>typeof SPEC!=='undefined'&&SPEC[n]?JSON.stringify(SPEC[n])+TPL[SPEC[n].t]:String(scenes[n]);
/* 版面檢查：看得見的文字有沒有互相重疊、超出畫面或超出程式碼框 */
function audit(){const L=[];const vis=e=>{let o=1;for(let n=e;n&&n!==V;n=n.parentNode){if(n.tagName==='svg')return 0;o*=+(n.getAttribute('opacity')??1)}return o};
  const R=[...root.querySelectorAll('text')].filter(e=>e.textContent.trim()&&vis(e)>.4).map(e=>{const r=e.getBoundingClientRect(),f=+e.getAttribute('font-size')||20;return{s:e.textContent.trim().slice(0,30),x:r.x,y:r.y+r.height/2-f*.42,r:r.right,b:r.y+r.height/2+f*.42,p:+e.getAttribute('data-panel')||0}});
  R.forEach((a,i)=>{if(a.x<60||a.r>1862||a.b>950||a.y<98)L.push('超出畫面 '+a.s+` x=${a.x|0}..${a.r|0} y=${a.y|0}..${a.b|0}`);if(a.p&&a.r>a.p-8)L.push('超出程式碼框 '+a.s);for(let j=i+1;j<R.length;j++){const b=R[j],w=Math.min(a.r,b.r)-Math.max(a.x,b.x),h=Math.min(a.b,b.b)-Math.max(a.y,b.y);if(w>5&&h>5)L.push(`重疊 「${a.s}」×「${b.s}」`)}});
  root.querySelectorAll('rect').forEach(e=>{if(vis(e)<.4)return;const r=e.getBoundingClientRect();if(r.width&&(r.x<40||r.right>1880||r.bottom>962))L.push(`方塊超出畫面 x=${r.x|0}..${r.right|0} y=${r.y|0}..${r.bottom|0}`)});
  const q=sub.getBoundingClientRect();if(q.width>1800)L.push('字幕太長 '+sub.textContent);return L}

/* 旁白裡的提示和版型用到的提示要互相對得上 */
function cueCheck(n){const L=[],c=CUR.cues,sp=typeof SPEC!=='undefined'&&SPEC[n];if(!sp){if(!scenes[n])L.push('沒有這一場的畫面');return L}
  const used=new Set();const w=o=>{if(Array.isArray(o))o.forEach(w);else if(o&&typeof o==='object'){if(typeof o.cue==='string')used.add(o.cue);Object.values(o).forEach(w)}};w(sp);if(sp.t==='qa')['c','r','b','x'].forEach(x=>{if(sp[x])used.add(x)});if(sp.t==='errata')['w','x','r',...(sp.why?['e']:[])].forEach(x=>used.add(x));if(sp.t==='quiz')(sp.a||[]).forEach(a=>used.add(a[0]));
  used.forEach(x=>{if(!(x in c))L.push('版型用了旁白沒有的提示 '+x)});return L}
