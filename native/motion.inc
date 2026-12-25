#include <winrt/Windows.UI.Xaml.Automation.h>
#include <winrt/Windows.UI.Xaml.Media.Media3D.h>
namespace prism {
using F=FrameworkElement;
using V=Media::VisualTreeHelper;
using Rect=wf::Rect;
std::atomic<bool> shuttingDown{false};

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
inline double taskbarX(long screenX,long origin,double dpi){
    return (screenX-origin)/dpi;
}
struct IconTarget {
    static constexpr double clearance=2.; // DIP on each side of the image.
    double scale=1, shift=0, slotWidth=0, slotCenter=0;
    bool following=false;
    static bool canHover(bool exiting,bool trayKnown,bool sameRoot,double x,double trayLeft){
        return !exiting && (!trayKnown || (sameRoot && x<trayLeft));
    }
    static double wave(double delta,double radius,double trayDistance,double padding){
        const double t=std::abs(delta)/radius;
        if(t>=1 || trayDistance<=0)return 0;
        // Broad shoulders keep the neighbours involved. The value and
        // slope still reach zero at the configured radius.
        const double t2=t*t;
        const double influence=(1-t2)*(1-t2)*(1+.75*t2);
        // Fade the entire wave across the button's outer padding.
        if(trayDistance>=padding)return influence;
        const double u=trayDistance/padding;
        return influence*u*u*(3-2*u);
    }
    static double pivotY(double height,bool plates,double zoom=1){
        // Lift with the scale itself, without a separate Y animation.
        if(plates)return height*.5;
        return height*(zoom<1?.64:5./6.);
    }
    void hover(double delta,double radius,double trayDistance,double boxWidth,double width,double cap,bool plates){
        // A button left behind by the wave is still following the pointer.
        // Only leaving the app area should start the softer release.
        following=true;
        const double weight=wave(delta,radius,trayDistance,(boxWidth-width)*.5);
        const double growth=std::max(0.,cap-1)*weight;
        scale=1+growth;
        if(plates || !growth)return;
        // Couple the push to the actual enlargement. Ease into the outer
        // limit so the adjacent icons don't snap when the pointer reverses.
        const double d=std::clamp(delta/(1.5*boxWidth),-1.,1.);
        const double push=.75*width*growth*d*(1.5-.5*d*d);
        const double room=std::max(0.,(boxWidth-width*scale)*.5-1);
        shift=-std::clamp(push,-room,room);
    }
    double safeShift(double width,double zoom,double dx) const {
        const double slack=std::max(0.,slotWidth-zoom*width)*.5;
        return std::clamp(dx,slotCenter-slack,slotCenter+slack);
    }
    void fitTarget(double width){
        scale=std::min(scale,slotWidth/width);
        shift=safeShift(width,scale,shift);
    }
    void avoidTray(double right,double trayLeft,double boxWidth,double iconWidth){
        if(right+2*clearance<=trayLeft)return;
        const double overlap=std::max(0.,right-trayLeft);
        // A narrow native button must still settle at 1x with zero offset.
        const double room=std::max(iconWidth,boxWidth-2*clearance)-overlap;
        // Slide the last sliver left instead of snapping back to full size.
        slotWidth=std::max(room,4.);
        slotCenter=(room-slotWidth-overlap)*.5;
        fitTarget(iconWidth);
    }
    // Preserve the smallest displacement required by the tray at 1x.
    double restCenter(double width) const {
        return slotWidth?safeShift(width,1,0):0;
    }
    void limitGrowth(double width,double extra){
        if(slotWidth && slotWidth<=width)return;
        const double half=width*.5+extra;
        const double center=restCenter(width);
        double left=center-half,right=center+half;
        if(slotWidth){
            left=std::max(left,slotCenter-slotWidth*.5);
            right=std::min(right,slotCenter+slotWidth*.5);
        }
        slotWidth=std::max(width,right-left);
        slotCenter=(left+right)*.5;
        fitTarget(width);
    }
    void constrain(double width,double& zoom,double& dx,double& zoomSpeed,double& speed) const {
        if(!slotWidth)return;
        const double available=slotWidth/width;
        if(zoom>available){zoom=available;zoomSpeed=0;}
        const double safe=safeShift(width,zoom,dx);
        if(dx!=safe){dx=safe;speed=0;}
    }
    void step(double width,double& zoom,double& dx,double& zoomSpeed,double& speed,double dt) const {
        // Drive the crest and both flanks at the same rate. Otherwise the
        // trailing icons stay magnified well after the pointer has passed.
        constexpr double follow=92.,release=35.;
        double omega=follow;
        const bool squeezed=scale<1 || zoom<1;
        if(squeezed)omega=scale>zoom?34.:29.;
        else if(!following && scale==1){
            omega=release;
            // A critically damped return stays above rest if
            // v + omega * (zoom - 1) >= 0. Keep the incoming velocity.
            if(zoomSpeed>0)omega=follow;
            else if(zoom>1)omega=std::max(release,-zoomSpeed/(zoom-1));
        }
        const double settle=squeezed?.03:.06;
        smoothMotion(zoom,zoomSpeed,scale,dt,omega,settle/width);
        smoothMotion(dx,speed,shift,dt,omega,settle);
        constrain(width,zoom,dx,zoomSpeed,speed);
    }
};
struct IconSlot {
    void* root;
    void* button;
    double center,width;
    IconTarget goal;
    double sweep=0;
    double scale=1,offset=0;
    double spaceNeeded() const {
        return std::max((scale-1)*width*.5+std::abs(offset),
                        (goal.scale-1)*width*.5+std::abs(goal.shift));
    }
};
template<class Icons>
void separateIcons(Icons& icons){
    std::sort(icons.begin(),icons.end(),[](const IconSlot& a,const IconSlot& b){
        if(a.root!=b.root)return std::less<void*>{}(a.root,b.root);
        if(a.center!=b.center)return a.center<b.center;
        return std::less<void*>{}(a.button,b.button);
    });
    // Multiple image layers in one button share the widest footprint.
    size_t previous=0;
    double previousRight=0,previousNeed=0;
    for(size_t first=0;first<icons.size();){
        auto& a=icons[first];
        size_t end=first;
        double left=a.center,right=a.center,need=0;
        while(end<icons.size() && icons[end].root==a.root && icons[end].button==a.button){
            auto& b=icons[end++];
            double center=b.center+b.goal.restCenter(b.width);
            left=std::min(left,center-b.width*.5-b.sweep);
            right=std::max(right,center+b.width*.5);
            need=std::max(need,b.spaceNeeded());
        }
        if(first && icons[previous].root==a.root){
            const double gap=std::max(0.,left-previousRight);
            // Split a contested gap equally, lending unused space to the other side.
            double share=gap*.5;
            if(previousNeed>share && need<share)share=std::min(previousNeed,gap-need);
            else if(need>share && previousNeed<share)share=std::max(previousNeed,gap-need);
            for(size_t i=previous;i<end;++i)
                icons[i].goal.limitGrowth(icons[i].width,i<first?share:gap-share);
        }
        previousRight=right;
        previousNeed=need;
        previous=first;
        first=end;
    }
}
struct Node {
    winrt::weak_ref<F> weak;
    std::wstring kind;
    Media::CompositeTransform transform{nullptr};
    Media::Media3D::CompositeTransform3D glass{nullptr};
    Media::Transform previous{nullptr};
    bool unset=true;
    double scale=1, offset=0;
    double zoomSpeed=0,offsetSpeed=0;
    std::chrono::steady_clock::time_point stamp{};
    bool lit=false;
    double desktopLight=0;
    int desktopTarget=0;
    double writtenScale=1,writtenOffset=0;
    HWND cachedIsland=nullptr;
    winrt::weak_ref<XamlRoot> cachedRoot;
    uint64_t boxRevision=0;
    Rect cachedBox{};
    winrt::weak_ref<F> button;
    bool removed=false,exiting=false;
    bool boxValid=false;
    FrameworkElement::LayoutUpdated_revoker layoutRevoker{};
    FrameworkElement::SizeChanged_revoker sizeRevoker{};
    std::unique_ptr<prismChevron::Alignment> chevron;
    struct Slide {
        using Matrix=wf::Numerics::float4x4;
        wuc::ExpressionAnimation animation{nullptr};
        float width=0,hold=0,home=0,dpi=0;
        static Matrix at(float dx,float span){
            auto m=Matrix::identity();
            m.m11=1-dx/span;
            m.m41=dx;
            return m;
        }
        // The XAML getter retains the base value during composition.
        bool owns(Matrix m) const {return m==at(hold,width);}
    };
    std::unique_ptr<Slide> slide;
    void stopSlide() noexcept {
        auto current=std::move(slide);
        if(!current)return;
        try{
            if(auto e=weak.get();e && current->owns(e.TransformMatrix())){
                if(current->animation)e.StopAnimation(current->animation);
                // StopAnimation can leave the last composed offset on the element.
                if(current->hold && current->owns(e.TransformMatrix()))e.TransformMatrix(Slide::Matrix::identity());
            }
        }catch(...){}
    }
    void release() noexcept {
        stopSlide();
        if(chevron)try{
            layoutRevoker.revoke();
            chevron->restore(weak.get());
            chevron.reset();
        }catch(...){}
        if(glass)try{
            if(auto e=weak.get();e && e.Transform3D()==glass)e.ClearValue(UIElement::Transform3DProperty());
        }catch(...){}
        glass=nullptr;
        if(transform) try {
            if(auto e=weak.get();e && e.RenderTransform()==transform){
                if(unset)e.ClearValue(UIElement::RenderTransformProperty());
                else e.RenderTransform(previous);
            }
        } catch(...) {}
        transform=nullptr;previous=nullptr;scale=1;offset=0;zoomSpeed=offsetSpeed=0;stamp={};
        writtenScale=1;writtenOffset=0;
    }
};
thread_local std::unordered_map<ElementId,std::shared_ptr<Node>> nodes;
bool isDockRoot(XamlRoot const& root) {
    if (!root) return false;
    bool surface = false, tray = false;
    for (const auto& [id, node] : nodes) {
        if (node->kind != L"surface" && node->kind != L"tray") continue;
        auto e = node->weak.get();
        if (!e || e.XamlRoot() != root) continue;
        surface |= node->kind == L"surface";
        tray |= node->kind == L"tray";
        if (surface && tray) return true;
    }
    return false;
}
bool belongsToHost(Node& n,XamlRoot const& root,HWND h){
    if(n.cachedRoot.get()!=root){
        n.boxValid=false;
        if(n.transform || n.glass || n.slide)n.release();
        n.cachedIsland=nullptr;
    }
    if(!n.cachedIsland || !IsWindow(n.cachedIsland)){
        n.boxValid=false;
        n.cachedIsland=ResolveClickThroughIslandHwnd(root);
        n.cachedRoot=winrt::make_weak(root);
    }
    return n.cachedIsland ? GetAncestor(n.cachedIsland,GA_ROOT)==h
                          : g_taskbarSurfaceSubclassedWindows.size()==1;
}
// Explicit highlight ownership: only rectangles registered when our own
// style write applies the moving gradient may be driven, and they carry their
// finish instead of being recognized by a hard-coded alpha in tick().
struct HighlightOwner {
    winrt::weak_ref<Shapes::Rectangle> element;
    prismMaterial::Finish finish{};
};
thread_local std::vector<HighlightOwner> highlightOwners;
thread_local uint64_t highlightSeen=0,highlightRejected=0;
thread_local uint64_t highlightClaims=0,highlightReleases=0;
thread_local uint64_t highlightCalls=0,highlightBadBrush=0,highlightBadAlpha=0;
HighlightOwner* highlightOwnerFor(Shapes::Rectangle const& rect) noexcept {
    for(auto& owner:highlightOwners)try{
        auto element=owner.element.get();
        if(element && element==rect)return &owner;
    }catch(...){}
    return nullptr;
}
size_t liveHighlightOwners() noexcept {
    size_t count=0;
    for(auto& owner:highlightOwners)try{if(owner.element.get())++count;}catch(...){}
    return count;
}
void setHighlightOwner(DependencyObject const& elementDo,wf::IInspectable const& value,bool styleValue){
    try{
        auto rect=elementDo.try_as<Shapes::Rectangle>();
        if(!rect)return;
        ++highlightCalls;
        size_t found=highlightOwners.size();
        for(size_t i=0;i<highlightOwners.size();++i){
            auto element=highlightOwners[i].element.get();
            if(element==rect){found=i;break;}
        }
        const auto current=prismMaterial::ReadRecipe(prismMaterial::Role::Dock);
        const auto& finish=current.recipe.finish;
        auto brush=(styleValue && value && value!=DependencyProperty::UnsetValue())
            ?value.try_as<Media::LinearGradientBrush>():nullptr;
        bool claim=false;
        if(brush && brush.GradientStops().Size()==3 &&
           brush.GradientStops().GetAt(1).Color().A==BYTE(finish.pointerAlpha))claim=true;
        if(claim){
            HighlightOwner owner{winrt::make_weak(rect),finish};
            if(found<highlightOwners.size())highlightOwners[found]=owner;
            else highlightOwners.push_back(owner);
            ++highlightClaims;
            return;
        }
        if(found==highlightOwners.size())return;
        if(!brush || brush.GradientStops().Size()!=3)++highlightBadBrush;
        else ++highlightBadAlpha;
        highlightOwners.erase(highlightOwners.begin()+found);
        ++highlightReleases;
        // Restore the inactive off-surface position immediately; the Styler
        // restores its own original brush value separately.
        if(brush && brush.GradientStops().Size()==3){
            brush.StartPoint({-2,0});brush.EndPoint({-1,0});
        }
        for(auto& [id,n]:nodes)try{
            if(n->kind==L"glare" && n->weak.get()==rect)n->lit=false;
        }catch(...){}
    }catch(...){}
}
thread_local bool debug=false, busy=false, enabled=true;
thread_local int radius=96, peak=130;
thread_local ULONGLONG ready=0, lastReport=0;
struct HostMotion {
    struct StartEdge {
        double displacement=0,sample=0;
        double sampleMs=0,previousStep=0,previousIntervalMs=0;
        ULONGLONG until=0;
        bool waiting=false,repeated=false,retarget=false;
        std::weak_ptr<Node> surface;
        Media::CompositionTarget::Rendering_revoker render{};
        void stop() noexcept {
            render.revoke();
            if(auto n=surface.lock())n->release();
            *this={};
        }
        static bool centered(double before,double after,double available){
            // Exclude the initial full-width shell surface and overflow.
            return before>0 && after>0 && before<available && after<available;
        }
        bool holdGlass() const {return waiting && !retarget;}
        void resize(double before,double after,bool linked=false){
            // Mid-slide expansion already has a live Offset. Holding the last
            // timer sample here would briefly rewind the glass.
            retarget=linked && after>before;
            // Preserve the previous left edge until the native transition starts.
            displacement+=(after-before)*.5;
            sample=displacement;
            sampleMs=previousStep=previousIntervalMs=0;
            repeated=false;
            waiting=true;
        }
        double follow(double delta,bool rendering=false,double dpi=1,double nowMs=0){
            if(waiting && displacement && delta==0)return displacement;
            if(rendering && !waiting && delta==sample){
                if(!sampleMs)sampleMs=nowMs;
                repeated=true;
                return displacement;
            }
            const double elapsed=nowMs-sampleMs;
            const double previous=displacement;
            const double previousLead=previous-sample;
            const double step=delta-sample;
            sample=delta;
            sampleMs=nowMs;
            waiting=false;
            displacement=std::abs(delta)<.05?0:delta;
            constexpr double leadMs=1000./120;
            const bool fastSample=rendering && !repeated && step*delta<0 && elapsed>0 && elapsed<leadMs;
            // At 240 Hz the native sample trails the submitted glass by
            // about two presents. A merged sample spans several presents.
            if(rendering && step*delta<0){
                const bool skipped=step*previousLead>0 && std::abs(step)>std::abs(previousLead)+.5/dpi;
                // RenderingTime can alternate short and long intervals at
                // a steady cadence. Average only consecutive fast samples.
                // An interval twice as long can contain a missed present.
                const bool adjacent=fastSample && elapsed<2*previousIntervalMs && previousIntervalMs<2*elapsed;
                const double period=adjacent?.5*(previousIntervalMs+elapsed):elapsed;
                double lead=period>0?std::clamp(leadMs/period,1.,2.):1.;
                if(repeated)lead=elapsed>leadMs?leadMs/elapsed:1.;
                else if(skipped)lead=1.;
                double move=step*lead;
                // At full cadence two future steps add three increments
                // of velocity. Bound the correction to half a step.
                if(lead>1 && previousStep*step>0){
                    const double limit=.5*std::abs(step);
                    move+=std::clamp(3*(step-previousStep),-limit,limit)*(lead-1);
                }
                if(std::abs(move)<std::abs(displacement))displacement+=move;
                if(previous*delta>0 && std::abs(previous)<std::abs(displacement))
                    displacement=previous;
            }
            previousIntervalMs=fastSample?elapsed:0;
            previousStep=fastSample?step:0;
            repeated=false;
            // Keep native subpixel samples for velocity, but redraw the
            // glass only when its edge moves to another device pixel.
            if(rendering)displacement=std::round(displacement*dpi)/dpi;
            return displacement;
        }
    } edge;
    POINT cursor{-1,-1};
    uint64_t revision=0;
    bool settled=false;
    double trayLeft=0;
    static constexpr ULONGLONG maxTrackMs=1000, initialTrackMs=300;
    ULONGLONG trackUntil=0;
    unsigned stableFrames=0;

    void beginReflow(ULONGLONG now){
        settled=false;
        stableFrames=0;
        trackUntil=now+maxTrackMs;
    }
    void finishFrame(ULONGLONG now,bool moving){
        if(!trackUntil)return;
        // Native transforms can start late and outlast the first 300 ms.
        if(moving || now+(maxTrackMs-initialTrackMs)<trackUntil)stableFrames=0;
        else ++stableFrames;
        if(now>=trackUntil || stableFrames>=4)trackUntil=0;
    }
};
thread_local std::unordered_map<HWND,HostMotion> hostMotion;
std::atomic<unsigned> motionVersion{0};
thread_local unsigned appliedMotionVersion=0;
thread_local bool recorded=false;
thread_local HHOOK mouseWakeHook=nullptr;
thread_local bool mouseWakeTried=false;
thread_local std::unordered_set<HWND> fastTimerHosts;
thread_local uint64_t motionTicks=0,motionFast=0,motionSlow=0,motionKill=0,motionWakes=0,motionButtons=0;
#ifdef PRISM_PROBE
thread_local ULONGLONG lastButtonTick=0;
thread_local int lastButtonMessage=0;
thread_local POINT lastButtonPoint{};
thread_local std::wstring lastTrayDetail;
thread_local std::wstring lastChevronProbe;
Rect bounds(F const& e, UIElement const& root);
std::wstring probeBrush(Media::Brush const& b){
    if(!b)return L"null";
    if(auto s=b.try_as<Media::SolidColorBrush>()){
        auto c=s.Color();wchar_t out[48];
        swprintf_s(out,L"#%02X%02X%02X%02X/%.3f",c.A,c.R,c.G,c.B,(double)s.Opacity());
        return out;
    }
    return std::wstring(L"type=")+winrt::get_class_name(b).c_str();
}
void probeChevron(ULONGLONG now) noexcept{
    try{
        std::wstring out;
        POINT pt{};GetCursorPos(&pt);
        wchar_t head[96];swprintf_s(head,L"Now=%llu Cursor=%ld,%ld ",(unsigned long long)now,pt.x,pt.y);
        out=head;
        for(auto const& [id,n]:nodes)if(n->kind==L"chevron"){
            auto e=n->weak.get();if(!e)continue;
            auto xr=e.XamlRoot();if(!xr||!xr.Content())continue;
            auto r=bounds(e,xr.Content());
            Rect background{},glyph{};
            wchar_t row[200];
            swprintf_s(row,L"view=%.1f,%.1f,%.1f,%.1f vis=%d op=%.3f ",(double)r.X,(double)r.Y,(double)r.Width,(double)r.Height,int(e.Visibility()),(double)e.Opacity());
            out+=row;
            auto walk=[&](auto&& self,FrameworkElement const& node,int depth)->void{
                if(depth>7)return;
                auto name=node.Name();
                if(auto icon=node.try_as<Controls::FontIcon>();icon && icon.Glyph()==L"\uED14" && icon.ActualWidth()>0)
                    glyph=bounds(node,xr.Content());
                if(name==L"InnerTextBlock" && node.Opacity()>0){
                    auto text=node.try_as<Controls::TextBlock>();
                    if(text && text.Text()==L"\uED14" && text.ActualWidth()>0)
                        glyph=bounds(node,xr.Content());
                }
                if(name==L"ContainerGrid"||name==L"BackgroundBorder"||name==L"ContentGrid"||name==L"ContentPresenter"){
                    auto rb=bounds(node,xr.Content());
                    if(name==L"BackgroundBorder")background=rb;
                    auto control=node.try_as<Controls::Control>();
                    auto panel=node.try_as<Controls::Panel>();
                    auto border=node.try_as<Controls::Border>();
                    wchar_t info[360];
                    swprintf_s(info,L"%s#%s(%.1f,%.1f,%.1f,%.1f v=%d op=%.3f",winrt::get_class_name(node).c_str(),name.c_str(),
                        (double)rb.X,(double)rb.Y,(double)rb.Width,(double)rb.Height,int(node.Visibility()),(double)node.Opacity());
                    out+=info;
                    if(panel){out+=L" bg="+probeBrush(panel.Background());}
                    if(border){out+=L" bb="+probeBrush(border.Background())+L" border="+probeBrush(border.BorderBrush());}
                    if(control){out+=L" focus="+std::to_wstring((int)control.FocusState());}
                    out+=L") ";
                }
                if(name==L"ContainerGrid"){
                    try{
                        auto groups=VisualStateManager::GetVisualStateGroups(node);
                        if(groups)for(uint32_t i=0;i<groups.Size();++i){
                            auto g=groups.GetAt(i);auto s=g.CurrentState();
                            out+=L"vs["+std::wstring(g.Name().c_str())+L"="+(s?std::wstring(s.Name().c_str()):L"-")+L"] ";
                        }
                    }catch(...){out+=L"vsError ";}
                }
                int count=V::GetChildrenCount(node);
                for(int i=0;i<count&&i<24;++i){
                    auto child=V::GetChild(node,i).try_as<FrameworkElement>();
                    if(child)self(self,child,depth+1);
                }
            };
            walk(walk,e,0);
            if(background.Width>0 && glyph.Width>0){
                swprintf_s(row,L"GridDelta=%.2f,%.2f ",
                    glyph.X+glyph.Width/2-(background.X+background.Width/2),
                    glyph.Y+glyph.Height/2-(background.Y+background.Height/2));
                out+=row;
            }
            out+=L" | ";
        }
        if(out!=lastChevronProbe){
            lastChevronProbe=out;
            Wh_SetStringValue(L"TrayChevron",out.c_str());
        }
    }catch(...){}
}
#endif
thread_local uint64_t geoReads=0,geoHits=0;
thread_local ULONGLONG motionPerfStart=0;
thread_local uint64_t anchorCalls=0,anchorComputes=0,anchorHits=0;
thread_local ULONGLONG anchorPerfStart=0,lastAnchorPerf=0;
// SetTimer replaces the deadline of an existing timer. Coalesce mouse packets
// until the first frame, including the wake from a slow guard timer.
void requestFrame(HWND h) noexcept {
    if(fastTimerHosts.contains(h))return;
    if(SetTimer(h,timerId(),USER_TIMER_MINIMUM,nullptr)){
        try{fastTimerHosts.insert(h);}catch(...){}
    }
}
LRESULT CALLBACK mouseWakeProc(int code,WPARAM message,LPARAM data){
    if(code>=0 && (message==WM_MOUSEMOVE || message==WM_LBUTTONDOWN ||
       message==WM_LBUTTONUP || message==WM_RBUTTONDOWN || message==WM_RBUTTONUP ||
       message==WM_MBUTTONDOWN || message==WM_MBUTTONUP || message==WM_MOUSEWHEEL)){
        ++motionWakes;
        if(message==WM_LBUTTONDOWN || message==WM_RBUTTONDOWN || message==WM_MBUTTONDOWN ||
           message==WM_LBUTTONUP || message==WM_RBUTTONUP || message==WM_MBUTTONUP){
            ++motionButtons;
            // Native button transforms continue after the click, even if
            // neither LayoutUpdated nor another pointer move is delivered.
            if(enabled && data){
                auto pt=reinterpret_cast<const MOUSEHOOKSTRUCT*>(data)->pt;
                for(auto& [host,state]:hostMotion){
                    RECT r{};
                    if(GetWindowRect(host,&r) && PtInRect(&r,pt))state.beginReflow(GetTickCount64());
                }
            }
#ifdef PRISM_PROBE
            lastButtonTick=GetTickCount64();lastButtonMessage=(int)message;
            GetCursorPos(&lastButtonPoint);
#endif
        }
        for(auto host:g_taskbarSurfaceSubclassedWindows)requestFrame(host);
    }
    return CallNextHookEx(nullptr,code,message,data);
}
void ensureMouseWakeHook(){
    if(mouseWakeTried)return;
    mouseWakeTried=true;
    mouseWakeHook=SetWindowsHookExW(WH_MOUSE,mouseWakeProc,nullptr,GetCurrentThreadId());
}
bool needsGuard(HWND h) noexcept {
    if(quickSettings::Enabled() || g_taskbarSurfaceSubclassedWindows.size()>1)return true;
    MONITORINFO info{sizeof(info)};
    RECT bar{};
    if(!GetWindowRect(h,&bar) ||
       !GetMonitorInfoW(MonitorFromWindow(h,MONITOR_DEFAULTTONEAREST),&info))return true;
    const RECT& w=info.rcWork;const RECT& m=info.rcMonitor;
    // Auto-hide leaves the work area at the screen edge. An OS reveal can make
    // the taskbar visible without a mouse message delivered to its window.
    if(bar.right-bar.left>bar.bottom-bar.top)
        return bar.top-m.top<m.bottom-bar.bottom ? w.top<=m.top : w.bottom>=m.bottom;
    return bar.left-m.left<m.right-bar.right ? w.left<=m.left : w.right>=m.right;
}
void schedule(HWND h,bool fast,bool retained) noexcept {
    if(fast){
        requestFrame(h);
        ++motionFast;
        return;
    }
    fastTimerHosts.erase(h);
    // The next move may be delivered to a different process after exit.
    if(retained || !mouseWakeHook){SetTimer(h,timerId(),32,nullptr);++motionSlow;}
    else if(debug || needsGuard(h)){SetTimer(h,timerId(),500,nullptr);++motionSlow;}
    else {KillTimer(h,timerId());++motionKill;}
}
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
void forgetHost(HWND h) noexcept {
    KillTimer(h,timerId());
    fastTimerHosts.erase(h);
    anchorCache.erase(h);
    if(auto i=hostMotion.find(h);i!=hostMotion.end()){
        i->second.edge.stop();
        hostMotion.erase(i);
    }
}
thread_local uint64_t anchorRevision=1;
thread_local uint64_t geometryRevision=1;
F buttonFor(F e);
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
void tick(HWND h) noexcept;
void forget(ElementId id) noexcept;
void observe(ElementId id, F const& e) noexcept {
    if(prismConfig::host != prismConfig::Host::Explorer) return;
    try {
        if(auto i=nodes.find(id);i!=nodes.end()){
            if(i->second->weak.get()==e)return;
            forget(id);
        }
        auto cls=winrt::get_class_name(e);
        std::wstring kind;
        Controls::Grid chevronGrid{nullptr};
        if(cls==L"Taskbar.TaskListButton"){if(!debug)return;kind=L"button";}
        else if(cls==L"Taskbar.TaskbarFrame"){if(!debug)return;kind=L"frame";}
        // Needed in release too: the hover bound uses the live tray edge to
        // avoid painting a magnified app icon into a transient native overlap.
        else if(cls==L"SystemTray.SystemTrayFrame"){kind=L"tray";}
        else if(cls==L"SystemTray.ChevronIconView"){if(!debug)return;kind=L"chevron";}
        else if(cls==L"SystemTray.OmniButton"){
            if(e.Name()!=L"ControlCenterButton")return;
            kind=L"quickSettings";
        }
        else if(cls==L"Taskbar.TaskbarBackground"){
            auto name=e.Name();
            if(name==L"HoverFlyoutBackgroundControl")kind=L"preview";
            else if(name==L"BackgroundControl")kind=L"surface";
            else return;
        }
        else if(cls==L"SystemTray.Stack"){
            if(!debug||e.Name()!=L"ShowDesktopStack")return;
            kind=L"desktop";
        }
        else if(cls==L"Taskbar.TaskbarExtensionElement"){if(!debug)return;kind=L"extension";}
        else if(cls==L"Taskbar.ExperienceToggleButton"){
            if(e.Name()==L"LaunchListButton" &&
               wux::Automation::AutomationProperties::GetAutomationId(e)==L"StartButton")kind=L"start";
            else if(debug)kind=L"toggle";
            else return;
        }
        else {
            // Names are read once and only for classes which still need them.
            auto name=e.Name();
            if(name==L"InnerTextBlock" && e.try_as<Controls::TextBlock>()){
                chevronGrid=prismChevron::containerFor(e);
                if(!chevronGrid || !Wh_GetIntSetting(L"Layout.GridIcon") ||
                   Wh_GetIntSetting(L"MeasureOnly"))return;
                kind=L"chevronGlyph";
            }else if(name==L"BackgroundFill"){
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
        if(chevronGrid){
            n->chevron=std::make_unique<prismChevron::Alignment>(chevronGrid,enabled);
            n->layoutRevoker=e.LayoutUpdated(winrt::auto_revoke,
                [weak=std::weak_ptr<Node>(n)](auto&&,auto&&) noexcept {
                    try{
                        auto node=weak.lock();
                        if(node && node->chevron)
                            if(auto glyph=node->weak.get())node->chevron->update(glyph);
                    }catch(...){}
                });
        }
        nodes.emplace(id,n);
        ++geometryRevision;
        if(n->kind==L"quickSettings")++anchorRevision;
        // Native width changes (including IME and tray updates) can occur at idle.
        if(n->kind==L"tray" || n->kind==L"surface"){
            n->sizeRevoker=e.SizeChanged(winrt::auto_revoke,
                [weak=std::weak_ptr<Node>(n)](auto&&,SizeChangedEventArgs const& args) noexcept {
                    try{
                        const auto before=args.PreviousSize().Width,after=args.NewSize().Width;
                        if(before==after || after<=0)return;
                        ++geometryRevision;
                        auto node=weak.lock();
                        auto element=node?node->weak.get():nullptr;
                        auto root=element?element.XamlRoot():nullptr;
                        if(!root)return;
                        for(auto h:g_taskbarSurfaceSubclassedWindows){
                            if(!belongsToHost(*node,root,h))continue;
                            if(enabled && before>0){
                                auto& motion=hostMotion[h];
                                motion.beginReflow(GetTickCount64());
                                if(node->kind==L"surface"){
                                    auto& edge=motion.edge;
                                    if(element.Margin().Left>0 && edge.centered(before,after,root.Size().Width)){
                                        if(edge.surface.lock()!=node)edge.stop();
                                        edge.render.revoke();
                                        edge.surface=node;
                                        edge.until=motion.trackUntil;
                                        edge.resize(before,after,node->slide && node->slide->animation);
                                        node->stopSlide();
                                    }else edge.stop();
                                }
                                // The shell can move a departing button across the tray
                                // before the next WM_TIMER is delivered.
                                tick(h);
                            }
                            requestFrame(h);
                            break;
                        }
                    }catch(...){}
                });
        }
        // LayoutUpdated covers the whole XAML tree, once per surface.
        if(n->kind==L"surface")try{
            n->layoutRevoker=e.LayoutUpdated(winrt::auto_revoke,
                [](auto&&,auto&&){++geometryRevision;});
        }catch(...){}
    }catch(...){}
}
void forget(ElementId id) noexcept {
    auto i=nodes.find(id); if(i==nodes.end())return;
    bool anchor=i->second->kind==L"quickSettings";
    if(debug && i->second->kind==L"preview")Wh_SetStringValue(L"PreviewGeometry",L"Removed");
    auto n=i->second;
    nodes.erase(i);
    n->removed=true;
    n->release();
    ++geometryRevision;
    if(anchor)++anchorRevision;
}
bool animationsEnabled(){
    BOOL animations=TRUE;
    SystemParametersInfoW(SPI_GETCLIENTAREAANIMATION,0,&animations,0);
    return animations && Wh_GetIntSetting(L"Motion.Animation")!=0;
}
void refreshMotion(){
    appliedMotionVersion=motionVersion.load();
    const bool next=animationsEnabled();
    const int nextPeak=std::clamp(Wh_GetIntSetting(L"Motion.Magnify"),100,150);
    const int nextRadius=std::clamp(Wh_GetIntSetting(L"Motion.Radius"),40,220);
    if(enabled==next && peak==nextPeak && radius==nextRadius)return;
    // Cancelling reflow also invalidates every intermediate button snapshot.
    ++geometryRevision;
    enabled=next;
    peak=nextPeak;
    radius=nextRadius;
    for(auto& [h,state]:hostMotion){
        state.settled=false;
        if(!enabled){state.edge.stop();state={};}
        requestFrame(h);
    }
    std::vector<std::shared_ptr<Node>> active;
    for(auto& [id,n]:nodes)if(n->chevron || n->transform)active.push_back(n);
    for(auto& n:active){
        if(n->chevron)n->chevron->setMotion(enabled);
        if(!enabled && n->transform)n->release();
    }
    if(debug)lastReport=0;
}
void refreshQuickSettingsAnchors() noexcept {
    ++anchorRevision;
    for(auto h:g_taskbarSurfaceSubclassedWindows){
        if(quickSettings::Enabled())requestFrame(h);
        else quickSettings::ClearAnchor(h);
    }
}
void stop() noexcept {
    if(shuttingDown.load(std::memory_order_relaxed)){
        prismLens::resetCache();
        startLens::resetCache();
    }
    if(mouseWakeHook){UnhookWindowsHookEx(mouseWakeHook);mouseWakeHook=nullptr;}
    mouseWakeTried=false;
    fastTimerHosts.clear();
    motionTicks=motionFast=motionSlow=motionKill=motionWakes=motionButtons=0;motionPerfStart=0;
    geoReads=geoHits=0; ++geometryRevision;
    for(auto h:g_taskbarSurfaceSubclassedWindows){
        KillTimer(h,timerId());
        quickSettings::ClearAnchor(h);
    }
    for(auto& [hwnd,cache]:anchorCache){
        try{if(cache.layoutRevoker)cache.layoutRevoker.revoke();}catch(...){}
    }
    anchorCache.clear();
    ++anchorRevision;
    highlightOwners.clear();highlightSeen=highlightRejected=highlightClaims=highlightReleases=0;
    highlightCalls=highlightBadBrush=highlightBadAlpha=0;
    for(auto& [h,state]:hostMotion)state.edge.stop();
    auto old=std::move(nodes);
    for(auto& [id,n]:old)n->release();
    ResetThreadLocal(nodes);sample={};ready=lastReport=0;
    hostMotion.clear();recorded=false;
#ifdef PRISM_PROBE
    lastTrayDetail.clear();
#endif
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
    cache.button={};
    cache.point={};
    for (const auto& [id, node] : nodes) {
        if (node->kind != L"quickSettings") continue;
        auto button = node->weak.get();
        if (!button) continue;
        try{
            auto root = button.XamlRoot();
            if (!root || !root.Content()) continue;
            auto island = ResolveClickThroughIslandHwnd(root);
            if (!island || GetAncestor(island, GA_ROOT) != taskbar) continue;
            cache.button=winrt::make_weak(button);
            cache.visible=button.Visibility()==Visibility::Visible;
            if(!cache.visible)continue;
            try{
                cache.layoutRevoker=button.LayoutUpdated(winrt::auto_revoke,
                    [](auto&&,auto&&){++anchorRevision;++geometryRevision;});
            }catch(...){}
            const auto box = bounds(button, root.Content());
            const double scale = island && GetDpiForWindow(island)
                ? GetDpiForWindow(island) / 96.0 : root.RasterizationScale();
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
using FrameTime=std::chrono::steady_clock::time_point;
bool ownTransform(Node& n,F const& e,double cx,double cy){
    if(!n.transform){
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
        t.CenterX(cx);t.CenterY(cy);
        n.previous=prev;e.RenderTransform(t);n.transform=t;
    }
    if(e.RenderTransform()!=n.transform){n.release();return false;}
    return true;
}
// Use Start's compositor position in the same frame as the glass. During a
// delayed removal Offset still describes the old layout, so hold the old edge
// until TransformToVisual first observes the native slide.
bool composeSlide(Node& n,F const& e,F const& button,float width,float dx,float dpi,float home,bool hold){
    if(n.slide){
        if(n.button.get()!=button || n.slide->width!=width || !n.slide->owns(e.TransformMatrix()))
            return false;
        if(n.slide->animation)return n.slide->home==home && n.slide->dpi==dpi;
        if(hold)return true;
    }else{
        if(e.TransformMatrix()!=Node::Slide::Matrix::identity())return false;
        n.button=winrt::make_weak(button);
        n.slide=std::make_unique<Node::Slide>();
        n.slide->width=width;
        if(hold){
            n.slide->hold=dx;
            e.TransformMatrix(Node::Slide::at(dx,width));
            return true;
        }
    }
    auto source=wuxh::ElementCompositionPreview::GetElementVisual(button);
    auto animation=source.Compositor().CreateExpressionAnimation(
        L"Matrix4x4(1.0 - Round((src.Offset.X - home) * dpi) / (dpi * span),0,0,0,"
        L"0,1,0,0,0,0,1,0,Round((src.Offset.X - home) * dpi) / dpi,0,0,1)");
    animation.SetReferenceParameter(L"src",source);
    animation.SetScalarParameter(L"home",home);
    animation.SetScalarParameter(L"span",width);
    animation.SetScalarParameter(L"dpi",dpi);
    animation.Target(L"TransformMatrix");
    e.StartAnimation(animation);
    n.slide->home=home;
    n.slide->dpi=dpi;
    n.slide->animation=std::move(animation);
    return true;
}
// Only the glass follows Start. Keep the right edge anchored at the tray.
bool alignStart(HostMotion::StartEdge& edge,Node& n,const Node& start,
                const winrt::Windows::Foundation::IInspectable& args=nullptr) noexcept {
    try{
        auto e=n.weak.get(),button=start.weak.get();
        if(!e || !button || n.removed || start.removed)return false;
        auto root=e.XamlRoot();
        if(!root || root!=button.XamlRoot() || button.Visibility()!=Visibility::Visible)return false;
        auto panel=parent(button);
        if(!panel)return false;
        const double width=e.ActualWidth();
        const double visualX=button.TransformToVisual(panel).TransformPoint({0,0}).X;
        auto frame=args?args.try_as<Media::RenderingEventArgs>():nullptr;
        const double ms=frame?frame.RenderingTime().count()/10000.:0.;
        const auto home=button.ActualOffset().x;
        const auto dpi=root.RasterizationScale();
        const double dx=edge.follow(visualX-home,bool(edge.render),dpi,ms);
        if(!dx || !(std::abs(dx)<width))return false;
        // If another style takes the 2D transform mid-slide, yield the glass.
        if(e.ReadLocalValue(UIElement::RenderTransformProperty())!=DependencyProperty::UnsetValue())return false;
        if(!n.glass){
            if(e.Transform3D() || e.ReadLocalValue(UIElement::Transform3DProperty())!=DependencyProperty::UnsetValue())
                return false;
            if(e.Projection() || e.ReadLocalValue(UIElement::ProjectionProperty())!=DependencyProperty::UnsetValue())
                return false;
            try{
                return composeSlide(n,e,button,float(width),float(dx),dpi,home,edge.holdGlass());
            }catch(...){
                // Keep the Rendering fallback on shells that reject a facade animation.
                n.stopSlide();
                if(e.TransformMatrix()!=Node::Slide::Matrix::identity())return false;
            }
            Media::Media3D::CompositeTransform3D glass;
            glass.CenterX(width);
            e.Transform3D(glass);
            n.glass=glass;
        }
        if(e.Transform3D()!=n.glass)return false;
        const double scale=1-dx/width;
        if(n.glass.CenterX()!=width)n.glass.CenterX(width);
        if(n.writtenScale!=scale){
            n.glass.ScaleX(scale);
            n.writtenScale=scale;
        }
        return true;
    }catch(...){return false;}
}
bool followStart(HWND h,HostMotion::StartEdge& edge,const std::vector<std::shared_ptr<Node>>& frame,ULONGLONG now){
    if(!edge.until)return false;
    if(now>=edge.until){edge.stop();return false;}
    if(edge.render)return true;
    auto surface=edge.surface.lock();
    if(surface && !surface->removed)try{
        auto e=surface->weak.get();
        auto root=e?e.XamlRoot():nullptr;
        if(root && belongsToHost(*surface,root,h))for(auto& start:frame){
            if(start->kind!=L"start" || start->removed)continue;
            auto button=start->weak.get();
            if(!button || button.XamlRoot()!=root)continue;
            if(!alignStart(edge,*surface,*start))break;
            if(edge.waiting || surface->slide)return true;
            // Subscribe only during the actual slide. While waiting for a
            // delayed removal the existing reflow timer is sufficient.
            edge.render=Media::CompositionTarget::Rendering(winrt::auto_revoke,
                [h,surface,start](auto&&,auto&& args) noexcept {
                    auto it=hostMotion.find(h);
                    if(it==hostMotion.end())return;
                    auto& live=it->second.edge;
                    if(live.render && live.surface.lock()==surface &&
                       !alignStart(live,*surface,*start,args))live.stop();
                });
            return true;
        }
    }catch(...){}
    edge.stop();
    return false;
}
bool animate(Node& n,F const& e,const IconTarget& goal,FrameTime now,double width,double height) {
    const double target=goal.scale,shift=goal.shift;
    if(!n.transform && target>=1 && target<=1.001 && std::abs(shift)<.05 &&
       (!goal.slotWidth || goal.safeShift(width,1,0)==0))return false;
    if(!ownTransform(n,e,width/2,IconTarget::pivotY(height,plates)))return false;
    double dt=std::chrono::duration<double>(now-n.stamp).count();
    if(dt>.09)dt=.016;
    n.stamp=now;
    goal.step(width,n.scale,n.offset,n.zoomSpeed,n.offsetSpeed,dt);
    if(n.scale==1 && n.offset==0 && target==1 && shift==0){n.release();return false;}
    if(n.scale!=n.writtenScale){
        // Preserve the original exit path when the tray squeezes an icon.
        if(!plates && (n.scale<1)!=(n.writtenScale<1))
            n.transform.CenterY(IconTarget::pivotY(height,plates,n.scale));
        n.transform.ScaleX(n.scale);n.transform.ScaleY(n.scale);
        n.writtenScale=n.scale;
    }
    if(n.offset!=n.writtenOffset){
        n.transform.TranslateX(n.offset);n.writtenOffset=n.offset;
    }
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
bool updateDesktop(HWND h,RECT screen,POINT pt,bool inHost,FrameTime now){
    bool pending=false;
    for(auto const& [id,n]:nodes){
        if(n->kind!=L"pipe"||(!inHost && !n->desktopLight))continue;
        auto f=n->weak.get();if(!f)continue;
        auto xr=f.XamlRoot();if(!xr||!xr.Content())continue;
        if(!belongsToHost(*n,xr,h))continue;
        int next=0;
        if(inHost){
            auto grid=parent(f);if(!grid)continue;
            auto box=bounds(grid,xr.Content());
            double dpi=GetDpiForWindow(h)/96.;
            if(dpi<=0)continue;
            next=desktopState(box,taskbarX(pt.x,screen.left,dpi),(pt.y-screen.top)/dpi,false);
            if(next){
                if(GetAncestor(WindowFromPoint(pt),GA_ROOT)!=h)next=0;
                else if(GetAsyncKeyState(GetSystemMetrics(SM_SWAPBUTTON)?VK_RBUTTON:VK_LBUTTON)&0x8000)next=2;
            }
        }
        double target=lightTarget(next),level=n->desktopLight;
        n->desktopTarget=next;
        if(level==0 && !next)continue;
        double elapsed=std::chrono::duration<double>(now-n->stamp).count();
        n->stamp=now;
        if(!enabled || next==2)level=target;
        else{
            double dt=elapsed>.10?.016:elapsed;
            level+=(target-level)*(1-std::exp(-dt*(target>level?31.:20.)));
            if(std::abs(target-level)<.006)level=target;
        }
        if(!paintDesktop(f,level)){n->desktopLight=0;continue;}
        n->desktopLight=level;
        if(level!=target)pending=true;
    }
    return pending;
}
bool hasVisuals(HWND h) noexcept {
    for(auto const& [id,n]:nodes){
        if(!n->lit && !n->transform && !n->glass && !n->slide && n->desktopLight<=0)continue;
        if(!n->cachedIsland || GetAncestor(n->cachedIsland,GA_ROOT)==h)return true;
    }
    return false;
}
void tick(HWND h) noexcept {
    if(!g_initializedForThread||busy||!g_taskbarSurfaceSubclassedWindows.contains(h))return;
    ++motionTicks;
    busy=true;
    struct Guard{~Guard(){busy=false;}} guard;
    try {
        const auto now=GetTickCount64();
#ifdef PRISM_PROBE
        if(debug)probeChevron(now);
#endif
        if(debug){
            if(!motionPerfStart)motionPerfStart=now;
            if(now-motionPerfStart>=1000){
                wchar_t perf[180];
                swprintf_s(perf,L"Ticks=%llu Fast=%llu Slow=%llu Kill=%llu MouseWakes=%llu Buttons=%llu Hook=%d",
                    (unsigned long long)motionTicks,(unsigned long long)motionFast,
                    (unsigned long long)motionSlow,(unsigned long long)motionKill,
                    (unsigned long long)motionWakes,(unsigned long long)motionButtons,mouseWakeHook?1:0);
                Wh_SetStringValue(L"MotionPerf",perf);
                motionTicks=motionFast=motionSlow=motionKill=motionWakes=motionButtons=0;motionPerfStart=now;
                swprintf_s(perf,L"GeoReads=%llu GeoHits=%llu Revision=%llu",
                    (unsigned long long)geoReads,(unsigned long long)geoHits,
                    (unsigned long long)geometryRevision);
                Wh_SetStringValue(L"SurfacePerf",perf);
                swprintf_s(perf,L"Owned=%zu Seen=%llu Rejected=%llu Claims=%llu Releases=%llu Calls=%llu BadBrush=%llu BadAlpha=%llu",
                    liveHighlightOwners(),(unsigned long long)highlightSeen,
                    (unsigned long long)highlightRejected,(unsigned long long)highlightClaims,
                    (unsigned long long)highlightReleases,(unsigned long long)highlightCalls,
                    (unsigned long long)highlightBadBrush,(unsigned long long)highlightBadAlpha);
                Wh_SetStringValue(L"HighlightOwnership",perf);
                highlightSeen=highlightRejected=0;
                geoReads=geoHits=0;
            }
        }
        if(appliedMotionVersion!=motionVersion.load())refreshMotion();
        auto& motion=hostMotion[h];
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
        const auto frameTime=std::chrono::steady_clock::now();
        bool desktopPending=updateDesktop(h,screen,pt,inHost,frameTime);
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
        ensureMouseWakeHook();
        bool tracking=motion.trackUntil!=0;
        if(!inside)motion.settled=false;
        if(!tracking && !inside && !report && !desktopPending && !hasVisuals(h)){
            schedule(h,false,false);
            return;
        }
        if(inside && !report && !tracking && motion.settled &&
           motion.revision==geometryRevision && motion.cursor.x==pt.x && motion.cursor.y==pt.y
#ifdef PRISM_PROBE
           && !debug
#endif
        ){
            schedule(h,desktopPending,hasVisuals(h));
            return;
        }
        motion.cursor=pt;
        motion.revision=geometryRevision;
        motion.settled=false;
        thread_local std::vector<std::shared_ptr<Node>> copy;
        struct IconFrame : IconSlot {
            Node* node;
            F image;
            double height;
        };
        thread_local std::vector<IconFrame> icons;
        // tick is non-reentrant. Keep capacity but never retain XAML across frames.
        struct ClearFrame { ~ClearFrame(){icons.clear();copy.clear();} } clearFrame;
        copy.reserve(nodes.size());
        double activeLeft=std::numeric_limits<double>::infinity(),activeRight=-activeLeft;
        for(auto& [id,n]:nodes){
            if(n->transform && n->boxValid){
                activeLeft=std::min(activeLeft,double(n->cachedBox.X));
                activeRight=std::max(activeRight,double(n->cachedBox.X+n->cachedBox.Width));
            }
            copy.push_back(n);
        }
        std::wstring layout;
        int count=0;
        bool iconPending=false;
        Probe probe;
        const double dpi=(double)GetDpiForWindow(h)/96.0;
        const double pointerX=taskbarX(pt.x,screen.left,dpi);
        double trayLeft=0;bool trayKnown=false;XamlRoot trayRoot{nullptr};
        for(auto const& item:copy)if(item->kind==L"tray")try{
            auto e=item->weak.get();if(!e)continue;
            auto xr=e.XamlRoot();if(!xr||!xr.Content())continue;
            if(!belongsToHost(*item,xr,h) || e.Visibility()!=Visibility::Visible)continue;
            auto box=bounds(e,xr.Content());
            if(box.Width>0&&box.X>0){trayLeft=box.X;trayKnown=true;trayRoot=xr;break;}
        }catch(...){}
        bool geometryMoving=motion.trayLeft!=(trayKnown?trayLeft:0.);
        // Layout can also change without a click (IME, tray icons, app launch).
        if(enabled && geometryMoving && motion.trayLeft && trayKnown && !tracking){
            motion.beginReflow(now);
            tracking=true;
        }
        const double oldTray=motion.trayLeft;
        motion.trayLeft=trayKnown?trayLeft:0.;
        // Even a tray-only resize can start a delayed Start slide. Tray X
        // can also reverse between app changes. Neither ends glass tracking.
        const bool magnify=inside && peak>100 && (!trayKnown || pointerX<trayLeft);
        for(auto const& item:copy)try{
            auto& n=*item;
            const bool image=n.kind==L"image";
            if(!report && !image && n.kind!=L"glare" && !(debug && n.kind==L"preview"))continue;
            // Do the cheap distance checks before resolving the XAML element.
            bool reuseBox=false;
            const bool idleImage=image && !n.transform && !magnify && !tracking && activeLeft>activeRight;
            if(n.removed || (idleImage && !report))continue;
            if(image && n.boxValid && n.boxRevision==geometryRevision){
                const auto& box=n.cachedBox;
                const double center=box.X+box.Width*.5;
                const bool nearPointer=magnify && std::abs(pointerX-center)<radius+box.Width;
                const bool nearTray=trayKnown && box.X+box.Width>=trayLeft-(tracking?box.Width:2*IconTarget::clearance);
                const bool nearSpring=box.X<=activeRight && box.X+box.Width>=activeLeft;
                if(!report && !n.transform && !nearPointer && !nearTray && !nearSpring)continue;
                reuseBox=!tracking && !nearTray;
            }
            auto e=n.weak.get();
            auto xr=e?e.XamlRoot():nullptr;
            auto content=xr?xr.Content():nullptr;
            if(!content){n.boxValid=false;n.release();continue;}
            if(!belongsToHost(n,xr,h))continue;
            if(n.kind==L"preview"){
                if(debug)try{
                    auto r=bounds(e,content);
                    wchar_t info[160];
                    swprintf_s(info,L"W=%.0f H=%.0f Root=%d",(double)r.Width,(double)r.Height,
                        (int)(e.XamlRoot() && e.XamlRoot().Content()==content));
                    Wh_SetStringValue(L"PreviewGeometry",info);
                }catch(...){}
                continue;
            }
            if(n.kind==L"glare"){
                auto rect=e.try_as<Shapes::Rectangle>();
                auto owner=rect?highlightOwnerFor(rect):nullptr;
                if(!owner){++highlightRejected;n.lit=false;continue;}
                ++highlightSeen;
                auto fill=rect.Fill();
                auto brush=fill ? fill.try_as<Media::LinearGradientBrush>() : nullptr;
                if(!brush || brush.GradientStops().Size()!=3)continue;
                Rect r{};
                if(!tracking && n.boxValid && n.boxRevision==geometryRevision){r=n.cachedBox;++geoHits;}
                else{
                    r=bounds(e,content);
                    n.cachedBox=r;n.boxRevision=geometryRevision;n.boxValid=true;++geoReads;
                }
                if(r.Width<10)continue;
                probe.light=1;
                const float u=float((pointerX-r.X)/r.Width);
                const float spread=std::min(owner->finish.pointerSpread,
                                            owner->finish.pointerBase/r.Width);
                if(inside && u>=0 && u<=1){
                    float nextStart=u-spread,nextEnd=u+spread;
                    if(!n.lit || brush.StartPoint().X!=nextStart || brush.EndPoint().X!=nextEnd){
                        brush.StartPoint({nextStart,0});brush.EndPoint({nextEnd,0});
                    }
                    n.lit=true;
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
            if(!image)continue;
            if(report && e.ActualWidth()>8){
                probe.images++;
                if(auto b=buttonFor(e);b && bounds(b,content).X>=0){
                    probe.eligible++;
                    if(enabled && !sample.phase && !n.transform && peak>100 && !inside){
                        auto before=bounds(e,content);
                        if(animate(n,e,{1.25,.5},frameTime,e.ActualWidth(),e.ActualHeight()) && n.transform && n.transform.ScaleX()>1.01){
                            sample.tested=item;
                            sample.phase=1;sample.original=before.Width;
                            probe.transform=1;
                            Wh_SetStringValue(L"MotionCheck",L"Pending=1");
                            continue;
                        }
                    }
                }
            }
            if(idleImage)continue;
            IconTarget goal;
            Rect box{};
            bool haveBox=false;
            const double width=e.ActualWidth(),height=e.ActualHeight();
            double sweep=0;
            F button{nullptr};
            if(enabled && height>8 && width>8 && e.Visibility()==Visibility::Visible){
                auto cached=n.button.get();
                button=n.boxValid && n.boxRevision==geometryRevision && cached?cached:buttonFor(e);
                if(button && cached!=button){
                    n.release();
                    n.boxValid=false;
                    n.button=winrt::make_weak(button);
                }
                if(button && reuseBox && n.boxValid){
                    box=n.cachedBox;haveBox=true;++geoHits;
                }
                else if(button && button.Visibility()==Visibility::Visible && button.XamlRoot()==xr){
                    box=bounds(button,content);
                    if(!n.boxValid || n.boxRevision!=geometryRevision){
                        auto host=V::GetParent(button);
                        auto repeater=host?host.try_as<muxc::ItemsRepeater>():nullptr;
                        bool exiting=repeater && repeater.GetElementIndex(button)<0;
                        if(n.exiting && !exiting)n.release();
                        n.exiting=exiting;
                    }
                    // The old trailing button can move left before its neighbour
                    // follows. Reserve that displacement for the handoff frame.
                    if(n.boxValid && oldTray && trayLeft>oldTray && xr==trayRoot &&
                       n.cachedBox.X+box.Width>=oldTray)
                        sweep=std::max(0.,double(n.cachedBox.X-box.X));
                    if(tracking && (!n.boxValid || std::abs(box.X-n.cachedBox.X)>.01 ||
                                    box.Width!=n.cachedBox.Width))geometryMoving=true;
                    n.cachedBox=box;n.boxRevision=geometryRevision;n.boxValid=true;haveBox=true;++geoReads;
                }
                haveBox=haveBox && box.Width>16 && box.Width<86 && box.Height>12 && std::isfinite(box.X);
                if(haveBox){
                    const bool sameTray=trayKnown && xr==trayRoot;
                    if(magnify && IconTarget::canHover(n.exiting,trayKnown,sameTray,box.X,trayLeft)){
                        double delta=pointerX-(box.X+box.Width/2);
                        double trayDistance=sameTray?trayLeft-pointerX:std::numeric_limits<double>::infinity();
                        double cap=std::min({peak*.01,(box.Height-12.)/height,(box.Width-2.)/width});
                        if(plates)cap=std::min(cap,30./std::max(width,height));
                        goal.hover(delta,radius,trayDistance,box.Width,width,cap,plates);
                    }
                    if(sameTray)goal.avoidTray(box.X+box.Width,trayLeft,box.Width,width);
                }
            }
            if(!haveBox){
                n.boxValid=false;
                if(n.transform)n.release();
                continue;
            }
            icons.push_back({{winrt::get_abi(xr),winrt::get_abi(button),box.X+box.Width*.5,width,goal,sweep,n.scale,n.offset},&n,e,height});
        }catch(...){item->boxValid=false;item->release();}
        separateIcons(icons);
        for(auto& icon:icons)try{
            auto& n=*icon.node;
            if(n.removed)continue;
            const auto& goal=icon.goal;
            if(animate(n,icon.image,goal,frameTime,icon.width,icon.height))count++;
            if(n.transform && (n.scale!=goal.scale || n.offset!=goal.shift))iconPending=true;
        }catch(...){icon.node->release();}
        // [PRISM-TRACE] diagnostic-only geometry timeline for the click
        // stretch/overlap investigation. Never compiled into a release.
#ifdef PRISM_PROBE
        if(debug){
            Rect frameBox{},surfaceBox{},trayBox{};
            bool haveFrame=false,haveSurface=false,haveTray=false;
            Rect rightBox{},rightVis{};
            double rightScale=1,rightDx=0,maxIconRight=-1e9;
            int mapped=0,transformed=0,icons=0,appButtons=0;
            std::wstring trayDetail;
            bool trayDetailed=false;
            for(auto const& item:copy){
                auto& n=*item;
                try{
                    auto e=n.weak.get(); if(!e)continue;
                    auto xr=e.XamlRoot(); if(!xr)continue;
                    if(!belongsToHost(n,xr,h))continue;
                    auto content=xr.Content(); if(!content)continue;
                    if(n.kind==L"frame"){frameBox=bounds(e,content);haveFrame=true;}
                    else if(n.kind==L"surface"){surfaceBox=bounds(e,content);haveSurface=true;}
                    else if(n.kind==L"tray"){
                        trayBox=bounds(e,content);haveTray=true;
                        if(!trayDetailed&&trayBox.Width>0){
                            trayDetailed=true;
                            trayDetail=L"TrayW="+std::to_wstring((int)trayBox.Width)+L" ";
                            auto walk=[&](auto&& self,FrameworkElement const& node,int depth)->void{
                                int children=V::GetChildrenCount(node);
                                for(int i=0;i<children&&trayDetail.size()<1050;i++)try{
                                    auto child=V::GetChild(node,i).try_as<FrameworkElement>();
                                    if(!child)continue;
                                    std::wstring fullClass(winrt::get_class_name(child).c_str());
                                    if(fullClass.find(L"NotificationAreaIcons")!=std::wstring::npos)
                                        trayDetail=L"FullClass="+fullClass+L" "+trayDetail;
                                    std::wstring cls=fullClass;
                                    auto dot=cls.rfind(L'.');
                                    if(dot!=std::wstring::npos)cls=cls.substr(dot+1);
                                    auto box=bounds(child,content);
                                    wchar_t piece[180];
                                    swprintf_s(piece,L"%s#%s@%d,%d,%d,%d%s ",cls.c_str(),child.Name().c_str(),
                                        (int)std::lround(box.X),(int)std::lround(box.Y),
                                        (int)std::lround(box.Width),(int)std::lround(box.Height),
                                        child.Visibility()==Visibility::Visible?L"":L":H");
                                    trayDetail+=piece;
                                    if(depth<2)self(self,child,depth+1);
                                }catch(...){}
                            };
                            try{walk(walk,e,0);}catch(...){}
                        }
                    }
                    else if(n.kind==L"button"){
                        auto box=bounds(e,content);
                        if(box.X>=0&&box.Width>16&&box.Width<86)++appButtons;
                    }
                    if(n.kind!=L"image"||e.ActualWidth()<=8)continue;
                    ++icons;
                    auto b=buttonFor(e); if(!b)continue;
                    auto box=bounds(b,content);
                    if(!(box.Width>16&&box.Width<86&&box.Height>12)||box.X<0)continue;
                    ++mapped;
                    auto vis=bounds(e,content);
                    maxIconRight=std::max(maxIconRight,(double)vis.X+vis.Width);
                    if(n.transform){++transformed;
                        if(rightBox.Width==0||box.X>rightBox.X){rightBox=box;rightVis=vis;
                            rightScale=n.scale;rightDx=n.offset;}
                    }
                }catch(...){}
            }
            wchar_t trace[1100];
            swprintf_s(trace,L"Host=%ld,%ld,%ldx%ld Dpi=%u Frame=%.2f,%.2f,%.2f Surface=%.2f,%.2f,%.2f Tray=%.2f,%.2f,%.2f AppButtons=%d Icons=%d Mapped=%d Transformed=%d MaxIconRight=%.3f Overrun=%.3f RightBox=%.2f,%.2f,%.2f RightVis=%.3f,%.3f,%.3f RightScale=%.5f RightDx=%.5f Now=%llu LastButton=%llu BtnMsg=%d BtnPt=%ld,%ld",
                (long)screen.left,(long)screen.top,(long)(screen.right-screen.left),(long)(screen.bottom-screen.top),
                (unsigned)GetDpiForWindow(h),
                (double)frameBox.X,(double)frameBox.Y,(double)frameBox.Width,
                (double)surfaceBox.X,(double)surfaceBox.Y,(double)surfaceBox.Width,
                (double)trayBox.X,(double)trayBox.Y,(double)trayBox.Width,
                appButtons,icons,mapped,transformed,maxIconRight,
                haveTray&&maxIconRight>-1e8?maxIconRight-(double)trayBox.X:-999.0,
                (double)rightBox.X,(double)rightBox.Y,(double)rightBox.Width,
                (double)rightVis.X,(double)rightVis.Y,(double)rightVis.Width,rightScale,rightDx,
                (unsigned long long)GetTickCount64(),(unsigned long long)lastButtonTick,
                lastButtonMessage,(long)lastButtonPoint.x,(long)lastButtonPoint.y);
            Wh_SetStringValue(L"MotionGeometry",trace);
            if(!trayDetail.empty()&&trayDetail!=lastTrayDetail){
                lastTrayDetail=trayDetail;
                Wh_SetStringValue(L"TrayDetail",trayDetail.c_str());
            }
        }
#endif
        if(followStart(h,motion.edge,copy,now))geometryMoving=true;
        motion.finishFrame(now,geometryMoving);
        // Distant cached buttons may still contain intermediate native positions.
        if(tracking && !motion.trackUntil)++geometryRevision;
        motion.settled=inside && !tracking && !iconPending && !sample.phase;
        bool fastNow=sample.phase || desktopPending || iconPending || tracking
#ifdef PRISM_PROBE
            || (debug && inside)
#endif
            ;
        schedule(h,fastNow,!fastNow && hasVisuals(h));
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
