"""語音辨識模型：有 NVIDIA GPU 就用 GPU 跑 large-v3-turbo（比 CPU 的 small 準也快），沒有就退回 CPU 的 small"""
import ctypes,glob,os,site
def model(workers=5):
    from faster_whisper import WhisperModel
    try:
        import ctranslate2
        if not ctranslate2.get_cuda_device_count(): raise RuntimeError
        for d in site.getsitepackages():
            for n in ('cublas/lib/libcublasLt.so.12','cublas/lib/libcublas.so.12','cudnn/lib/libcudnn*.so.9'):
                for f in sorted(glob.glob(f'{d}/nvidia/{n}')): ctypes.CDLL(f,ctypes.RTLD_GLOBAL)
        try: return WhisperModel("large-v3-turbo",device="cuda",compute_type="int8_float16",local_files_only=True),"turbo-gpu"
        except Exception: return WhisperModel("small",device="cuda",compute_type="int8_float16"),"small-gpu"  # 大模型還沒下載完
    except (RuntimeError,OSError,ImportError) as e:
        print('不用 GPU：',e); return WhisperModel("small",device="cpu",compute_type="int8",cpu_threads=3,num_workers=workers),"small-cpu"
