namespace prismChevron {
using Tree = Media::VisualTreeHelper;

// The text template has a second ContainerGrid. Only the outer grid owns
// the hover border and the tray drag insertion marker.
Controls::Grid containerFor(FrameworkElement const& glyph) {
    auto parent = Tree::GetParent(glyph);
    for (int depth = 0; parent && depth < 10; ++depth) {
        auto grid = parent.try_as<Controls::Grid>();
        parent = Tree::GetParent(parent);
        if (grid && grid.Name() == L"ContainerGrid" && parent &&
            winrt::get_class_name(parent) == L"SystemTray.ChevronIconView")
            return grid;
    }
    return nullptr;
}

// Observe the shell's checked state, including dismissals by Escape or an
// outside click. Only the private FontIcon owns the rotation. The presenter
// can have its own animated origin, padding and drag translation.
struct Spin {
    Media::RotateTransform rotation;
    Media::Animation::Storyboard story{nullptr};
    VisualStateGroup::CurrentStateChanged_revoker changed{};
    bool open=false;

    static int state(winrt::hstring const& name) {
        if(name==L"Checked" || name==L"CheckedNormal" ||
           name==L"CheckedPointerOver" || name==L"CheckedPressed")return 1;
        if(name==L"Unchecked" || name==L"Normal" ||
           name==L"PointerOver" || name==L"Pressed")return 0;
        return -1;
    }
    void stopRotation() noexcept {
        if(story)try{story.Stop();}catch(...){}
        story=nullptr;
    }
    ~Spin(){changed.revoke();stopRotation();}

    void turn(int next) noexcept {
        if(next<0 || open==(next!=0))return;
        open=next!=0;
        const double to=open?90.:0.;
        try {
            const double from=rotation.Angle();
            stopRotation();
            rotation.Angle(to);
            if(std::abs(from-to)<.01)return;
            using namespace Media::Animation;
            DoubleAnimation angle;
            angle.From(from);
            angle.To(to);
            angle.Duration(DurationHelper::FromTimeSpan(std::chrono::milliseconds(160)));
            CubicEase ease;
            ease.EasingMode(EasingMode::EaseInOut);
            angle.EasingFunction(ease);
            Storyboard::SetTarget(angle,rotation);
            Storyboard::SetTargetProperty(angle,L"Angle");
            story=Storyboard();
            story.Children().Append(angle);
            story.Begin();
        }catch(...){stopRotation();}
    }

    static std::shared_ptr<Spin> attach(Controls::Grid const& grid,Controls::FontIcon const& icon) {
        for(auto const& group:VisualStateManager::GetVisualStateGroups(grid)){
            bool checked=false;
            for(auto const& item:group.States()){
                if(state(item.Name())==1){checked=true;break;}
            }
            if(!checked)continue;
            auto spin=std::make_shared<Spin>();
            auto current=group.CurrentState();
            spin->open=current && state(current.Name())==1;
            spin->rotation.Angle(spin->open?90.:0.);
            icon.RenderTransformOrigin({.5f,.5f});
            icon.RenderTransform(spin->rotation);
            spin->changed=group.CurrentStateChanged(winrt::auto_revoke,
                [weak=std::weak_ptr<Spin>(spin)](auto&&,VisualStateChangedEventArgs const& args) noexcept {
                    try{
                        auto self=weak.lock();
                        auto next=args.NewState();
                        if(self && next)self->turn(state(next.Name()));
                    }catch(...){}
                });
            return spin;
        }
        return {};
    }
};

// The shell can animate the presenter independently of the hover border.
// Draw the four squares inside the border so both use the same transform
// on every compositor frame, even when no LayoutUpdated event is raised.
struct Alignment {
    winrt::weak_ref<Controls::Grid> container;
    winrt::weak_ref<Controls::Border> background;
    Controls::FontIcon icon{nullptr};
    winrt::Windows::Foundation::IInspectable priorOpacity{nullptr};
    bool updating = false;
    bool animate;
    std::shared_ptr<Spin> spin;

    explicit Alignment(Controls::Grid const& grid, bool motion)
        : container(winrt::make_weak(grid)), animate(motion) {}

    void setMotion(bool motion) noexcept {
        animate=motion;
        try {
            if(!animate && spin){
                if(icon && icon.RenderTransform()==spin->rotation)
                    icon.ClearValue(UIElement::RenderTransformProperty());
                spin.reset();
            }else if(animate && icon && !spin){
                if(auto grid=container.get())spin=Spin::attach(grid,icon);
            }
        } catch (...) {}
    }

    void restore(FrameworkElement const& glyph) noexcept {
        if (!icon) return;
        spin.reset();
        auto owned = std::exchange(icon, nullptr);
        try {
            if (glyph && glyph.Opacity() == 0) {
                if (priorOpacity == DependencyProperty::UnsetValue())
                    glyph.ClearValue(UIElement::OpacityProperty());
                else if (priorOpacity)
                    glyph.SetValue(UIElement::OpacityProperty(), priorOpacity);
            }
        } catch (...) {}
        priorOpacity = nullptr;
        try {
            auto border = background.get();
            if (border && border.Child() == owned) border.Child(nullptr);
        } catch (...) {}
        background = {};
    }

    void update(FrameworkElement const& glyph) {
        if (updating) return;
        updating = true;
        struct Guard { bool& flag; ~Guard() { flag = false; } } guard{updating};
        auto grid = container.get();
        auto text = glyph.try_as<Controls::TextBlock>();
        if (!grid || !text || text.Text() != L"\uED14" ||
            text.Visibility() != Visibility::Visible) {
            restore(glyph);
            return;
        }

        auto border = background.get();
        if (icon) {
            if (border && Tree::GetParent(border) == grid && border.Child() == icon &&
                border.Visibility() == Visibility::Visible && border.Opacity() > 0 &&
                text.Opacity() == 0) {
                // CommonStates can arrive after the first layout.
                if(animate && !spin)setMotion(true);
                return;
            }
            restore(glyph);
        }
        for (int i = 0, count = Tree::GetChildrenCount(grid); i < count; ++i) {
            auto child = Tree::GetChild(grid, i).try_as<Controls::Border>();
            if (!child || child.Name() != L"BackgroundBorder") continue;
            // Avoid replacing a native child, a binding or another mod's content.
            if (child.Child() || child.Visibility() != Visibility::Visible ||
                child.Opacity() <= 0 || child.ActualWidth() <= 0 || child.ActualHeight() <= 0)
                return;
            auto opacity = text.ReadLocalValue(UIElement::OpacityProperty());
            if (text.Opacity() <= 0 || !opacity ||
                (opacity != DependencyProperty::UnsetValue() &&
                 !opacity.try_as<winrt::Windows::Foundation::IPropertyValue>())) return;

            Controls::FontIcon centered;
            centered.FontFamily(Media::FontFamily(L"Segoe Fluent Icons"));
            centered.FontSize(14);
            centered.Glyph(L"\uED14");
            centered.HorizontalAlignment(HorizontalAlignment::Center);
            centered.VerticalAlignment(VerticalAlignment::Center);
            centered.IsHitTestVisible(false);
            Data::Binding color;
            color.Source(text);
            color.Path(PropertyPath(L"Foreground"));
            centered.SetBinding(Controls::IconElement::ForegroundProperty(), color);

            background = winrt::make_weak(child);
            priorOpacity = opacity;
            icon = centered;
            try {
                child.Child(centered);
                setMotion(animate);
                // Preserve the native presenter, its measured width and input.
                text.Opacity(0);
                if (text.Opacity() != 0) restore(glyph);
            } catch (...) {
                restore(glyph);
            }
            return;
        }
    }
};
} // namespace prismChevron
