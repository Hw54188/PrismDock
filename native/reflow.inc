namespace prismReflow {
using Element = FrameworkElement;

// The inline repeater starts just inside the glass and ends at its right
// edge. Only the trailing tray changes width when a status item appears.
// Track the unconsumed change, so reversing direction starts at the last
// presented position rather than at either old layout endpoint.
struct Geometry {
    double left, width, tray, dpi;
};
struct Transition {
    Geometry target{};
    double dx=0, dw=0, dt=0;
    double elapsed=0;
    static constexpr double duration=.18;
    double remaining() const {
        double t=std::max(0.,1-elapsed/duration);
        return t*t*t;
    }
    bool start(Geometry next) {
        auto old=target;
        target=next;
        double k=remaining();
        dx=dx*k+old.left-next.left;
        dw=dw*k+old.width-next.width;
        dt=dt*k+old.tray-next.tray;
        elapsed=0;
        // Skip startup, monitor changes, overflow and non-centred layouts.
        if(old.dpi!=next.dpi || old.tray<=0 || next.tray<=0 ||
           next.width<=next.tray || old.width<=old.tray ||
           std::abs(dx+dw*.5)>1.5 || std::abs(dw-dt)>1.5 || std::abs(dw)>next.width*.14 ||
           std::abs(dt)>next.tray*.16 ||
           (std::abs(dx)<.01 && std::abs(dw)<.01 && std::abs(dt)<.01)){
            dx=dw=dt=0;
            return false;
        }
        return true;
    }
};

// Never displace shell transforms, bindings or another mod's transform.
struct Layer {
    winrt::weak_ref<Element> element;
    Media::CompositeTransform motion{nullptr};
    Media::Transform previous{nullptr};
    bool unset=false;
    bool claim(Element const& e) {
        if(!e || e.RenderTransformOrigin().X!=0)return false;
        if(motion)return element.get()==e && e.RenderTransform()==motion;
        auto local=e.ReadLocalValue(UIElement::RenderTransformProperty());
        unset=local==DependencyProperty::UnsetValue();
        if(!unset && local && !local.try_as<Media::Transform>())return false;
        auto prior=e.RenderTransform();
        if(prior){
            auto matrix=prior.try_as<Media::MatrixTransform>();
            if(!matrix)return false;
            auto m=matrix.Matrix();
            if(m.M11!=1 || m.M22!=1 || m.M12 || m.M21 || m.OffsetX || m.OffsetY)return false;
        }
        element=winrt::make_weak(e);
        previous=prior;
        motion=Media::CompositeTransform();
        e.RenderTransform(motion);
        return e.RenderTransform()==motion;
    }
    void clear() noexcept {
        if(!motion)return;
        try {
            if(auto e=element.get(); e && e.RenderTransform()==motion){
                if(unset)e.ClearValue(UIElement::RenderTransformProperty());
                else e.RenderTransform(previous);
            }
        }catch(...){}
        motion=nullptr;
        previous=nullptr;
    }
};

struct Row {
    Transition change;
    Layer glass,items;
    struct Group {
        Layer layer;
        double fraction;
    };
    std::vector<Group> groups;
    bool active=false;
    std::chrono::steady_clock::time_point stamp{};
    void finish() noexcept {
        active=false;
        change.elapsed=Transition::duration;
        glass.clear();items.clear();
        for(auto& g:groups)g.layer.clear();
        groups.clear();
    }
    // Distribute the residual over the gaps. Keep the chevron attached to
    // the app row, the desktop cap attached to the right edge, and all
    // glyphs at their native aspect ratio, including on a rapid reversal.
    bool collectGroups(Element const& tray) {
        using Tree=Media::VisualTreeHelper;
        auto grid=tray.FindName(L"SystemTrayFrameGrid").try_as<Element>();
        if(!grid){
            // A ControlTemplate has its own XAML namescope.
            for(int i=0;i<Tree::GetChildrenCount(tray);++i){
                auto child=Tree::GetChild(tray,i).try_as<Element>();
                if(child && child.Name()==L"SystemTrayFrameGrid"){grid=child;break;}
            }
        }
        if(!grid || std::abs(grid.ActualWidth()-change.target.tray)>1.5)return false;
        for(auto& g:groups)g.layer.clear();
        groups.clear();
        int count=Tree::GetChildrenCount(grid);
        for(int i=0;i<count;++i){
            auto child=Tree::GetChild(grid,i).try_as<Element>();
            if(!child || child.Visibility()!=Visibility::Visible || child.ActualWidth()<=0)continue;
            double center=child.TransformToVisual(grid).TransformPoint({float(child.ActualWidth()/2),0}).X;
            if(child.Name()==L"NotifyIconStack")continue;
            auto& group=groups.emplace_back();
            group.fraction=child.Name()==L"ShowDesktopStack"?1.:
                std::clamp(center/change.target.tray,0.,1.);
            if(!group.layer.claim(child))return false;
        }
        return !groups.empty();
    }
    void paint() {
        double k=change.remaining();
        double x=change.dx*k;
        // Slide the entire row, including the divider. Never resize the
        // launched application or restart its hover spring on a width change.
        items.motion.TranslateX(x);
        glass.motion.TranslateX(x);
        glass.motion.ScaleX(1+change.dw*k/change.target.width);
        for(auto& g:groups)g.layer.motion.TranslateX(change.dt*k*g.fraction);
    }
    bool advance() noexcept {
        if(!active)return false;
        auto now=std::chrono::steady_clock::now();
        change.elapsed+=std::chrono::duration<double>(now-stamp).count();
        stamp=now;
        if(change.elapsed<Transition::duration){
            try{paint();return true;}catch(...){}
        }
        finish();
        return false;
    }
    void resize(Element const& row,Element const& surface,Element const& tray,double dpi) {
        auto margin=row.Margin();
        if(!surface || !tray || row.ActualHeight()<=0 ||
           margin.Left<=0 || std::abs(margin.Left+margin.Right)>.01 ||
           row.FlowDirection()!=FlowDirection::LeftToRight ||
           std::abs(row.ActualWidth()+margin.Left-surface.Margin().Left-surface.ActualWidth())>1.5){
            finish();change={};return;
        }
        Geometry g{margin.Left,surface.ActualWidth(),tray.ActualWidth(),dpi};
        if(!change.start(g) || !items.claim(row) || !glass.claim(surface) || !collectGroups(tray)){
            finish();return;
        }
        stamp=std::chrono::steady_clock::now();
        active=true;
        paint();
    }
};
} // namespace prismReflow
