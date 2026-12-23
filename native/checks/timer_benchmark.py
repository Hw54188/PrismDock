"""Measure time to the first WM_TIMER during simulated 250 Hz mouse input.

Uses a private message-only window. No hooks are installed and no input is
sent to the desktop. This measures Win32 wakeups, not rendering or FPS.
"""
from pathlib import Path
import os
import statistics
import subprocess
import sys
import tempfile

native = Path(__file__).resolve().parents[1]
compiler = Path(os.environ["LOCALAPPDATA"]) / "Windhawk/Compiler/bin/clang++.exe"
for path in [*(Path(name) for name in sys.argv[1:]), native / "motion.inc"]:
    motion = path.read_text("utf8")
    start = "void requestFrame(" if "void requestFrame(" in motion else "LRESULT CALLBACK mouseWakeProc("
    wake = motion[motion.index(start):motion.index("void ensureMouseWakeHook(")]
    if "struct HostMotion" in motion:
        wake = motion[motion.index("struct HostMotion"):motion.index("thread_local bool recorded")] + wake
    code = r"""
#include <windows.h>
#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstdio>
#include <memory>
#include <unordered_set>
#include <unordered_map>
#include <atomic>
struct Node {void release(){}};
namespace Media {struct CompositionTarget {struct Rendering_revoker {void revoke(){}};};}
bool enabled=true;
std::unordered_set<HWND> g_taskbarSurfaceSubclassedWindows,fastTimerHosts;
UINT_PTR timerId(){return 1;}
int motionWakes=0,motionButtons=0;
ULONGLONG reflowUntil=0;
#define CallNextHookEx(...) 0
""" + wake + r"""
int main(){
    using Clock=std::chrono::steady_clock;
    // A plain Sleep(1) can consume an entire Windows timer quantum.
    HANDLE poll=CreateWaitableTimerExW(nullptr,nullptr,CREATE_WAITABLE_TIMER_HIGH_RESOLUTION,
                                       TIMER_MODIFY_STATE|SYNCHRONIZE);
    if(!poll)return 3;
    LARGE_INTEGER delay{};
    delay.QuadPart=-10000;
    for(int trial=0;trial<51;++trial){
        HWND h=CreateWindowExW(0,L"STATIC",L"",0,0,0,0,0,HWND_MESSAGE,nullptr,nullptr,nullptr);
        if(!h){fprintf(stderr,"CreateWindowEx: %lu\n",GetLastError());return 1;}
        g_taskbarSurfaceSubclassedWindows.insert(h);
        const auto begin=Clock::now();
        double next=0;
        int packets=0;
        MSG msg{};
        for(;;){
            double ms=std::chrono::duration<double,std::milli>(Clock::now()-begin).count();
            if(ms>600)return 2;
            if(ms>=next && ms<120){
                mouseWakeProc(0,WM_MOUSEMOVE,0);
                next+=4;
                ++packets;
            }
            if(PeekMessageW(&msg,h,WM_TIMER,WM_TIMER,PM_REMOVE)){
                printf("%.3f %d\n",std::chrono::duration<double,std::milli>(
                       Clock::now()-begin).count(),packets);
                break;
            }
            if(!SetWaitableTimer(poll,&delay,0,nullptr,nullptr,FALSE) ||
               WaitForSingleObject(poll,1000)!=WAIT_OBJECT_0)return 4;
        }
        KillTimer(h,timerId());
        g_taskbarSurfaceSubclassedWindows.clear();
        fastTimerHosts.clear();
        DestroyWindow(h);
    }
    CloseHandle(poll);
}
"""
    with tempfile.TemporaryDirectory() as tmp:
        source = Path(tmp) / "timer.cpp"
        source.write_text(code, "utf8")
        exe = source.with_suffix(".exe")
        subprocess.run([str(compiler), "-std=c++23", "-target", "x86_64-w64-mingw32",
                        "-static", str(source), "-o", str(exe), "-luser32"], check=True)
        rows = subprocess.check_output([str(exe)], text=True).splitlines()
        times = [float(row.split()[0]) for row in rows]
        print(path, len(times), "trials, first WM_TIMER (ms)",
              "median", statistics.median(times), "P95", sorted(times)[int(.95*len(times))],
              "max", max(times), "over 50 ms", sum(t > 50 for t in times))
