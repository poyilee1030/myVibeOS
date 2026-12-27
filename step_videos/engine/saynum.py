"""字幕 → 念法：縮寫照表換，十六進位逐字念，單位與數字換成中文。narr.py 用 raw() 把 (字幕, 提示[, 念法]) 補上念法
  from saynum import raw;  PARTS=raw(RAW, SAY)      # SAY 是這一章的 [(字, 念法)]，先於 COMMON"""
import re
from common import COMMON
D="零一二三四五六七八九"
def zh(n):
    n=int(n)
    if n==0: return "零"
    o=""; z=False
    for u,v in ((10**8,"億"),(10**4,"萬")):
        if n>=u: o+=zh(n//u)+v; n%=u; z=0<n<u//10
    for u,v in ((1000,"千"),(100,"百"),(10,"十"),(1,"")):
        if n>=u:
            if z: o+="零"; z=False
            o+=("" if u==10 and n//u==1 and not o else D[n//u])+v; n%=u
        elif o and n: z=True
    return re.sub(r"^二(?=[千萬億])","兩",o)
UNIT=[("ns","奈秒"),("mΩ","毫歐姆"),("µV","微伏"),("µA","微安"),("µs","微秒"),("mV","毫伏"),("mA","毫安"),("mW","毫瓦"),("ms","毫秒"),("kHz","千赫"),("MHz"," megahertz"),("Hz","赫茲"),("KB"," K B"),("Ω","歐姆"),("V","伏特"),("A","安培"),("W","瓦"),("°C","度")]
def num(s):
    hx=lambda h:" ".join(D[int(c)] if c.isdigit() else c.upper() for c in h)
    s=re.sub(r"0x([0-9A-Fa-f]+)",lambda m:"零 X "+hx(m[1]),s)
    s=re.sub(r"(?<![A-Za-z0-9])(?=[0-9]*[A-F])(?=[A-F]*[0-9]|[A-F]{4})[0-9A-F]{4}(?![A-Za-z0-9])",lambda m:hx(m[0]),s)
    s=re.sub(r"([\d.]+)\s*%",r"百分之\1",s)
    s=re.sub(r"(?<!\d)(\d{4})(?=\s*年)",lambda m:"".join(D[int(c)] for c in m[1]),s)
    for u,v in UNIT: s=re.sub(r"(\d)\s*"+u+r"(?![A-Za-z])",r"\1"+v,s)
    s=re.sub(r"[−-](?=\d)","負",s)
    s=re.sub(r"(\d+)\.(\d+)",lambda m:zh(m[1])+"點"+"".join(D[int(c)] for c in m[2]),s)
    s=re.sub(r"(?<![第\d])2(?=\s*(?:個|次|秒|筆|條|種|行|顆|支|組|層|步|件|項|分鐘|倍|位|毫|微))","兩",s)
    return re.sub(r"\d+",lambda m:zh(m[0]),s)
REG=re.compile(r"(?<![A-Za-z_])(E?(?:AX|BX|CX|DX|SI|DI|BP|SP|IP)|[ABCD][HL]|[CDEFGS]S|CR[0-4]|ZF|CF|IF|DF|TF|CPL|DPL|RPL|TSS|GDT|IDT|LDT|LBA|CHS|MBR|PIC|PIT|VGA|TLB|PDE|PTE|PMM|MMU|COW|FCB|EOI|ISR|IRQ|NMI|PF|GP|DOS|IVT|BDA|GAS|EOF|PCB|ATA|PIO|DMA|UART|DRQ|BSY|THR|LSR|TTY|BSS|ROM BIOS|cli|sti|hlt|cld|ret|jz|jnz|jnc|esp|eax)(?![A-Za-z_])")
def reg(x): return REG.sub(lambda m:" ".join(D[int(c)] if c.isdigit() else c.upper() for c in m[1]) if m[1] not in ("GAS","ret") else {"GAS":"gas","ret":"ret"}[m[1]],x)
def say(x,extra=()):
    for a,b in list(extra)+COMMON: x=x.replace(a,b)
    return num(reg(x))
def noemoji(s): return re.sub(r"[：:;；]\s*(?=[A-Za-z](?![A-Za-z]))","，",s)  # 「：S」「：P」會被念成表情符號
def raw(R,extra=()):
    return [(p,[(n,t,[c if c[0]=="PAUSE" else (c[0],c[1],noemoji(c[2] if len(c)>2 else say(c[0],extra))) for c in ch]) for n,t,ch in ss]) for p,ss in R]
