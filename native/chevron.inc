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

// The shell can animate the presenter independently of the hover border.
// Draw the four squares inside the border so both use the same transform
// on every compositor frame, even when no LayoutUpdated event is raised.
struct Alignment {
    winrt::weak_ref<Controls::Grid> container;
    winrt::weak_ref<Controls::Border> background;
    Controls::FontIcon icon{nullptr};
    winrt::Windows::Foundation::IInspectable priorOpacity{nullptr};
    bool updating = false;

    explicit Alignment(Controls::Grid const& grid) : container(winrt::make_weak(grid)) {}

    void restore(FrameworkElement const& glyph) noexcept {
        if (!icon) return;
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
                text.Opacity() == 0) return;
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
