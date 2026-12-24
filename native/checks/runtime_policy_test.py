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
#include <algorithm>
#include <cassert>
#include <cmath>
#include <cstdio>
#include <list>
#include <map>
#include <memory>
#include <vector>
#include <string>
#include <unordered_map>
#include <atomic>
#include <unordered_set>
namespace wuc { using CompositionSurfaceBrush = const wchar_t*; }
struct Node {bool released=false;void release(){released=true;}};
namespace Media {struct CompositionTarget {struct Rendering_revoker {void revoke(){}};};}
namespace quickSettings { bool Enabled(){return false;} }
std::unordered_set<HWND> fastTimerHosts, g_taskbarSurfaceSubclassedWindows;
HWND bar=(HWND)1, other=(HWND)2;
bool enabled=true, debug=false, mouseWakeHook=true, fail=false, hidden=false;
UINT interval=0, calls=0;
ULONGLONG now=0, due=0, geometryRevision=1;
int motionWakes=0, motionButtons=0, motionFast=0, motionSlow=0, motionKill=0;
POINT lastCursor{25,1040};
UINT_PTR timerId(){return 1;}
bool hasVisuals(HWND){return true;}
bool arm(UINT ms){++calls; interval=ms; due=now+ms; return !fail;}
int actualX=0;
bool rect(RECT* r){*r={actualX,1032,1920,1080};return !fail;}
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
#define PtInRect(r,p) ((p).x>=(r)->left && (p).x<(r)->right && (p).y>=(r)->top && (p).y<(r)->bottom)
#define GetMonitorInfoW(h,m) monitorInfo(m)
"""
code += section("motion.inc", "struct HostMotion", "thread_local bool recorded")
# Exercise followStart's actual deadline before the XAML-dependent work.
code += section("motion.inc", "bool followStart(", "    if(edge.render)return true;")
code += "    return true;\n}\n"
code += section("motion.inc", "void requestFrame(", "void ensureMouseWakeHook(")
code += section("motion.inc", "bool needsGuard(", "struct AnchorCache")
code += r"""
namespace lifecycle {
namespace wf::Numerics {
struct float4x4 {
    float m11=1,m41=0,m42=0;
    static float4x4 identity(){return {};}
    bool operator==(const float4x4&) const = default;
};
}
using Matrix=wf::Numerics::float4x4;
namespace wuc {using ExpressionAnimation=int*;}
struct UIElement {
    void** value;
    void** glass;
    Matrix* matrix=nullptr;
    Matrix TransformMatrix(){return *matrix;}
    void TransformMatrix(Matrix m){*matrix=m;}
    void StopAnimation(int* count){++*count;}
    explicit operator bool() const {return value || matrix;}
    void* Transform3D(){return *glass;}
    static int Transform3DProperty(){return 2;}
    void* RenderTransform(){return *value;}
    void RenderTransform(void* t){*value=t;}
    static int RenderTransformProperty(){return 1;}
    void ClearValue(int property){
        assert(property==Transform3DProperty() || property==RenderTransformProperty());
        *(property==Transform3DProperty()?glass:value)=nullptr;
    }
};
struct Node {
    struct Weak { UIElement element; UIElement get(){return element;} } weak;
    void *glass=nullptr,*transform=nullptr,*previous=nullptr;
    double scale=1,offset=0,zoomSpeed=0,offsetSpeed=0,writtenScale=1,writtenOffset=0;
    bool unset=true,removed=false;
    int stamp=0;
    std::wstring kind=L"image";
    struct Revoker {void revoke(){}} layoutRevoker;
    struct Chevron {void restore(UIElement){}};
    std::unique_ptr<Chevron> chevron;
"""
code += section("motion.inc", "struct Slide {", "thread_local std::unordered_map<ElementId")
code += r"""
using ElementId=int;
std::map<int,std::shared_ptr<Node>> nodes;
int anchorRevision=0;
void Wh_SetStringValue(PCWSTR,PCWSTR){}
"""
code += section("motion.inc", "void forget(ElementId id) noexcept {", "bool animationsEnabled()")
code += r"""
void checkRemoval(){
    int mine,external;
    // StopAnimation can leave the last displayed matrix on the XAML surface.
    for(float width:{949.f,1025.5f})for(float dx:{-44.f,16.f,22.5f}){
        for(bool animated:{false,true})for(int replaced:{0,1,2}){
            Node node;
            int stops=0;
            auto m=Node::Slide::at(dx,width);
            assert(std::abs(width*m.m11+m.m41-width)<.0002 && m.m41==dx);
            node.weak.element={nullptr,nullptr,&m};
            node.slide=std::make_unique<Node::Slide>();
            node.slide->width=width;
            node.slide->hold=dx;
            if(animated)node.slide->animation=&stops;
            if(replaced==1)m.m42=6;
            if(replaced==2)m=Node::Slide::at(dx/2,width);
            auto expected=replaced?m:Matrix::identity();
            node.release();
            node.release();
            assert(!node.slide && m==expected && stops==(animated && !replaced));
        }
    }
    for(bool replaced:{false,true}){
        void* value=replaced?&external:&mine;
        auto old=nodes[1]=std::make_shared<Node>();
        void* glass=&external;
        old->weak.element={&value,&glass};
        old->transform=&mine;
        old->scale=1.35; old->offset=-2; old->zoomSpeed=4; old->offsetSpeed=-3;
        auto before=geometryRevision;
        forget(1);
        assert(nodes.empty() && old->removed && geometryRevision>before);
        assert(value==(replaced?&external:nullptr) && glass==&external);
        assert(!old->transform && old->scale==1 && !old->offset && !old->zoomSpeed && !old->offsetSpeed);
        auto fresh=nodes[1]=std::make_shared<Node>();
        old->release();
        value=&external;
        glass=replaced?&external:&mine;
        fresh->weak.element={&value,&glass};
        fresh->glass=&mine;
        fresh->release();
        assert(!fresh->glass && glass==(replaced?&external:nullptr) && value==&external);
        assert(!fresh->removed && fresh->scale==1 && !fresh->transform);
        forget(1);
    }
}
}
"""
code += """
int passes=0;
void stationary(HWND h,bool desktopPending){
    POINT pt=lastCursor;
    bool inside=true, report=false;
    auto& motion=hostMotion[h];
"""
code += section("motion.inc", "bool tracking=motion.trackUntil", "thread_local std::vector<std::shared_ptr<Node>> copy")
code += """
    motion.settled=!tracking;
    ++passes;
}
"""
code += section("lens.inc", "struct SurfaceCache", "thread_local SurfaceCache")
code += section("quick-settings.inc", "struct PanelPosition", "decltype(&SetWindowPos)")
code += r"""
bool Positioned(){return false;}
bool AdjustPosition(HWND,WINDOWPOS&,PanelPosition&){return false;}
bool moveOK=true,ignoreMove=false;
int panelX, panelY;
UINT panelFlags;
BOOL setWindowPosOriginal(HWND,HWND,int x,int y,int,int,UINT flags){
    panelX=x;panelY=y;panelFlags=flags;
    if(moveOK && !ignoreMove && !(flags&SWP_NOMOVE))actualX=x;
    return moveOK;
}
"""
code += section("quick-settings.inc", "bool FinishPosition(", "bool RestoreNativePosition(")
code += r"""
namespace quickSettings { bool shellHost = false; }
namespace winrt { HRESULT to_hresult(){return E_FAIL;} }
namespace wux {
struct FrameworkElement {
    int root;
    int XamlRoot() const {return root;}
    explicit operator bool() const {return root!=0;}
    FrameworkElement get() const {return *this;}
};
}
namespace prism {
struct Node {std::wstring kind; wux::FrameworkElement weak;};
std::map<int,Node*> nodes;
using XamlRoot=int;
"""
code += section("motion.inc", "bool isDockRoot(", "bool belongsToHost(")
code += r"""
}
std::map<std::wstring,HRESULT> report;
std::atomic<bool>* armed=nullptr;
void Wh_SetIntValue(PCWSTR key,HRESULT hr){
    if(armed && std::wstring(key)==L"DockAdviseResult") assert(armed->load());
    report[key]=hr;
}
void Wh_Log(PCWSTR,...){}
bool g_reportCompositionDiagAsDisabled=false, g_initialized=true;
SRWLOCK g_visualTreeWatcherLock=SRWLOCK_INIT;
struct VisualTreeWatcher;
struct { VisualTreeWatcher* current; auto get(){return current;} } g_visualTreeWatcher;
struct IVisualTreeService3 {
    int calls=0, removed=0;
    HRESULT first=E_UNEXPECTED, second=S_OK, detach=S_OK;
    bool replace=false;
    template<typename T> auto as(){return this;}
    HRESULT AdviseVisualTreeChange(VisualTreeWatcher*){
        assert(g_reportCompositionDiagAsDisabled);
        if(replace) g_visualTreeWatcher.current=nullptr;
        return ++calls==1?first:second;
    }
    HRESULT UnadviseVisualTreeChange(VisualTreeWatcher*){++removed;return detach;}
};
struct VisualTreeWatcher {
    int refs=1;
    void AddRef(){++refs;}
    void Release(){--refs;}
    struct {void attach(HANDLE h){assert(!h);} explicit operator bool(){return false;}} m_worker;
    HRESULT Start();
    IVisualTreeService3 m_XamlDiagnostics;
    std::atomic<bool> m_checkTaskbar{false}, m_needsUnadvise{false}, m_retired{false};
    std::vector<DWORD> threads;
    auto GetCallbackThreadIds(){return threads;}
    void Advise() noexcept;
    void ConfirmTaskbar(wux::FrameworkElement const& element) noexcept;
    void UnadviseVisualTreeChange(){if(m_needsUnadvise.exchange(false))m_XamlDiagnostics.UnadviseVisualTreeChange(this);}
    VisualTreeWatcher(){g_visualTreeWatcher.current=this;}
};
#define CreateThread(...) (SetLastError(ERROR_NOT_ENOUGH_MEMORY),nullptr)
"""
watcher = (native / "watcher.inc").read_text("utf8")
code += watcher[:watcher.index("void VisualTreeWatcher::WaitForActivation()")]
code += "#undef CreateThread\n"
code += watcher[watcher.index("void VisualTreeWatcher::Advise()"):]
code += r"""
void checkWatcher(){
    auto& error=report[L"ActivationError"];
    VisualTreeWatcher failed;
    assert(failed.Start()==HRESULT_FROM_WIN32(ERROR_NOT_ENOUGH_MEMORY));
    assert(!g_initialized && FAILED(error) && failed.refs==1);
    g_initialized=true;
    VisualTreeWatcher dock;
    dock.threads={1};
    armed=&dock.m_checkTaskbar;
    dock.Advise();
    armed=nullptr;
    assert(dock.m_XamlDiagnostics.calls==1 && error==E_UNEXPECTED);
    prism::Node glass{L"surface",{1}},tray{L"tray",{2}};
    prism::nodes={{1,&glass},{2,&tray}};
    dock.ConfirmTaskbar({1});
    assert(error==E_UNEXPECTED);
    tray.weak.root=1;
    dock.ConfirmTaskbar({2});
    assert(error==E_UNEXPECTED);
    dock.ConfirmTaskbar({1});
    assert(error==S_OK && report[L"DockAdviseResult"]==E_UNEXPECTED && report[L"DockLiveAfterAdvise"]==1);
    assert(!dock.m_checkTaskbar);
    prism::nodes.clear();

    VisualTreeWatcher retry;
    retry.Advise();
    assert(error==S_OK && retry.m_XamlDiagnostics.calls==2 && retry.m_XamlDiagnostics.removed==1);
    VisualTreeWatcher persistent;
    persistent.m_XamlDiagnostics.second=E_UNEXPECTED;
    persistent.Advise();
    assert(error==E_UNEXPECTED && persistent.m_XamlDiagnostics.calls==2);
    VisualTreeWatcher stuck;
    stuck.m_XamlDiagnostics.detach=E_FAIL;
    stuck.Advise();
    assert(error==E_UNEXPECTED && stuck.m_XamlDiagnostics.calls==1);
    VisualTreeWatcher retired;
    retired.m_retired=true;
    retired.Advise();
    assert(!retired.m_XamlDiagnostics.calls && error==E_UNEXPECTED);
    VisualTreeWatcher stale;
    stale.m_XamlDiagnostics.first=S_OK;
    stale.m_XamlDiagnostics.replace=true;
    stale.Advise();
    assert(stale.m_XamlDiagnostics.removed==1 && error==E_UNEXPECTED);
    quickSettings::shellHost=true;
    VisualTreeWatcher shell;
    shell.m_XamlDiagnostics.first=E_FAIL;
    shell.Advise();
    assert(report[L"QuickSettingsActivationError"]==E_FAIL && error==E_UNEXPECTED);
    assert(!shell.m_checkTaskbar && shell.m_XamlDiagnostics.calls==1 && !g_reportCompositionDiagAsDisabled);
    quickSettings::shellHost=false;
    puts("Watcher evidence, bounded retry, replacement and host isolation OK");
}
"""
code += r"""
int main(){
    // Centered glass moves immediately. Start's native slide can begin
    // only after the outgoing app has finished its own transition.
    HostMotion::StartEdge edge;
    assert(!edge.centered(2560,993,2560) && !edge.centered(993,2560,2560));
    assert(edge.centered(1037,1081,2560));
    edge.resize(1037,1081);
    assert(edge.follow(0)==22 && edge.follow(21.9)==21.9);
    assert(edge.follow(4)==4 && edge.follow(0)==0);
    edge.resize(1081,1037);
    for(int i=0;i<32;++i)assert(edge.follow(0)==-22);
    assert(edge.follow(-22)==-22 && edge.follow(-12)==-12);
    edge.resize(1037,1081);
    assert(edge.follow(0)==10 && edge.follow(9)==9);
    assert(edge.follow(.01)==0);
    edge.resize(1037,1081);
    edge.resize(1081,1037);
    assert(edge.follow(0)==0);
    for(double direction:{-1.,1.}){
        edge.resize(1037,1037+44*direction);
        assert(edge.follow(22*direction)==22*direction);
        assert(edge.follow(20*direction,true)==18*direction);
        assert(edge.follow(3*direction,true)==3*direction);
        assert(edge.follow(0,true)==0);
    }
    edge.resize(1037,1081);
    edge.follow(22);
    assert(edge.follow(20,true)==18);
    edge.resize(1081,1037);
    assert(edge.follow(0)==-4); // continue from what was drawn
    // A duplicated native sample must not undo the lead already drawn.
    for(double sign:{1.,-1.}){
        edge.stop();
        edge.resize(1037,1037+44*sign);
        edge.follow(18.32*sign);
        assert(edge.follow(17.61*sign,true)==17*sign);
        assert(edge.follow(17.61*sign,true)==17*sign);
        edge.stop();
        edge.resize(1037,1037+44*sign);
        edge.follow(22*sign,true,1,100);
        assert(edge.follow(21*sign,true,1,104)==19*sign);
        assert(edge.follow(21*sign,true,1,108)==19*sign);
        assert(edge.follow(19*sign,true,1,112)==17*sign);
        assert(edge.follow(18*sign,true,1,128)==17*sign);
        assert(edge.follow(16*sign,true,1,160)==14*sign);
        assert(edge.follow(0,true,1,176)==0);
        edge.resize(1037,1037+36*sign);
        edge.follow(18*sign,true,1,200);
        assert(edge.follow(17*sign,true,1,204)==15*sign);
        // A merged sample already travelled beyond the predicted edge.
        assert(edge.follow(14*sign,true,1,208)==11*sign);
        assert(edge.follow(13.9*sign,true,1,212)==11*sign);
        assert(edge.follow(0,true,1,216)==0);
    }
    for(double direction:{-1.,1.}){
        edge.stop();
        edge.resize(1037,1037+44*direction);
        assert(edge.follow(22*direction)==22*direction);
        assert(edge.follow(21.9*direction,true)==22*direction);
        // 21.8 - 0.1 still rounds to 33 physical pixels at 150%.
        assert(edge.follow(21.8*direction,true,1.5)==22*direction);
        assert(edge.follow(21.7*direction,true,1.5)==(32./1.5)*direction);
        assert(edge.follow(.25*direction,true,1.5)==0);
    }
    // Two pending app changes can move the tray back by one slot.
    // Position reverses, but width is unchanged until the slide starts.
    for(double sign:{-1.,1.}){
        edge.stop();
        edge.resize(1081,1081+44*sign);
        assert(edge.follow(0)==22*sign);
        edge.resize(1081+44*sign,1081+88*sign);
        assert(edge.follow(0)==44*sign);
        assert(edge.follow(43.94*sign)==43.94*sign);
    }
    // A second expansion can retarget the live native animation immediately.
    // Shrinking can instead leave Start stationary until the last app exits.
    edge.stop();
    edge.resize(993,1037,true);
    assert(edge.follow(0)==22 && !edge.holdGlass());
    edge.resize(1037,993,true);
    edge.resize(993,949,true);
    assert(edge.follow(0)==-22 && edge.holdGlass());
    assert(edge.follow(-21)==-21 && !edge.holdGlass());
    edge.stop();
    // A real tray drop changes the bar by 32 DIP. Start stays put
    // for about 490 ms before sliding 16 DIP in either direction.
    for(double sign:{-1.,1.}){
        HostMotion motion;
        motion.beginReflow(100);
        motion.edge.until=motion.trackUntil;
        motion.trayLeft=1540;
        motion.edge.resize(993,993+32*sign);
        const bool trayKnown=true;
        const double trayLeft=motion.trayLeft-16*sign;
"""
code += section("motion.inc", "        const double oldTray=motion.trayLeft;", "        const bool magnify=")
code += r"""
        assert(motion.trayLeft==trayLeft);
        for(ULONGLONG t=100;t<=590;t+=10){
            assert(followStart(bar,motion.edge,{},t));
            assert(motion.edge.follow(0)==16*sign);
            motion.finishFrame(t,true);
            assert(motion.trackUntil);
        }
        assert(motion.edge.follow(15.9*sign)==15.9*sign);
        assert(motion.edge.follow(0,true)==0);
        // No native slide ever arrives. The existing guard releases the glass.
        auto surface=std::make_shared<Node>();
        motion.edge.surface=surface;
        motion.edge.resize(993,993+32*sign);
        assert(!followStart(bar,motion.edge,{},motion.trackUntil));
        assert(surface->released && !motion.edge.waiting && !motion.edge.until);
    }
    for(double sign:{-1.,1.}){
        edge.stop();
        edge.resize(1037,1037+44*sign);
        edge.follow(22*sign,true,1,100);
        edge.follow(20*sign,true,1,104);
        assert(edge.follow(16*sign,true,1,108)==6*sign);
        edge.stop();
        edge.resize(1037,1037+44*sign);
        edge.follow(21.9*sign);
        edge.follow(21.9*sign,true,1,10000);
        assert(edge.follow(21.1*sign,true,1,10004)==20*sign);
    }
    // Steady motion at 240 Hz can have alternating RenderingTime
    // intervals. A single longer interval must not stall the edge.
    for(double sign:{-1.,1.}){
        edge.stop();
        edge.resize(1037,1037+44*sign);
        edge.follow(20.450*sign,true,1,100);
        edge.follow(20.154*sign,true,1,103.277);
        edge.follow(19.807*sign,true,1,106.554);
        assert(edge.follow(19.398*sign,true,1,111.469)==18*sign);
        // Missing a present can double the interval without repeating
        // a sample or exceeding the previous predicted movement.
        edge.stop();
        edge.resize(1037,1037+44*sign);
        edge.follow(22*sign,true,1,100);
        edge.follow(21*sign,true,1,103.277);
        assert(edge.follow(19*sign,true,1,111.469)==17*sign);
        // A slow frame can cover the same distance as the preceding
        // fast one. Reusing the shorter period here overshoots by 2 DIP.
        edge.stop();
        edge.resize(1037,1037+44*sign);
        edge.follow(22*sign,true,1,100);
        edge.follow(20*sign,true,1,103.2768);
        assert(edge.follow(18*sign,true,1,111.4688)==16*sign);
        // Sustained slower motion must not inherit the fast cadence.
        assert(edge.follow(16*sign,true,1,118.4688)==14*sign);
        assert(edge.follow(14*sign,true,1,125.4688)==12*sign);
        edge.stop();
        edge.resize(1037,1037+44*sign);
        edge.follow(22*sign,true,1,100);
        edge.follow(20*sign,true,1,104);
        assert(edge.follow(18*sign,true,1,113)==16*sign);
        // Slower samples retain the single-step fallback.
        assert(edge.follow(16*sign,true,1,128)==14*sign);
        assert(edge.follow(0,true,1,145)==0);
    }
    // A delayed native update can combine several frames. Do not
    // project that whole distance again, then wait for Start to catch up.
    for(double sign:{-1.,1.}){
        edge.stop();
        edge.resize(1037,1037+44*sign);
        edge.follow(16.74*sign,true,1,100);
        edge.follow(15.66*sign,true,1,104);
        for(int ms:{109,112,117,122})edge.follow(15.66*sign,true,1,ms);
        const double resumed=sign*edge.follow(9.26*sign,true,1,127);
        assert(resumed>=7 && resumed<=9);
        const double next=sign*edge.follow(8.42*sign,true,1,130);
        assert(next<=resumed && next>=6);
        assert(edge.follow(0,true,1,134)==0);
    }
    // followStart samples before it subscribes to Rendering.
    edge.resize(1037,1081);
    assert(edge.follow(0)==22 && edge.follow(21.9)==21.9);
    assert(edge.follow(21.1,true,1,10000)==20);
    assert(edge.follow(20.1,true,1,10004)==18);
    assert(edge.follow(0,true,1,10008)==0);
    auto glass=std::make_shared<Node>();
    edge.surface=glass;
    edge.until=1000;
    edge.stop();
    assert(glass->released && edge.surface.expired() && !edge.until && !edge.displacement);
    lifecycle::checkRemoval();
    checkWatcher();
    g_taskbarSurfaceSubclassedWindows.insert(bar);
    for(now=0;now<100;++now)mouseWakeProc(0,WM_MOUSEMOVE,0);
    assert(calls==1 && due==USER_TIMER_MINIMUM);
    auto& state=hostMotion[bar];
    state.settled=true; state.cursor=lastCursor; state.revision=geometryRevision;
    stationary(bar,true);
    assert(!passes && interval==USER_TIMER_MINIMUM);
    stationary(bar,false);
    assert(!passes && interval>0 && interval<50);
    ++geometryRevision;
    stationary(bar,false);
    assert(passes==1);
    stationary(other,false);
    assert(passes==2);
    stationary(bar,false);
    assert(passes==2);
    MOUSEHOOKSTRUCT input{};
    input.pt=lastCursor;
    mouseWakeProc(0,WM_LBUTTONUP,(LPARAM)&input);
    stationary(bar,false);
    assert(passes==3 && !state.settled);
    now+=290;
    for(int i=0;i<4;++i)state.finishFrame(now,false);
    assert(state.trackUntil);
    // Late native motion must reset the stable-frame count after 300ms.
    for(int i=0;i<16;++i){
        now+=16;
        state.finishFrame(now,true);
        stationary(bar,false);
        assert(state.trackUntil && !state.settled);
    }
    for(int i=0;i<4;++i)state.finishFrame(now+=16,false);
    assert(!state.trackUntil);
    state.beginReflow(now);
    // A second resize just before timeout gets its own observation window.
    state.beginReflow(now+=950);
    now+=100;
    for(int i=0;i<4;++i)state.finishFrame(now+=16,false);
    assert(state.trackUntil);
    state.finishFrame(now+=850,true);
    assert(!state.trackUntil);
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
    moveOK=false;
    assert(!SetWindowPosHook(bar,nullptr,0,0,1,1,SWP_NOMOVE));
    assert(panels[bar].moved && !panels[bar].positioning);
    moveOK=true;
    ignoreMove=true;
    assert(SetWindowPosHook(bar,nullptr,0,0,1,1,SWP_NOMOVE));
    assert(panels[bar].moved && !panels[bar].positioning);
    ignoreMove=false;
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
