"""寫作用：Step 1–7 補圖時共用的小工具（產生 SVG 字串）。各章的 svg_stepNN.py import 這支。

只產生全書契約裡的 class（s-box / s-lbl / s-sm / s-mono / s-key / s-head / axis 與 r-* 角色色），
顏色一律 var(--...)，不寫死。座標都是 viewBox 座標（寬 900）。
"""


def esc(s):
    return str(s).replace("&", "&amp;").replace("<", "&lt;").replace(">", "&gt;")


class Fig:
    def __init__(self, fid, h, label, w=900):
        self.fid, self.w, self.h, self.label = fid, w, h, label
        self.out = []
        self.marker = f"{fid}-ar"

    # ---- 基本元件
    def box(self, x, y, w, h, role=None, rx=6, dashed=False, faint=False, href=None):
        cls = "s-box" + (f" r-{role}" if role else "")
        extra = ""
        if dashed:
            extra += ' stroke-dasharray="5 4"'
        if faint:
            extra += ' fill-opacity="0.35"'
        s = f'<rect class="{cls}" x="{x:g}" y="{y:g}" width="{w:g}" height="{h:g}" rx="{rx}"{extra}/>'
        self._add(s, href)

    def text(self, x, y, s, cls="s-lbl", anchor=None, weight=None, href=None, raw=False):
        a = f' text-anchor="{anchor}"' if anchor else ""
        wgt = f' font-weight="{weight}"' if weight else ""
        body = s if raw else esc(s)
        self._add(f'<text class="{cls}" x="{x:g}" y="{y:g}"{a}{wgt}>{body}</text>', href)

    def ctext(self, x, y, s, cls="s-lbl", **kw):
        self.text(x, y, s, cls, anchor="middle", **kw)

    def labeled(self, x, y, w, h, title, sub=None, role=None, sub_cls="s-sm", href=None, dashed=False,
                faint=False, title_cls="s-lbl"):
        """方框 + 置中的標題（＋一行小字）"""
        parts = []
        cls = "s-box" + (f" r-{role}" if role else "")
        extra = (' stroke-dasharray="5 4"' if dashed else "") + (' fill-opacity="0.35"' if faint else "")
        parts.append(f'<rect class="{cls}" x="{x:g}" y="{y:g}" width="{w:g}" height="{h:g}" rx="6"{extra}/>')
        cx = x + w / 2
        if sub is None:
            parts.append(f'<text class="{title_cls}" x="{cx:g}" y="{y + h / 2 + 4.5:g}" text-anchor="middle">{esc(title)}</text>')
        else:
            parts.append(f'<text class="{title_cls}" x="{cx:g}" y="{y + h / 2 - 3:g}" text-anchor="middle">{esc(title)}</text>')
            parts.append(f'<text class="{sub_cls}" x="{cx:g}" y="{y + h / 2 + 14:g}" text-anchor="middle">{esc(sub)}</text>')
        self._add("\n".join(parts), href)

    def line(self, x1, y1, x2, y2, arrow=True, dashed=False, cls=None):
        m = f' marker-end="url(#{self.marker})"' if arrow else ""
        d = ' stroke-dasharray="4 3"' if dashed else ""
        if cls:
            self.out.append(f'<line class="{cls}" x1="{x1:g}" y1="{y1:g}" x2="{x2:g}" y2="{y2:g}"{d}{m}/>')
        else:
            self.out.append(f'<line x1="{x1:g}" y1="{y1:g}" x2="{x2:g}" y2="{y2:g}" stroke="var(--muted)" '
                            f'stroke-width="1.5"{d}{m}/>')

    def path(self, d, arrow=True, dashed=False):
        m = f' marker-end="url(#{self.marker})"' if arrow else ""
        ds = ' stroke-dasharray="4 3"' if dashed else ""
        self.out.append(f'<path d="{d}" fill="none" stroke="var(--muted)" stroke-width="1.5"{ds}{m}/>')

    def raw(self, s):
        self.out.append(s)

    def _add(self, s, href):
        if href:
            self.out.append(f'<a class="figlink" href="{href}">{s}</a>')
        else:
            self.out.append(s)

    def svg(self):
        head = (f'<svg viewBox="0 0 {self.w} {self.h}" role="img" aria-label="{esc(self.label).replace(chr(34), "&quot;")}">\n'
                f'<defs><marker id="{self.marker}" viewBox="0 0 10 10" refX="9" refY="5" markerWidth="7" '
                f'markerHeight="7" orient="auto"><path d="M0,0 L10,5 L0,10 z" fill="var(--muted)"/></marker></defs>')
        return head + "\n" + "\n".join(self.out) + "\n</svg>"


def figure(fig, caption):
    """整個 <figure>：caption 是圖說的結論（前面會自動接 @@FIG:id@@ — ）"""
    return (f'<figure class="fig" id="{fig.fid}">\n{fig.svg()}\n'
            f'<figcaption>@@FIG:{fig.fid}@@ — {caption}</figcaption>\n</figure>')


def inject(body_path, figs):
    """把每張圖寫進原稿的 <!--gen:id--> … <!--/gen:id--> 之間（標記要先放好；沒有標記就報錯）"""
    import re
    s = body_path.read_text(encoding="utf-8")
    for fid, html in figs.items():
        pat = re.compile(rf"(<!--gen:{re.escape(fid)}-->)(.*?)(<!--/gen:{re.escape(fid)}-->)", re.S)
        if not pat.search(s):
            raise SystemExit(f"{body_path.name}: 找不到 <!--gen:{fid}--> 標記")
        s = pat.sub(lambda m: m.group(1) + "\n" + html + "\n" + m.group(3), s)
    body_path.write_text(s, encoding="utf-8")
    print(f"{body_path.name}: 寫入 {len(figs)} 張圖")
