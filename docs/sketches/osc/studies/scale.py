# Copyright 2026 Timothy Place
import os, subprocess as sp, tempfile, time, resource, statistics
from pathlib import Path
os.chdir(Path(__file__).parent)
compiler = [os.getenv("CXX","g++"),"-std=c++17","-O2","-fno-exceptions","-fno-rtti"]
def build(*args):
    sp.run(compiler+list(args),check=True)
with tempfile.TemporaryDirectory() as d:
    obj, exe = d+"/probe.o", d+"/probe"
    build("-c","driver.cpp","-o",d+"/driver.o")
    print("routes,mode,text,rodata,compile_ms,compiler_kib,last_hit_ns")
    for n in [1,8,16,32,128,512,4096]:
        for mode,name in enumerate(["linear","binary","indexed"]):
            cmd=compiler+[f"-DCOUNT={n}",f"-DMODE={mode}","-c","scale.cpp","-o",obj]
            start=time.monotonic()
            pid=os.posix_spawnp(cmd[0],cmd,os.environ)
            _,status,r=os.wait4(pid,0)
            if status: raise RuntimeError(cmd)
            ms=round(1000*(time.monotonic()-start))
            lines=sp.check_output(["size","-A",obj],text=True).splitlines()
            def total(prefix):
                return sum(int(l.split()[1]) for l in lines if l.startswith(prefix))
            build(obj,d+"/driver.o","-o",exe)
            ns=statistics.median(float(sp.check_output([exe,str(n)])) for _ in range(5))
            print(n,name,total(".text"),total(".rodata"),ms,r.ru_maxrss,ns,sep=",",flush=True)
