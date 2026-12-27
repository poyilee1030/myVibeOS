/* 全書配色：色彩＝誰在做事。HW 硬體（CPU、晶片）、BI BIOS、BT 開機程式（stage 1、stage 2）、KR kernel、US ring 3 的程式、FI 檔案與資料；出錯 珊瑚 EX。各章的 scenes.js ＝ prelude.js ＋ body.js（prep0.sh 接起來） */
const HW='#e0875a',BI='#e6a3c8',BT='#e2bd5c',KR='#b49cf0',US='#6fb2ee',FI='#9fb0ad',EX='#f0857b';
const tx=(p,x,y,s,str,col,o={})=>T(p,x,y,s,str,{...mid,style:'fill:'+(col||C.fg),...o});
const lt=(p,x,y,s,str,col,o={})=>T(p,x,y,s,str,{style:'fill:'+(col||C.fg),...o});
const mt=(p,x,y,s,str,col,o={})=>M(p,x,y,s,str,{...mid,style:'fill:'+(col||C.fg),...o});
const bold={'font-weight':700};
const move=(k,x,y)=>k.setAttribute('transform',`translate(${x} ${y})`);
/* 沿著 [秒,x,y] 的路徑移動；第一點之前不顯示 */
const along=(k,t,pts,hide)=>{let i=0;while(i<pts.length-1&&t>=pts[i+1][0])i++;const a=pts[i],b=pts[Math.min(i+1,pts.length-1)],u=b===a?0:ez(t,a[0],b[0]-a[0]);move(k,a[1]+(b[1]-a[1])*u,a[2]+(b[2]-a[2])*u);fade(k,ez(t,pts[0][0]-.3,.3)*(hide?1-ez(t,hide,.4):1))};
const pkt=(p,s,col,w=110)=>{const k=G(p);E('rect',{x:-w/2,y:-26,width:w,height:52,rx:10,fill:col},k);T(k,0,10,26,s,{...mid,style:'fill:#0d1618','font-weight':700});return k};
const badge=(p,x,y,w,s,col)=>{const k=G(p);E('rect',{x:x-w/2,y:y-28,width:w,height:56,rx:28,fill:'#0f1b1c',stroke:col,'stroke-width':3},k);T(k,x,y+10,28,s,{...mid,style:'fill:'+col,'font-weight':700});return k};
const frame=(p,x,y,w,h,s,col,dash)=>{const k=G(p),r=E('rect',{x,y,width:w,height:h,rx:12,fill:'none',stroke:col,'stroke-width':3,...(dash?{'stroke-dasharray':'10 8'}:{})},k);lt(k,x+22,y+42,28,s,col,{'font-weight':700});return{k,r}};
/* 一行置中的說明字（自成一組，方便 show） */
const note=(p,x,y,s,str,col,o={})=>{const k=G(p);tx(k,x,y,s,str,col,{'font-weight':600,...o});return k};
/* 等寬字的方塊 */
const mnode=(p,x,y,w,h,s,col,fs=28,sub)=>{const k=G(p),r=card(k,x,y,w,h,col);mt(k,x+w/2,y+h/2+(sub?-6:fs*.36),fs,s,C.fg,bold);if(sub)tx(k,x+w/2,y+h/2+34,25,sub,C.mut);return{k,r}};

/* 終端機框：L=[[字,提示秒],…]，每行到時間才出現；回傳 t=>{} */
const tlog=(p,x,y,w,h,title,L,fs=26,lh=46)=>{const k=G(p);if(title)lt(k,x,y-16,26,title,C.mut);term(k,x,y,w,h);const R=L.map(([s,a,col],i)=>({e:chars(k,x+28,y+24+lh*(i+.7),fs,s,{style:'fill:'+(col||(s.startsWith('$ ')?'#eaf3ee':'#a9bab5'))}),a}));return t=>{show(k,t,0,.4);R.forEach(r=>fade(r.e,ez(t,r.a,.25)))}};
/* 分界線：上下各一個名字 */
const border=(p,y,a='ring 3',b='ring 0（kernel）',ca=US,cb=KR,x0=120,x1=1800)=>{const k=G(p);P(k,`M${x0},${y} H${x1}`,C.mut,3,{pathLength:null,'stroke-dasharray':'14 12'});lt(k,x0+8,y-16,26,a,ca,bold);lt(k,x0+8,y+38,26,b,cb,bold);return k};
/* 會動的小圓點，沿路徑走 */
const dot=(p,col,r=16)=>{const k=G(p);E('circle',{r:r*1.9,fill:col,'fill-opacity':.22},k);E('circle',{r,fill:col},k);return k};
/* 反白框寫 [行,'子字串']：起訖用算的；全形字佔 1/0.6 格 */
const cells=s=>[...s].reduce((n,ch)=>n+(/[\u2e80-\u9fff\uf900-\ufaff\uff00-\uff60]/.test(ch)?1/.6:1),0);
const hlfix=()=>{for(const k in SPEC)for(const m of SPEC[k].marks||[])m.r=(m.r||[]).map(r=>{if(typeof r[1]!=='string')return r;const l=SPEC[k].lines[r[0]-1],i=l.indexOf(r[1]);if(i<0)throw Error(k+' 找不到 '+r[1]);const a=cells(l.slice(0,i));return[r[0],r[0],a,a+cells(r[1]),r[1]]})};

/* 橫條：從 0 長到 v（比例尺 k px／單位），右邊標數字 */
const hbar=(p,x,y,h,w,col,label,val,lx=-20)=>{const k=G(p);T(k,x+lx,y+h*.68,30,label,{style:'fill:'+C.fg,'text-anchor':'end','font-weight':600});const r=E('rect',{x,y,width:0,height:h,rx:5,fill:col},k);const v=lt(k,x+18,y+h*.68,30,val,col,bold);return{k,r,v,up:u=>{set(r,{width:Math.max(1,w*u)});v.setAttribute('x',x+w*u+16);fade(v,cl(u*3-2))}}};
/* 打叉、打勾 */
const cross=(p,x,y,s=26,col=C.bad)=>{const k=G(p);P(k,`M${x-s},${y-s} L${x+s},${y+s} M${x+s},${y-s} L${x-s},${y+s}`,col,9);return k};
const tick=(p,x,y,s=26,col=C.ok)=>{const k=G(p);P(k,`M${x-s},${y} L${x-s*.25},${y+s*.75} L${x+s},${y-s*.75}`,col,9);return k};

/* 收尾場：四張卡 [標題,小字,色,提示]，加下一章（提示 n、z） */
const ending=(g,c,L,next,ask)=>{const K=L.map(([a,b,col,cu],i)=>{const x=120+(i%2)*860,y=180+Math.floor(i/2)*260,k=G(g);card(k,x,y,820,215,col);tx(k,x+410,y+90,38,a,col,bold);tx(k,x+410,y+155,30,b,C.fg);return{k,cu}});const nx=G(g);card(nx,120,740,1680,150,C.cop);tx(nx,960,805,38,next,C.cop,bold);const op=tx(nx,960,858,30,ask,C.fg);return t=>{K.forEach(o=>show(o.k,t,c[o.cu]));show(nx,t,c.n);fade(op,ez(t,c.z,.4))}};
/* 依提示換字的一行：L=[[秒,字,色],…]，取最後一個已到的 */
const swap=(e,t,L)=>{let s=null;for(const x of L)if(t>=x[0])s=x;e.textContent=s?s[1]:'';if(s&&s[2])e.style.fill=s[2]};
/* dia：用清單畫一場。每項 [種類, 提示, …, {h:'提示'} 可省略＝那時淡出]；提示寫 'a'、'a+1.2'、秒數；打錯提示會報錯（audit 看得到）
   n 方塊(x,y,w,h,標題,小字,色,字級)　M 等寬方塊　a 箭頭(x1,y1,x2,y2,色)　- 線(x1,y1,x2,y2,色,虛線)　t 置中字(x,y,級,字,色)　l 靠左字　m 等寬置中　c 等寬靠左　b 膠囊(x,y,寬,字,色)
   f 虛線框(x,y,w,h,字,色)　r 實心條(x,y,w,h,色)　h 描邊框(x,y,w,h,色)　x 叉(x,y,大小)　v 勾　T 終端機底(x,y,w,h)　C 框住等寬字裡的子字串(x,y,字級,整行,子字串,色)　p 折線(d,色,粗)　d 移動的點或標籤(色,[[提示,x,y],…],字,寬) */
const dia=(g,c,L,more)=>{const at=q=>{if(typeof q==='number')return q;const[a,b]=q.split('+');if(c[a]===undefined)throw Error('沒有提示 '+q);return c[a]+(+b||0)};
 const R=L.map(it=>{let[k,q,...z]=it;const o=typeof z.at(-1)==='object'&&!Array.isArray(z.at(-1))?z.pop():{};const w=G(g),u={k:w,h:o.h!=null?at(o.h):null};
  if(k==='d'){const[pts,s,wd]=z;const e=s?pkt(w,s,q,wd||110):dot(w,q,14);return{...u,mv:e,P:pts.map(([a,x,y])=>[at(a),x,y])}}
  u.a=at(q);const F={
  n:(x,y,W,H,a,b,col,fs)=>node(w,x,y,W,H,a,b,col,fs||32),M:(x,y,W,H,a,b,col,fs)=>mnode(w,x,y,W,H,a,col,fs||28,b),
  a:(x1,y1,x2,y2,col)=>arrow(w,x1,y1,x2,y2,col||C.mut,6),'-':(x1,y1,x2,y2,col,ds)=>P(w,`M${x1},${y1} L${x2},${y2}`,col||C.mut,4,{pathLength:null,...(ds?{'stroke-dasharray':'12 10'}:{})}),
  t:(x,y,s,a,col)=>a.split('\n').forEach((q,i)=>tx(w,x,y+i*s*1.4,s,q,col,s>31?bold:{})),l:(x,y,s,a,col)=>a.split('\n').forEach((q,i)=>lt(w,x,y+i*s*1.4,s,q,col,s>31?bold:{})),
  m:(x,y,s,a,col)=>mt(w,x,y,s,a,col),c:(x,y,s,a,col)=>a.split('\n').forEach((q,i)=>chars(w,x,y+i*s*1.55,s,q,{style:'fill:'+(col||C.fg)})),
  b:(x,y,W,a,col)=>badge(w,x,y,W,a,col||C.cop),f:(x,y,W,H,a,col)=>frame(w,x,y,W,H,a,col||C.mut,1),r:(x,y,W,H,col)=>E('rect',{x,y,width:W,height:H,rx:6,fill:col},w),
  h:(x,y,W,H,col)=>E('rect',{x,y,width:W,height:H,rx:8,fill:col||C.cop,'fill-opacity':.16,stroke:col||C.cop,'stroke-width':4},w),x:(x,y,s)=>cross(w,x,y,s||26),v:(x,y,s)=>tick(w,x,y,s||26),
  C:(x,y,s,a,sub,col)=>{const i=a.indexOf(sub);if(i<0)throw Error('C 找不到 '+sub);const u=s*.6,X=x+cells(a.slice(0,i))*u;E('rect',{x:X-6,y:y-s*.95,width:cells(sub)*u+12,height:s*1.3,rx:6,fill:col||C.cop,'fill-opacity':.2,stroke:col||C.cop,'stroke-width':3},w)},
  T:(x,y,W,H)=>term(w,x,y,W,H),p:(d,col,W)=>P(w,d,col||C.mut,W||5,{pathLength:null})}[k];if(!F)throw Error('dia 沒有 '+k);F(...z);return u});
 return t=>{R.forEach(o=>{if(o.mv)along(o.mv,t,o.P,o.h);else{show(o.k,t,o.a,.4);if(o.h!=null)o.k.setAttribute('opacity',ez(t,o.a,.4)*(1-ez(t,o.h-.1,.35)))}});if(more)more(t)}};
