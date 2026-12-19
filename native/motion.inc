namespace prism {
using F=FrameworkElement;
using V=Media::VisualTreeHelper;
using Rect=wf::Rect;

bool Allowed() {
    OSVERSIONINFOW version{sizeof(version)};
    using RtlGetVersion = LONG(WINAPI*)(OSVERSIONINFOW*);
    auto query = reinterpret_cast<RtlGetVersion>(
        GetProcAddress(GetModuleHandleW(L"ntdll.dll"), "RtlGetVersion"));
    if (!query || query(&version) != 0 || version.dwBuildNumber != 26300) {
        Wh_Log(L"Unsupported build %lu", version.dwBuildNumber);
        return false;
    }
    HIGHCONTRASTW hc{sizeof(hc)};
    if (SystemParametersInfoW(SPI_GETHIGHCONTRAST,sizeof(hc),&hc,0) &&
        (hc.dwFlags & HCF_HIGHCONTRASTON)) return false;
    return true;
}
UINT_PTR timerId(){return reinterpret_cast<UINT_PTR>(&g_taskbarSurfaceSubclassedWindows);}
thread_local bool plates=false;
// Closed form of a critically damped spring. Units are seconds and DIPs.
inline void smoothMotion(double& x,double& v,double goal,double dt,double omega,double eps){
    double d=x-goal,k=v+omega*d,decay=std::exp(-omega*dt);
    x=goal+(d+k*dt)*decay;
    v=(v-omega*k*dt)*decay;
    if(std::abs(x-goal)<eps && std::abs(v)<eps*omega){x=goal;v=0;}
}
struct Node {
    winrt::weak_ref<F> weak;
    std::wstring kind;
    Media::CompositeTransform transform{nullptr};
    Media::Transform previous{nullptr};
    bool unset=true;
    double scale=1, offset=0;
    double zoomSpeed=0,offsetSpeed=0;
    std::chrono::steady_clock::time_point stamp{};
    bool lit=false;
    double desktopLight=0;
    void release() noexcept {
        if(transform) try {
            if(auto e=weak.get();e && e.RenderTransform()==transform){
                if(unset)e.ClearValue(UIElement::RenderTransformProperty());
                else e.RenderTransform(previous);
            }
        } catch(...) {}
        transform=nullptr;previous=nullptr;scale=1;offset=0;zoomSpeed=offsetSpeed=0;stamp={};
    }
};
thread_local std::unordered_map<ElementId,std::shared_ptr<Node>> nodes;
thread_local bool debug=false, busy=false, enabled=true;
thread_local int radius=96, peak=130;
thread_local ULONGLONG ready=0, lastReport=0;
thread_local HWND fastWindow=nullptr;
thread_local POINT lastCursor{-1,-1};
thread_local bool settled=false;
thread_local bool recorded=false;
thread_local uint64_t anchorCalls=0,anchorComputes=0,anchorHits=0;
thread_local ULONGLONG anchorPerfStart=0,lastAnchorPerf=0;
struct AnchorCache {
    winrt::weak_ref<F> button;
    FrameworkElement::LayoutUpdated_revoker layoutRevoker{};
    uint64_t revision=0;
    ULONGLONG computedAt=0;
    HWND island=nullptr;
    POINT point{};
    RECT window{};
    UINT dpi=0;
    bool visible=false;
    bool found=false;
};
thread_local std::unordered_map<HWND,AnchorCache> anchorCache;
thread_local uint64_t anchorRevision=1;
// Diagnostic mode only. A layout transform can be read back reliably only
// after the compositor has processed a frame.
struct Sample {
    std::weak_ptr<Node> tested;
    int phase=0;
    double original=0, scaled=0, localWidth=0;
};
thread_local Sample sample;
struct Probe {
    int glass=0,edge=0,round=0,grid=0,pipe=0,dateHidden=0,images=0,eligible=0,transform=0;
    int light=0;
};
void inspect(F const& e,int depth,Probe& p,bool chevron=false) {
    if(!e || depth>12)return;
    auto name=e.Name();
    if(name==L"InnerTextBlock" && chevron){
        if(auto t=e.try_as<Controls::TextBlock>()){
            auto text=t.Text();
            if(text.size()==1 && text[0]>=0xE000 && text[0]<=0xF8FF)p.grid=int(text[0]);
        }
    }
    if(!chevron){
        if(auto grid=e.try_as<Controls::Grid>()){
            auto b=grid.Background();
            p.glass|=b&&bool(b.try_as<Media::XamlCompositionBrushBase>());
            p.edge|=bool(grid.BorderBrush());
            p.round=std::max(p.round,(int)grid.CornerRadius().TopLeft);
        }
    }
    int size=V::GetChildrenCount(e);
    for(int i=0;i<size && i<32;i++){
        auto child=V::GetChild(e,i);
        if(child)inspect(child.try_as<F>(),depth+1,p,chevron);
    }
}
void observe(ElementId id, F const& e) noexcept {
    if(prismConfig::host != prismConfig::Host::Explorer) return;
    try {
        if(nodes.contains(id)) return;
        auto cls=winrt::get_class_name(e);
        std::wstring kind;
        if(cls==L"Taskbar.TaskListButton"){if(!debug)return;kind=L"button";}
        else if(cls==L"Taskbar.TaskbarFrame"){if(!debug)return;kind=L"frame";}
        else if(cls==L"SystemTray.SystemTrayFrame"){if(!debug)return;kind=L"tray";}
        else if(cls==L"SystemTray.ChevronIconView"){if(!debug)return;kind=L"chevron";}
        else if(cls==L"SystemTray.OmniButton"){
            if(e.Name()!=L"ControlCenterButton")return;
            kind=L"quickSettings";
        }
        else if(cls==L"Taskbar.TaskbarBackground"){
            if(!debug||e.Name()!=L"BackgroundControl")return;
            kind=L"surface";
        }
        else if(cls==L"SystemTray.Stack"){
            if(!debug||e.Name()!=L"ShowDesktopStack")return;
            kind=L"desktop";
        }
        else if(cls==L"Taskbar.TaskbarExtensionElement"){if(!debug)return;kind=L"extension";}
        else if(cls==L"Taskbar.ExperienceToggleButton"){if(!debug)return;kind=L"toggle";}
        else {
            // Names are read once and only for classes which still need them.
            auto name=e.Name();
            if(name==L"BackgroundFill"){
                if(!e.try_as<Shapes::Rectangle>())return;
                kind=L"glare";
            }else if(name==L"ShowDesktopPipe")kind=L"pipe";
            else if(name==L"Icon"){
                if(!e.try_as<Controls::Image>())return;
                kind=L"image";
            }else if(debug){
                if(name==L"TaskbarFrameRepeater")kind=L"repeater";
                else if(name==L"SystemTrayFrameGrid")kind=L"traygrid";
                else if(name==L"TimeInnerTextBlock")kind=L"time";
                else if(name==L"DateInnerTextBlock")kind=L"date";
                else return;
            }else return;
        }
        auto n=std::make_shared<Node>(); n->weak=winrt::make_weak(e); n->kind=std::move(kind);
        nodes.emplace(id,n);settled=false;
        if(n->kind==L"quickSettings")++anchorRevision;
    }catch(...){}
}
void forget(ElementId id) noexcept {
    auto i=nodes.find(id); if(i==nodes.end())return;
    bool anchor=i->second->kind==L"quickSettings";
    auto n=i->second;nodes.erase(i);n->release();
    if(anchor)++anchorRevision;
}
void clearQuickSettingsAnchors() noexcept {
    for(auto h:g_taskbarSurfaceSubclassedWindows){
        quickSettings::ClearAnchor(h);
    }
}
void stop() noexcept {
    for(auto h:g_taskbarSurfaceSubclassedWindows){
        KillTimer(h,timerId());
        quickSettings::ClearAnchor(h);
    }
    for(auto& [hwnd,cache]:anchorCache){
        try{if(cache.layoutRevoker)cache.layoutRevoker.revoke();}catch(...){}
    }
    anchorCache.clear();
    ++anchorRevision;
    auto old=std::move(nodes);
    for(auto& [id,n]:old)n->release();
    ResetThreadLocal(nodes);sample={};ready=lastReport=0;fastWindow=nullptr;settled=false;recorded=false;
    anchorCalls=anchorComputes=anchorHits=0;anchorPerfStart=lastAnchorPerf=0;
}
F parent(F const& e){
    auto p=V::GetParent(e);
    return p?p.try_as<F>():nullptr;
}
F buttonFor(F e){
    for(int i=0;i<6 && e;i++){
        e=parent(e);
        if(e && winrt::get_class_name(e)==L"Taskbar.TaskListButton")return e;
    }
    return nullptr;
}
Rect bounds(F const& e, UIElement const& root) {
    return e.TransformToVisual(root).TransformBounds({0,0,(float)e.ActualWidth(),(float)e.ActualHeight()});
}

void updateQuickSettingsAnchor(HWND taskbar) {
    ++anchorCalls;
    const ULONGLONG now=GetTickCount64();
    auto [it,inserted]=anchorCache.try_emplace(taskbar);
    auto& cache=it->second;
    RECT window{};
    if(!GetWindowRect(taskbar,&window)){
        cache.found=false;
        quickSettings::ClearAnchor(taskbar);
        return;
    }
    const UINT dpi=GetDpiForWindow(taskbar);
    bool visible=false;
    try{
        auto cached=cache.button.get();
        visible=cached && cached.Visibility()==Visibility::Visible;
    }catch(...){}
    constexpr ULONGLONG refreshMs=1000;
    const bool changed=cache.revision!=anchorRevision || cache.dpi!=dpi ||
        cache.visible!=visible || cache.window.left!=window.left ||
        cache.window.top!=window.top || cache.window.right!=window.right ||
        cache.window.bottom!=window.bottom || !cache.computedAt ||
        now-cache.computedAt>=refreshMs;
    if(!changed){
        ++anchorHits;
        if(cache.found)quickSettings::PublishAnchor(taskbar,cache.point);
        else quickSettings::ClearAnchor(taskbar);
        return;
    }
    ++anchorComputes;
    try{if(cache.layoutRevoker)cache.layoutRevoker.revoke();}catch(...){}
    cache.layoutRevoker={};
    cache.revision=anchorRevision;
    cache.computedAt=now;
    cache.window=window;
    cache.dpi=dpi;
    cache.visible=false;
    cache.found=false;
    cache.island=nullptr;
    cache.point={};
    for (const auto& [id, node] : nodes) {
        if (node->kind != L"quickSettings") continue;
        auto button = node->weak.get();
        if (!button) continue;
        cache.button=winrt::make_weak(button);
        bool buttonVisible=false;
        try{buttonVisible=button.Visibility()==Visibility::Visible;}catch(...){}
        if(!buttonVisible)continue;
        cache.visible=true;
        try{
            cache.layoutRevoker=button.LayoutUpdated(winrt::auto_revoke,
                [](auto&&,auto&&){++anchorRevision;});
        }catch(...){}
        try{
            auto root = button.XamlRoot();
            if (!root || !root.Content()) continue;
            auto island = ResolveClickThroughIslandHwnd(root);
            if (!island || GetAncestor(island, GA_ROOT) != taskbar) continue;
            const auto box = bounds(button, root.Content());
            const double scale = root.RasterizationScale();
            if (!(box.Width > 0 && box.Height > 0 && scale > 0) ||
                !std::isfinite(box.X) || !std::isfinite(box.Y)) continue;
            POINT point{std::lround((box.X + box.Width / 2) * scale),
                        std::lround(box.Y * scale)};
            if(ClientToScreen(island,&point) && ScreenToClient(taskbar,&point)){
                cache.island=island;
                cache.point=point;
                cache.found=true;
                break;
            }
        }catch(...){continue;}
    }
    if(cache.found)quickSettings::PublishAnchor(taskbar,cache.point);
    else quickSettings::ClearAnchor(taskbar);
}
bool animate(Node& n,F const& e,double target,double shift) {
    if(!n.transform){
        if(target<=1.001 && std::abs(shift)<.05) return false;
        // Only take over a default or identity matrix. Do not touch a binding
        // or a transform authored by the shell or another mod.
        auto prop=UIElement::RenderTransformProperty();
        auto local=e.ReadLocalValue(prop);
        n.unset=local==DependencyProperty::UnsetValue();
        auto prev=e.RenderTransform();
        if(!n.unset && local && !local.try_as<Media::Transform>())return false;
        if(prev){
            auto matrix=prev.try_as<Media::MatrixTransform>();
            if(!matrix)return false;
            auto m=matrix.Matrix();
            if(m.M11!=1||m.M22!=1||m.M12||m.M21||m.OffsetX||m.OffsetY)return false;
        }
        Media::CompositeTransform t;
        t.CenterX(e.ActualWidth()/2);t.CenterY(e.ActualHeight()*(plates?.5:.64));
        n.previous=prev;e.RenderTransform(t);n.transform=t;
    }
    if(e.RenderTransform()!=n.transform){n.release();return false;}
    auto now=std::chrono::steady_clock::now();
    double dt=std::chrono::duration<double>(now-n.stamp).count();
    if(dt>.09)dt=.016;
    n.stamp=now;
    double omega=target>n.scale?34.:29.;
    smoothMotion(n.scale,n.zoomSpeed,target,dt,omega,.0008);
    smoothMotion(n.offset,n.offsetSpeed,shift,dt,omega,.015);
    if(n.scale==1 && n.offset==0){n.release();return false;}
    n.transform.ScaleX(n.scale);n.transform.ScaleY(n.scale);
    n.transform.TranslateX(n.offset);
    return true;
}
// The light shares the native end cap's bounds. Keep the input grid
// unchanged and the separator above it at a fixed width.
Media::LinearGradientBrush endLight(F const& pipe){
    auto grid=parent(pipe);if(!grid)return nullptr;
    int count=V::GetChildrenCount(grid);
    for(int i=0;i<count;i++){
        auto layer=V::GetChild(grid,i).try_as<Controls::Grid>();
        if(!layer || layer.Name()!=L"ContentGrid" || !layer.Background())continue;
        auto brush=layer.Background().try_as<Media::LinearGradientBrush>();
        if(brush && brush.GradientStops().Size()==6)return brush;
    }
    return nullptr;
}
double lightTarget(int state){return state==1?.86:state==2?1.:0.;}
bool paintDesktop(F const& f,double light){
    auto brush=endLight(f);
    if(!brush)return false;
    if(brush.Opacity()!=light)brush.Opacity(light);
    return true;
}
int desktopState(Rect const& r,double x,double y,bool pressed){
    if(x<r.X || x>=r.X+r.Width || y<r.Y || y>=r.Y+r.Height)return 0;
    return pressed?2:1;
}
void updateDesktop(HWND h,RECT screen,POINT pt,bool inHost){
    for(auto const& [id,n]:nodes){
        if(n->kind!=L"pipe"||(!inHost && !n->desktopLight))continue;
        auto f=n->weak.get();if(!f)continue;
        auto xr=f.XamlRoot();if(!xr||!xr.Content())continue;
        auto island=ResolveClickThroughIslandHwnd(xr);
        if(island && GetAncestor(island,GA_ROOT)!=h)continue;
        if(!island && g_taskbarSurfaceSubclassedWindows.size()>1)continue;
        int next=0;
        if(inHost){
            auto grid=parent(f);if(!grid)continue;
            auto box=bounds(grid,xr.Content());
            double dpi=GetDpiForWindow(h)/96.;
            if(dpi<=0)continue;
            next=desktopState(box,(pt.x-screen.left)/dpi,(pt.y-screen.top)/dpi,false);
            if(next){
                if(GetAncestor(WindowFromPoint(pt),GA_ROOT)!=h)next=0;
                else if(GetAsyncKeyState(GetSystemMetrics(SM_SWAPBUTTON)?VK_RBUTTON:VK_LBUTTON)&0x8000)next=2;
            }
        }
        double target=lightTarget(next),level=n->desktopLight;
        if(level==0 && !next)continue;
        auto now=std::chrono::steady_clock::now();
        double elapsed=std::chrono::duration<double>(now-n->stamp).count();
        n->stamp=now;
        if(!enabled || next==2)level=target;
        else{
            double dt=elapsed>.10?.016:elapsed;
            level+=(target-level)*(1-std::exp(-dt*(target>level?31.:20.)));
            if(std::abs(target-level)<.006)level=target;
        }
        if(paintDesktop(f,level))n->desktopLight=level;
    }
}
void tick(HWND h) noexcept {
    if(!g_initializedForThread||busy||!g_taskbarSurfaceSubclassedWindows.contains(h))return;
    busy=true;
    struct Guard{~Guard(){busy=false;}} guard;
    try {
        const auto now=GetTickCount64();
        if(!ready)ready=now+850;
        RECT screen{};POINT pt{};
        if(!GetWindowRect(h,&screen))return;
        if (quickSettings::Enabled()) {
            if(!anchorPerfStart)anchorPerfStart=now;
            updateQuickSettingsAnchor(h);
            if(debug && now-lastAnchorPerf>=1000){
                lastAnchorPerf=now;
                wchar_t perf[180];
                swprintf_s(perf,L"Calls=%llu Compute=%llu Hits=%llu ElapsedMs=%llu CallsPerSec=%.1f ComputePerSec=%.1f Nodes=%zu",
                    (unsigned long long)anchorCalls,(unsigned long long)anchorComputes,(unsigned long long)anchorHits,
                    (unsigned long long)(now-anchorPerfStart),
                    (now-anchorPerfStart)?anchorCalls*1000.0/(now-anchorPerfStart):0.0,
                    (now-anchorPerfStart)?anchorComputes*1000.0/(now-anchorPerfStart):0.0,nodes.size());
                Wh_SetStringValue(L"QuickSettingsPerf",perf);
            }
        }
        const bool inHost=IsWindowVisible(h) &&
            GetCursorPos(&pt) && PtInRect(&screen,pt) &&
            MonitorFromPoint(pt,MONITOR_DEFAULTTONULL)==MonitorFromWindow(h,MONITOR_DEFAULTTONEAREST) &&
            screen.right-screen.left>screen.bottom-screen.top;
        updateDesktop(h,screen,pt,inHost);
        const bool inside=enabled && inHost;
        bool report=debug && now>=ready && lastReport==0 && (!inside || now-ready>=3000);
        if(debug && sample.phase){
            if(auto n=sample.tested.lock()){
                if(auto e=n->weak.get()){
                    auto xr=e.XamlRoot();
                    if(xr && xr.Content()){
                        auto r=bounds(e,xr.Content());
                        if(sample.phase==1){
                            sample.scaled=r.Width;
                            if(n->transform){
                                sample.localWidth=n->transform.TransformBounds({0,0,(float)e.ActualWidth(),(float)e.ActualHeight()}).Width;
                            }
                            n->release();
                            sample.phase=2;
                            return;
                        }
                        int result=0;
                        if(sample.scaled>sample.original+.5)result=1;
                        if(result && std::abs(sample.original-r.Width)<.03)result=2;
                        wchar_t info[256];
                        swprintf_s(info,L"Before=%.2f During=%.2f Matrix=%.2f After=%.2f Transform=%d",sample.original,sample.scaled,sample.localWidth,(double)r.Width,result);
                        Wh_SetStringValue(L"MotionCheck",info);
                    }
                }
            }
            sample={};
        }
        if(!inside && !report && std::none_of(nodes.begin(),nodes.end(),
            [](auto const& p){return p.second->lit||bool(p.second->transform);})){
            if(fastWindow==h){SetTimer(h,timerId(),32,nullptr);fastWindow=nullptr;settled=false;}
            return;
        }
        if(inside && fastWindow!=h){
            if(fastWindow && g_taskbarSurfaceSubclassedWindows.contains(fastWindow))SetTimer(fastWindow,timerId(),32,nullptr);
            SetTimer(h,timerId(),USER_TIMER_MINIMUM,nullptr);fastWindow=h;settled=false;
        }
        if(inside && !report && settled && lastCursor.x==pt.x && lastCursor.y==pt.y)return;
        if(inside){lastCursor=pt;settled=true;}else if(fastWindow==h)settled=false;
        std::vector<std::shared_ptr<Node>> copy;
        copy.reserve(nodes.size());
        for(auto& [id,n]:nodes)copy.push_back(n);
        std::wstring layout;
        int count=0;
        Probe probe;
        for(auto const& item:copy)try{
            auto& n=*item;
            if(!report && n.kind!=L"image" && n.kind!=L"glare")continue;
            auto e=n.weak.get();
            if(!e){n.release();continue;}
            auto xr=e.XamlRoot();if(!xr){n.release();continue;}
            auto content=xr.Content();if(!content)continue;
            auto island=ResolveClickThroughIslandHwnd(xr);
            if(island && GetAncestor(island,GA_ROOT)!=h)continue;
            if(!island && g_taskbarSurfaceSubclassedWindows.size()>1)continue;
            const double dpi=(double)GetDpiForWindow(h)/96.0;
            if(n.kind==L"glare"){
                auto rect=e.try_as<Shapes::Rectangle>();
                auto fill=rect ? rect.Fill() : nullptr;
                auto brush=fill ? fill.try_as<Media::LinearGradientBrush>() : nullptr;
                if(!brush || brush.GradientStops().Size()!=3 ||
                   brush.GradientStops().GetAt(1).Color().A!=0x27)continue;
                auto r=bounds(e,content);
                if(r.Width<10)continue;
                probe.light=1;
                const float u=float(((pt.x-screen.left)/dpi-r.X)/r.Width);
                const float spread=std::min(.42f,96.f/r.Width);
                if(inside && u>=0 && u<=1){
                    brush.StartPoint({u-spread,0});brush.EndPoint({u+spread,0});n.lit=true;
                }else if(n.lit){
                    brush.StartPoint({-2,0});brush.EndPoint({-1,0});n.lit=false;
                }
                continue;
            }
            if(report){
                if(n.kind==L"surface")inspect(e,0,probe);
                if(n.kind==L"chevron")inspect(e,0,probe,true);
                if(n.kind==L"pipe")probe.pipe=e.Visibility()==Visibility::Visible && e.Opacity()>.9 && e.ActualWidth()>0;
                if(n.kind==L"date")probe.dateHidden=e.Visibility()==Visibility::Collapsed;
            }
            if(report && layout.size()<1550){
                auto r=bounds(e,content);
                wchar_t line[160];
                swprintf_s(line,L"%s(%.0f,%.0f,%.0f,%.0f) ",n.kind.c_str(),r.X,r.Y,r.Width,r.Height);
                layout+=line;
            }
            if(n.kind!=L"image")continue;
            if(report && e.ActualWidth()>8){
                probe.images++;
                if(auto b=buttonFor(e);b && bounds(b,content).X>=0){
                    probe.eligible++;
                    if(enabled && !sample.phase && !n.transform && peak>100 && !inside){
                        auto before=bounds(e,content);
                        if(animate(n,e,1.25,.5) && n.transform && n.transform.ScaleX()>1.01){
                            sample.tested=item;
                            sample.phase=1;sample.original=before.Width;
                            probe.transform=1;
                            Wh_SetStringValue(L"MotionCheck",L"Pending=1");
                            continue;
                        }
                    }
                }
            }
            double goal=1,shift=0;
            if(inside && peak>100 && e.ActualHeight()>8 && e.ActualWidth()>8 && e.Visibility()==Visibility::Visible){
                if(auto b=buttonFor(e)){
                    auto box=bounds(b,content);
                    if(box.Width>16 && box.Width<86 && box.Height>12){
                        double delta=(pt.x-screen.left)/dpi-(box.X+box.Width/2);
                        double t=std::clamp(std::abs(delta)/radius,0.,1.);
                        double wave=(1-t)*(1-t)*(1+2*t);
                        double cap=std::min({peak*.01,(box.Height-12.)/e.ActualHeight(),
                                             (box.Width-2.)/e.ActualWidth()});
                        if(plates)cap=std::min(cap,30./std::max(e.ActualWidth(),e.ActualHeight()));
                        goal+=std::max(0.,cap-1)*wave;
                        if(!plates)shift=-std::clamp(delta/box.Width,-1.,1.)*wave*2.;
                    }
                }
            }
            if(animate(n,e,goal,shift))count++;
            if(inside && n.transform && (n.scale!=goal || n.offset!=shift))settled=false;
        }catch(...){item->release();}
        if(debug && count && !recorded){recorded=true;Wh_SetIntValue(L"Magnified",count);}
        if(report && !layout.empty()){
            if(!probe.transform)Wh_SetStringValue(L"MotionCheck",inside?L"CursorInside=1":L"NoSample=1");
            lastReport=now;Wh_SetStringValue(L"Layout",layout.c_str());
            wchar_t data[300];
            swprintf_s(data,L"Tick=%u Process=%u Active=%d Glass=%d Edge=%d Radius=%d Chevron=%04X Desktop=%d DateHidden=%d Images=%d Eligible=%d Transform=%d Light=%d",
                (unsigned)GetTickCount(),(unsigned)GetCurrentProcessId(),(int)enabled,probe.glass,probe.edge,probe.round,probe.grid,probe.pipe,probe.dateHidden,probe.images,probe.eligible,probe.transform,probe.light);
            Wh_SetStringValue(L"Probe",data);
        }
    }catch(...) {Wh_Log(L"Skipping a layout pass");}
}
} // namespace prism
