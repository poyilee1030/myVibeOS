/* 完整版共用版型：listing（程式碼／終端機＋右側編號說明）、table、qa、quiz、fig（教學章原圖＋鏡頭移動） */
const at=(c,k)=>k==null?-9:c[k]; const NUM='①②③④⑤⑥⑦⑧⑨';
const lines=(p,x,y,s,str,lh,o={})=>str.split('\n').map((q,i)=>(o.mono?M:T)(p,x,y+i*lh,s,q,Object.fromEntries(Object.entries(o).filter(([k])=>k!=='mono'))));
const TPL={
listing(g,c,sp){
  const W=sp.w||1060,fs=sp.fs||25,lh=sp.lh||Math.round(fs*1.62),cw=fs*.6,X=120,Y=168,n=sp.lines.length,H=n*lh+44,term=sp.kind!=='code';
  const p=G(g);T(p,X,146,24,sp.title,{style:'fill:'+C.mut});E('rect',{x:X,y:Y,width:W,height:H,rx:8,fill:term?C.shell:'#0f1b1c',stroke:term?'#2f5a3d':C.hair,'stroke-width':2.5},p);
  const hls=G(p);sp.lines.forEach((s,i)=>{const cm=/^\s*(\/\*|#)/.test(s);chars(p,X+28,Y+24+lh*(i+.72),fs,s,{'data-panel':X+W,style:'fill:'+(term?(s.startsWith('$ ')?'#eaf3ee':'#a9bab5'):cm?'#6f8a86':C.fg)})});
  const used={};let ny=Y+6;const nx=X+W+36,ms=sp.marks.map((m,i)=>{const hs=(m.r||[]).map(([a,b,c0,c1])=>E('rect',{x:c0==null?X+3:X+28+c0*cw-6,y:Y+22+lh*(a-1)+lh*.02,width:c0==null?W-6:(c1-c0)*cw+12,height:lh*(b-a+1)*.98,rx:5,fill:C.cop},hls));
    const k=G(g);const r=m.r&&m.r[0];T(k,nx,ny+30,30,NUM[i],{style:'fill:'+C.cop,'font-weight':700});const ds=m.d?m.d.split('\n'):[];const tl=m.n.split('\n');lines(k,nx+44,ny+30,28,m.n,38,{'font-weight':600});ds.forEach((d,j)=>T(k,nx+44,ny+30+tl.length*38+j*34,24,d,{style:'fill:'+C.mut}));ny+=tl.length*38+ds.length*34+(sp.gap??26);
    const bd=r?T(p,X+W-34-36*(used[r[0]]=(used[r[0]]??-1)+1),Y+24+lh*(r[0]-1+.74),26,NUM[i],{style:'fill:'+C.cop,'font-weight':700}):null;return{hs,k,bd,a:at(c,m.cue)}});
  return t=>{show(p,t,0,.4);let cur=-1;ms.forEach((m,i)=>{if(t>=m.a+.05)cur=i});ms.forEach((m,i)=>{show(m.k,t,m.a+.15,.35);const v=ez(t,m.a+.05,.3);m.hs.forEach(h=>set(h,{'fill-opacity':v*(i===cur?.3:.09)}));if(m.bd)set(m.bd,{opacity:v})})}
},
table(g,c,sp){
  const fs=sp.fs||30,y0=sp.y||236,rh=sp.rh||104,x0=120,W=1680;const h=G(g);if(sp.title)T(h,x0,sp.ty||170,34,sp.title,{'font-weight':600});
  if(sp.cols[0][1]!==undefined)sp.cols.forEach(([x,s])=>T(h,x,y0-18,25,s||'',{style:'fill:'+C.mut}));
  let y=y0;const rs=sp.rows.map(r=>{const k=G(g),H=r.h||rh;const b=E('rect',{x:x0,y,width:W,height:H-12,rx:8,fill:C.p2,stroke:C.hair,'stroke-width':2.5},k);
    r.cells.forEach((s,i)=>{const L=s.split('\n'),lh=fs*1.36,cy=y+(H-12)/2-(L.length-1)*lh/2+fs*.36;const col=(r.colors||[])[i]||(i?C.fg:C.cop);lines(k,sp.cols[i][0],cy,i?fs:fs+1,s,lh,{mono:(sp.mono||[]).includes(i),style:'fill:'+col,'font-weight':i?400:600})});y+=H;return{k,b,a:at(c,r.cue)}});
  const ft=sp.foot?G(g):null;if(ft)T(ft,960,sp.foot.y||y+44,30,sp.foot.s,{...mid,style:'fill:'+C.cop});
  return t=>{show(h,t,0,.4);let cur=-1;rs.forEach((r,i)=>{if(t>=r.a)cur=i});rs.forEach((r,i)=>{show(r.k,t,r.a-.05,.4);set(r.b,{stroke:i===cur?C.cop:C.hair,'stroke-width':i===cur?4:2.5})});if(ft)show(ft,t,at(c,sp.foot.cue))}
},
qa(g,c,sp){
  const q=G(g);T(q,120,186,27,(sp.tag||'面試題')+' '+sp.n+' / '+(sp.of||5),{style:'fill:'+C.cop,'font-weight':600});lines(q,120,256,46,sp.q,62,{'font-weight':700});
  const y0=256+sp.q.split('\n').length*62;let y=y0;const R=[['結論',C.ok,sp.c,'c'],['理由',C.user,sp.r,'r'],['邊界',C.boot,sp.b,'b'],['對照',KERN,sp.x,'x']].filter(r=>r[2]).map(([n,col,s,k])=>{const L=s.split('\n').length,h=54+L*48,e=G(g);E('rect',{x:120,y,width:1680,height:h,rx:8,fill:C.p2,stroke:C.hair,'stroke-width':2},e);E('rect',{x:120,y,width:9,height:h,rx:4,fill:col},e);T(e,160,y+58,33,n,{'font-weight':700,style:'fill:'+col});lines(e,280,y+58,33,s,48);y+=h+22;return{e,a:c[k]}});
  return t=>{show(q,t,0,.4);R.forEach(o=>show(o.e,t,o.a-.05))}
},
quiz(g,c,sp){
  const q=G(g);T(q,120,206,27,(sp.tag||'自我測驗')+' '+sp.n+' / '+(sp.of||5),{style:'fill:'+C.cop,'font-weight':600});lines(q,120,290,48,sp.q,68,{'font-weight':700});const y=290+sp.q.split('\n').length*68+20;
  const w=G(g);T(w,120,y+30,29,'先想一下',{style:'fill:'+C.mut});E('rect',{x:280,y:y+10,width:1520,height:22,rx:11,fill:C.p2},w);const bar=E('rect',{x:280,y:y+10,height:22,rx:11,fill:C.cop},w);
  const A=(sp.a||[]).map(([k,s,d],i)=>{const e=G(g),yy=y+(sp.dy||0)+i*170;E('rect',{x:120,y:yy,width:1680,height:146,rx:8,fill:C.p2,stroke:C.ok,'stroke-width':3},e);T(e,160,yy+62,37,s,{'font-weight':600});T(e,160,yy+114,28,d,{style:'fill:'+C.mut});return{e,a:c[k]}});
  return t=>{show(q,t,at(c,sp.first||'q')-.1);const k=cl((t-c.p0)/(c.p1-c.p0));w.setAttribute('opacity',ez(t,c.p0,.3)*(1-ez(t,c.p1-.05,.25)));set(bar,{width:1520*(1-k)});A.forEach(o=>show(o.e,t,o.a+.1))}
},
/* 勘誤：章裡的原句（紅，念到 x 時劃掉）→ 正確的說法（綠）→ 根據。原句由 check_src.py 和 DOC 比對 */
errata(g,c,sp){
  const h=G(g);T(h,120,196,30,'教學章勘誤　'+sp.where,{style:'fill:'+C.bad,'font-weight':600});
  let y=236;const row=(n,col,s,mono)=>{const L=s.split('\n'),H=62+L.length*56,k=G(g);E('rect',{x:120,y,width:1680,height:H,rx:8,fill:C.p2,stroke:C.hair,'stroke-width':2},k);E('rect',{x:120,y,width:9,height:H,rx:4,fill:col},k);T(k,160,y+66,31,n,{'font-weight':700,style:'fill:'+col});const ts=L.map((q,i)=>T(k,400,y+66+i*56,36,q)),o={k,ts,y0:y};y+=H+26;return o};
  const w=row('章裡寫',C.bad,sp.wrong.join('\n')),r=row('正確是',C.ok,sp.right),e=sp.why?row('根據',C.user,sp.why):null;
  const st=w.ts.map((q,i)=>P(g,`M392,${w.y0+54+i*56} L${412+q.getComputedTextLength()},${w.y0+54+i*56}`,C.bad,3,{"stroke-opacity":.75}));
  return t=>{show(h,t,0,.4);show(w.k,t,c.w-.1);st.forEach((q,i)=>draw(q,t,c.x+.3+i*.35,.5));show(r.k,t,c.r-.1);if(e)show(e.k,t,c.e-.1)}
},
fig(g,c,sp){
  const F=FIG[sp.fig],DX=120,DY=128,DW=1680,DH=sp.h||770;const s=E('svg',{x:DX,y:DY,width:DW,height:DH,viewBox:F.vb.join(' '),preserveAspectRatio:'xMidYMid meet'},g);const inner=E('g',{},s);inner.innerHTML=F.html;
  const vs=sp.views.map(v=>({a:at(c,v.cue),box:v.box,hs:(v.hl||[]).map(([x,y,w,h])=>E('rect',{x,y,width:w,height:h,rx:5,fill:'none',stroke:'#ffd9a8','stroke-width':3},s))}));
  return t=>{let i=0;vs.forEach((v,k)=>{if(t>=v.a-.25)i=k});const k=i?ez(t,vs[i].a-.25,.8):1,p=vs[Math.max(0,i-1)].box,q=vs[i].box;set(s,{viewBox:q.map((v,j)=>p[j]+(v-p[j])*k).join(' ')});vs.forEach((v,j)=>v.hs.forEach(h=>set(h,{opacity:j===i?ez(t,v.a+.1,.3)*(t-v.a<4*Math.PI/5?.72+.28*Math.cos((t-v.a)*5):1):0})))}
}};
function bindSpec(){for(const n in SPEC)scenes[n]=(g,c)=>TPL[SPEC[n].t](g,c,SPEC[n])}
