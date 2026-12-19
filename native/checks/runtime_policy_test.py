"""Exercise production scheduling, panel fallback and cache code without Explorer."""
from pathlib import Path
import os
import subprocess
import tempfile

native = Path(__file__).resolve().parents[1]


def section(name, start, end):
    source = (native / name).read_text("utf8")
    i = source.index(start)
    return source[i:source.index(end, i)]


code = r"""
#include <windows.h>
#include <cassert>
#include <cstdio>
#include <list>
#include <string>
#include <unordered_map>
#include <unordered_set>
namespace wuc { using CompositionSurfaceBrush = const wchar_t*; }
namespace quickSettings { bool Enabled(){return false;} }
std::unordered_set<HWND> fastTimerHosts, g_taskbarSurfaceSubclassedWindows;
HWND bar=(HWND)1, other=(HWND)2, settledHost=bar;
bool debug=false, settled=true, mouseWakeHook=true, fail=false, hidden=false;
UINT interval=0, calls=0;
ULONGLONG now=0, due=0, reflowUntil=0, geometryRevision=1, settledRevision=1;
int motionWakes=0, motionButtons=0, motionFast=0, motionSlow=0, motionKill=0;
POINT lastCursor{25,30};
UINT_PTR timerId(){return 1;}
bool hasVisuals(HWND){return true;}
bool arm(UINT ms){++calls; interval=ms; due=now+ms; return !fail;}
bool rect(RECT* r){*r={0,1032,1920,1080};return !fail;}
bool monitorInfo(MONITORINFO* m){
    m->rcMonitor={0,0,1920,1080};
    m->rcWork={0,0,1920,hidden?1080:1032};
    return true;
}
#define SetTimer(h,id,ms,cb) arm(ms)
#define KillTimer(h,id) arm(0)
#define CallNextHookEx(...) 0
#define GetTickCount64() now
#define GetWindowRect(h,r) rect(r)
#define GetMonitorInfoW(h,m) monitorInfo(m)
"""
code += section("motion.inc", "void requestFrame(", "void ensureMouseWakeHook(")
code += section("motion.inc", "bool needsGuard(", "struct AnchorCache")
code += """
int passes=0;
void stationary(HWND h,bool desktopPending){
    POINT pt=lastCursor;
    bool inside=true, report=false;
    int peak=135;
"""
code += section("motion.inc", "if(reflowUntil &&", "std::vector<std::shared_ptr<Node>> copy")
code += """
    ++passes;
}
"""
code += section("lens.inc", "struct SurfaceCache", "thread_local SurfaceCache")
code += section("quick-settings.inc", "struct PanelPosition", "decltype(&SetWindowPos)")
code += r"""
bool Positioned(){return false;}
bool AdjustPosition(HWND,WINDOWPOS&,PanelPosition&){return false;}
int panelX, panelY;
UINT panelFlags;
BOOL setWindowPosOriginal(HWND,HWND,int x,int y,int,int,UINT flags){
    panelX=x;panelY=y;panelFlags=flags;return TRUE;
}
"""
code += section("quick-settings.inc", "BOOL WINAPI SetWindowPosHook(", "bool RestoreNativePosition(")
code += r"""
int main(){
    g_taskbarSurfaceSubclassedWindows.insert(bar);
    for(now=0;now<100;++now)mouseWakeProc(0,WM_MOUSEMOVE,0);
    assert(calls==1 && due==USER_TIMER_MINIMUM);
    stationary(bar,true);
    assert(!passes && interval==USER_TIMER_MINIMUM);
    stationary(bar,false);
    assert(!passes && interval>0 && interval<50);
    ++geometryRevision;
    stationary(bar,false);
    assert(passes==1);
    stationary(other,false);
    assert(passes==2);
    mouseWakeProc(0,WM_LBUTTONUP,0);
    stationary(other,false);
    assert(passes==3 && !settled);
    now+=350;
    stationary(other,false);
    assert(passes==4 && settled && !reflowUntil);
    stationary(other,false);
    assert(passes==4);
    schedule(bar,false,false);
    assert(interval==0);
    hidden=true;
    schedule(bar,false,false);
    assert(interval==500);
    fail=true;
    requestFrame(bar);
    assert(!fastTimerHosts.contains(bar));
    fail=false;
    requestFrame(bar);
    assert(fastTimerHosts.contains(bar));
    printf("100 mouse packets: one timer arm, first deadline %u ms (simulated)\n",USER_TIMER_MINIMUM);

    SurfaceCache cache;
    for(int i=0;i<1000;++i){
        cache.remember(std::to_wstring(i).c_str(),L"brush");
        assert(cache.lookup(L"0"));
        assert(cache.entries.size()<=SurfaceCache::capacity);
    }
    assert(!cache.lookup(L"1") && cache.lookup(L"999"));
    cache.clear();
    assert(!cache.hits && !cache.misses && cache.entries.empty());

    panels[bar]={123,true,true,false};
    fail=true;
    SetWindowPosHook(bar,nullptr,0,0,1,1,SWP_NOMOVE);
    assert((panelFlags&SWP_NOMOVE) && panels[bar].moved);
    fail=false;
    SetWindowPosHook(bar,nullptr,0,0,1,1,SWP_NOMOVE);
    assert(!(panelFlags&SWP_NOMOVE) && panelX==123 && panelY==1032 && !panels[bar].moved);
    panels[bar].moved=true;
    SetWindowPosHook(bar,nullptr,-100,30,1,1,0);
    assert(panelX==-100 && panelY==30);
    puts("Stationary hover, reflow, idle guard, LRU and panel fallback OK");
}
"""

with tempfile.TemporaryDirectory() as tmp:
    source = Path(tmp) / "runtime-policy.cpp"
    source.write_text(code, "utf8")
    exe = source.with_suffix(".exe")
    compiler = Path(os.environ["LOCALAPPDATA"]) / "Windhawk/Compiler/bin/clang++.exe"
    subprocess.run([str(compiler), "-std=c++23", "-target", "x86_64-w64-mingw32",
                    "-static", str(source), "-o", str(exe)], check=True)
    subprocess.run([str(exe)], check=True)
