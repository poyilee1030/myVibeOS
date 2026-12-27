"""把教學章印成純文字（SVG 換成 [圖]）。用法 readdoc.py <章> > 檔案"""
import html,re,sys
from common import chapter
D,m=chapter(sys.argv[1]); s=open(m.REPO+m.DOC,encoding='utf-8').read(); n=[0]
s=re.sub(r'<(style|script)\b.*?</\1>','',s,flags=re.S)
def f(x): n[0]+=1; return f'\n[圖 f{n[0]}]\n'
s=re.sub(r'<svg\b.*?</svg>',f,s,flags=re.S)
s=re.sub(r'<h([1-4])[^>]*>',lambda m:'\n'+'#'*int(m.group(1))+' ',s); s=re.sub(r'</(p|li|h\d|tr|div|pre|figcaption|dd)>','\n',s); s=re.sub(r'</t[dh]>',' ¦ ',s)
print(re.sub(r'\n\s*\n+','\n',html.unescape(re.sub(r'<[^>]+>','',s))))
