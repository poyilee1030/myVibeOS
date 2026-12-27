"""共用：載入某一章的 narr.py、字幕 → 念法、大量運算的鎖（渲染與語音辨識一次只跑一個，免得幾章同時跑把機器塞滿）"""
import contextlib, importlib.util, os, pathlib, re, sys, tempfile, time
try: import fcntl
except ImportError: fcntl=None; import msvcrt  # Windows
ENG=os.path.dirname(os.path.abspath(__file__)); ROOT=os.path.dirname(ENG); UP=os.path.dirname(ROOT); P="PAUSE"  # UP：工作目錄放在 repo 底下時就是 repo 根目錄，REPO 省略時用它
def chapter(name):
    d=os.path.join(ROOT,name); sp=importlib.util.spec_from_file_location("narr",d+"/narr.py"); m=importlib.util.module_from_spec(sp); sys.dont_write_bytecode=True; sp.loader.exec_module(m); os.makedirs(d+"/build",exist_ok=True); m.REPO=os.path.join(os.path.expanduser(getattr(m,"REPO",UP if os.path.exists(UP+"/.git") else d)),""); m.DOC=getattr(m,"DOC",""); return d,m
COMMON=[("STM32F103","STM32 F103"),("ST-Link","ST Link"),("PlatformIO","Platform I O"),("OpenOCD","Open O C D"),("libgpiod","lib G P I O D"),("gpiochip","G P I O chip"),("GPIOC","G P I O C"),("GPIO","G P I O"),("I2C","I square C"),("SPI","S P I"),("SWD","S W D"),("SDA","S D A"),("SCL","S C L"),("GND","G N D"),("SoC","S o C"),("LED","L E D"),("userspace","user space"),("sysfs","sys F S"),("udev","U dev"),("evdev","E V dev"),("epoll","E poll"),("ioctl","I O control"),("MCU","M C U"),("DTB","D T B"),("dtbo","D T B O"),("MHz"," megahertz"),("firmware.bin","firmware 的 binary 檔")]
def scenes(m):
    """[(場名, 部分, 標題, [(字幕, 念法, 提示) 或 (PAUSE, 秒)])]。旁白寫 (字幕, 提示[, 念法])；沒寫念法就照 SAY + COMMON 替換"""
    def say(x):
        for a,b in list(getattr(m,"SAY",[]))+COMMON: x=x.replace(a,b)
        return x
    return [(n,p,t,[c if c[0]==P else (c[0],c[2] if len(c)>2 else say(c[0]),c[1]) for c in ch]) for p,ss in m.PARTS for n,t,ch in ss]
def uri(p): return pathlib.Path(p).as_uri()  # file:// 網址，Windows 的磁碟代號也對
def launch(p):
    a=["--force-color-profile=srgb"]
    try: return p.chromium.launch(channel="chrome",args=a)
    except Exception: return p.chromium.launch(args=a)  # 沒有 Chrome 時用 playwright install chromium 裝的
@contextlib.contextmanager
def heavy(what):
    with open(os.path.join(tempfile.gettempdir(),f"step_videos-{os.getuid() if fcntl else 'win'}.lock"),"w") as f:
        if fcntl is None:
            said=False
            while True:
                try: msvcrt.locking(f.fileno(),msvcrt.LK_NBLCK,1); break
                except OSError:
                    if not said: print(f"等其他章的渲染／辨識結束再跑{what}…",flush=True); said=True
                    time.sleep(1)
            try: yield
            finally: f.seek(0); msvcrt.locking(f.fileno(),msvcrt.LK_UNLCK,1)
            return
        try: fcntl.flock(f,fcntl.LOCK_EX|fcntl.LOCK_NB)
        except BlockingIOError: print(f"等其他章的渲染／辨識結束再跑{what}…",flush=True); fcntl.flock(f,fcntl.LOCK_EX)
        yield
