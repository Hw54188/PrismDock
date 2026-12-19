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

struct Alignment {
    winrt::weak_ref<Controls::Grid> container;
    winrt::weak_ref<Controls::Border> background;
    Media::TranslateTransform shift{nullptr};
    Media::Transform previous{nullptr};
    bool unset = true;

    explicit Alignment(Controls::Grid const& grid) : container(winrt::make_weak(grid)) {}

    void restore(FrameworkElement const& glyph) noexcept {
        if (!shift) return;
        try {
            if (glyph && glyph.RenderTransform() == shift) {
                if (unset) glyph.ClearValue(UIElement::RenderTransformProperty());
                else glyph.RenderTransform(previous);
            }
        } catch (...) {}
        shift = nullptr;
        previous = nullptr;
    }

    void update(FrameworkElement const& glyph) {
        auto grid = container.get();
        auto text = glyph.try_as<Controls::TextBlock>();
        if (!grid || !text || text.Text() != L"\uED14" ||
            glyph.ActualWidth() <= 0 || glyph.ActualHeight() <= 0) {
            restore(glyph);
            return;
        }
        auto border = background.get();
        if (!border || Tree::GetParent(border) != grid) {
            border = nullptr;
            int count = Tree::GetChildrenCount(grid);
            for (int i = 0; i < count; ++i) {
                auto child = Tree::GetChild(grid, i).try_as<Controls::Border>();
                if (child && child.Name() == L"BackgroundBorder") {
                    border = child;
                    background = winrt::make_weak(child);
                    break;
                }
            }
        }
        if (!border || border.ActualWidth() <= 0 || border.ActualHeight() <= 0) {
            restore(glyph);
            return;
        }
        if (shift && glyph.RenderTransform() != shift) {
            restore(glyph);
            return;
        }
        // TransformToVisual includes our last translation. Apply only the
        // remaining error, so repeated layout passes cannot accumulate drift.
        auto center = border.TransformToVisual(glyph).TransformPoint(
            {float(border.ActualWidth() / 2), float(border.ActualHeight() / 2)});
        double dx = center.X - glyph.ActualWidth() / 2;
        double dy = center.Y - glyph.ActualHeight() / 2;
        if (std::abs(dx) < .01 && std::abs(dy) < .01) return;
        double x = dx + (shift ? shift.X() : 0);
        double y = dy + (shift ? shift.Y() : 0);
        if (!std::isfinite(x) || !std::isfinite(y) ||
            std::abs(x) > border.ActualWidth() / 2 ||
            std::abs(y) > border.ActualHeight() / 2 ||
            (std::abs(x) < .01 && std::abs(y) < .01)) {
            restore(glyph);
            return;
        }
        if (!shift) {
            auto local = glyph.ReadLocalValue(UIElement::RenderTransformProperty());
            unset = local == DependencyProperty::UnsetValue();
            if (!unset && (!local || !local.try_as<Media::MatrixTransform>())) return;
            auto original = glyph.RenderTransform();
            if (original) {
                auto matrix = original.try_as<Media::MatrixTransform>();
                if (!matrix) return;
                auto m = matrix.Matrix();
                if (m.M11 != 1 || m.M22 != 1 || m.M12 || m.M21 || m.OffsetX || m.OffsetY) return;
            }
            previous = original;
            shift = Media::TranslateTransform();
            glyph.RenderTransform(shift);
        }
        shift.X(x);
        shift.Y(y);
    }
};
} // namespace prismChevron
