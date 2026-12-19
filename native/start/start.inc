namespace prismStart {
using Border=Controls::Border;
using Color=winrt::Windows::UI::Color;
using Tree=Media::VisualTreeHelper;
using FE=FrameworkElement;
std::atomic<bool> enabled{false};

struct Original {
    winrt::weak_ref<FE> element;
    DependencyProperty property;
    wf::IInspectable value;
};
struct State {
    std::vector<Original> saved;
    winrt::weak_ref<FE> root, main, side, search;
    winrt::event_token visibility{};
    bool updating=false;
};
thread_local State state;
std::atomic<HWND> window{};
template<class T>
void set(FE const& el,DependencyProperty const& prop,T const& value){
    auto old=el.ReadLocalValue(prop);
    state.saved.push_back({winrt::make_weak(el),prop,old});
    el.SetValue(prop,winrt::box_value(value));
}
void restore() noexcept {
    for(auto i=state.saved.rbegin();i!=state.saved.rend();++i)try {
        if(auto el=i->element.get()){
            if(i->value==DependencyProperty::UnsetValue())el.ClearValue(i->property);
            else if(auto binding=i->value.try_as<Data::BindingExpression>())
                el.SetBinding(i->property,binding.ParentBinding());
            else el.SetValue(i->property,i->value);
        }
    }catch(...){Wh_Log(L"Start restore: %08X",winrt::to_hresult());}
    state.saved.clear();
    state.root={}; state.main={}; state.side={}; state.search={};
}
// Follow only the template branches that draw chrome, never StartFrame,
// the pinned/recent list, virtualized categories or the phone card contents.
FE child(FE const& parent, std::wstring_view name){
    if(parent){
        int n=Tree::GetChildrenCount(parent);
        for(int i=0;i<n;i++){
            auto el=Tree::GetChild(parent,i).try_as<FE>();
            if(el && el.Name()==name)return el;
        }
    }
    return nullptr;
}
Media::LinearGradientBrush gradient(float x,
                 std::initializer_list<std::pair<double,uint32_t>> stops){
    Media::LinearGradientBrush brush;
    brush.StartPoint({0,0}); brush.EndPoint({x,1});
    for(auto [pos,argb]:stops){
        Media::GradientStop stop;
        stop.Offset(pos);
        stop.Color(Color{BYTE(argb>>24),BYTE(argb>>16),BYTE(argb>>8),BYTE(argb)});
        brush.GradientStops().Append(stop);
    }
    return brush;
}
void panel(FE const& grid, FE const& border, FE const& shadow, double r,
           prismMaterial::Role role, prismMaterial::Recipe const& recipe) {
    const auto& finish=recipe.finish;
    auto tint=BYTE((prismMaterial::TintPercent(recipe)*255+50)/100);
    auto glass=winrt::make<XamlBlurBrush>(border,float(recipe.blur),
        Color{tint,0x18,0x33,0x4B},std::nullopt,L"",std::nullopt,1.35f,
        std::nullopt,std::nullopt,Color{255,0x34,0x49,0x5D},L"");
    auto edge=gradient(.08f,{{0,prismMaterial::FinishColor(0xEDFFFFFFu,finish,true)},
                             {.105,prismMaterial::FinishColor(0x86FFFFFFu,finish,true)},
                             {.52,prismMaterial::FinishColor(0x38DBF3FFu,finish,false)},
                             {.8,prismMaterial::FinishColor(0x6499B3CCu,finish,false)},
                             {1,prismMaterial::FinishColor(0xC7FFFFFFu,finish,true)}});
    set(border,Border::CornerRadiusProperty(),CornerRadius{r,r,r,r});
    set(border,Border::BorderBrushProperty(),edge);
    set(border,Border::BorderThicknessProperty(),Thickness{1,1,1,1});
    set(border,Border::BackgroundProperty(),glass);
    if(shadow)set(shadow,Border::CornerRadiusProperty(),CornerRadius{r,r,r,r});
    if(auto overlay=child(child(grid,L"MainContent"),L"AcrylicOverlay")){
        // Retain the native top and bottom bars with a quiet inner highlight.
        set(overlay,Border::BackgroundProperty(),gradient(.02f,
            {{0,prismMaterial::SheenColor(0x12E2F5FFu,finish)},
             {.25,prismMaterial::FinishColor(0x090D2945u,finish,false)},
             {1,prismMaterial::FinishColor(0x1C081D33u,finish,false)}}));
        set(overlay,Border::BorderBrushProperty(),Media::SolidColorBrush(Color{38,223,240,255}));
    }
}
bool highContrast(){
    HIGHCONTRASTW hc{sizeof(hc)};
    return SystemParametersInfoW(SPI_GETHIGHCONTRAST,sizeof(hc),&hc,0) &&
           (hc.dwFlags&HCF_HIGHCONTRASTON);
}
void apply(Window const& w,bool opening){
    auto content=w.Content();
    if(!content)return;
    // A warm open should only validate the cached template. Theme changes
    // arrive separately via WM_SETTINGCHANGE / WM_THEMECHANGED.
    if(opening && state.root.get()==content && state.search.get()){
        auto valid=[](FE const& el){
            return el && el.IsLoaded() &&
                   el.as<Border>().Background().try_as<Media::XamlCompositionBrushBase>();
        };
        if(valid(state.main.get()) && valid(state.side.get()))return;
    }
    if(highContrast()){restore();return;}
    auto root=content.try_as<FE>();
    auto animation=child(child(root,L"FrameRoot"),L"AnimationRoot");
    auto grid=child(animation,L"MainMenu");
    auto main=child(grid,L"AcrylicBorder");
    if(!main)return;
    auto companion=child(animation,L"RightCompanionContainerGrid");
    auto phone=child(child(companion,L"RightCompanion"),L"CompanionRoot");
    auto side=child(phone,L"AcrylicBorder");
    auto bar=child(child(grid,L"MainContent"),L"");
    auto search=child(child(child(bar,L"SearchBoxToggleButton"),L""),L"BorderElement");
#ifdef PRISM_PROBE
    if(!state.root.get()){
        auto native=main.as<Border>();
        Wh_SetIntValue(L"BeforeDark",root.ActualTheme()==ElementTheme::Dark);
        Wh_SetIntValue(L"BeforeRadius",int(native.CornerRadius().TopLeft));
        Wh_SetIntValue(L"BeforeAcrylic",!!native.Background().try_as<Media::AcrylicBrush>());
        Wh_SetIntValue(L"BeforeEdge",!!native.BorderBrush().try_as<Media::LinearGradientBrush>());
        Wh_SetIntValue(L"MainLens",0);
        Wh_SetIntValue(L"SideLens",0);
    }
#endif
    if(state.root.get()==root && state.main.get()==main &&
       state.side.get()==side && state.search.get()==search &&
       main.as<Border>().Background().try_as<Media::XamlCompositionBrushBase>() &&
       (!side || side.as<Border>().Background().try_as<Media::XamlCompositionBrushBase>()))return;
    restore();
    const auto mainCurrent=prismMaterial::ReadRecipe(prismMaterial::Role::StartMain);
    prismMaterial::Report(prismMaterial::Role::StartMain,mainCurrent);
    const double radius=double(mainCurrent.recipe.corner);
    set(root,FE::RequestedThemeProperty(),ElementTheme::Dark);
    panel(grid,main,child(animation,L"StartDropShadow"),radius,prismMaterial::Role::StartMain,mainCurrent.recipe);
    if(side){
        const auto sideCurrent=prismMaterial::ReadRecipe(prismMaterial::Role::StartCompanion);
        prismMaterial::Report(prismMaterial::Role::StartCompanion,sideCurrent);
        panel(phone,side,child(companion,L"RightCompanionDropShadow"),double(sideCurrent.recipe.corner),
              prismMaterial::Role::StartCompanion,sideCurrent.recipe);
    }
    if(search){
        set(search,Border::CornerRadiusProperty(),CornerRadius{16,16,16,16});
        set(search,Border::BackgroundProperty(),gradient(.06f,{{0,0x500D263D},{1,0x3013314A}}));
        set(search,Border::BorderBrushProperty(),gradient(.06f,
            {{0,0x68E2F4FF},{.52,0x24D6ECFF},{1,0x48FFFFFF}}));
    }
    state.root=winrt::make_weak(root);
    state.main=winrt::make_weak(main);
    if(side)state.side=winrt::make_weak(side);
    if(search)state.search=winrt::make_weak(search);
    // Flush the one-time theme layout while Start is preloaded. Never force
    // synchronous layout during the shell's opening animation.
    if(!opening && !w.Visible() && root.IsLoaded())root.UpdateLayout();
#ifdef PRISM_PROBE
    probe::verify(main,side,search,root);
#endif
}
void refresh(bool opening=false) noexcept {
    if(state.updating)return;
    state.updating=true;
    try{
        auto w=Window::Current();
        if(w){
            if(!state.visibility){
                state.visibility=w.VisibilityChanged([](auto&&,auto&& args) noexcept {
                    if(args.Visible()){
#ifdef PRISM_PROBE
                        try{probe::show();}catch(...){}
#endif
                        refresh(true);
                    }
                });
            }
#ifdef PRISM_PROBE
            auto begin=std::chrono::steady_clock::now();
            if(!opening && !state.root.get()){
                probe::baseline=Wh_GetIntSetting(L"Baseline")!=0;
                Wh_SetStringValue(probe::baseline?L"NativeSamples":L"GlassSamples",L"");
                Wh_SetIntValue(L"Error",0);
            }
            if(!probe::baseline)apply(w,opening);
            auto duration=std::chrono::steady_clock::now()-begin;
            probe::applyUs=int(std::chrono::duration_cast<std::chrono::microseconds>(duration).count());
            if(!opening){
                Wh_SetIntValue(L"PreloadUs",probe::applyUs);
                Wh_SetIntValue(L"Init",int(GetCurrentProcessId()));
                Wh_SetIntValue(L"Alpha",Wh_GetIntSetting(L"StartGlass.GlassAlpha"));
                Wh_SetIntValue(L"Blur",Wh_GetIntSetting(L"StartGlass.Blur"));
            }
#else
            apply(w,opening);
#endif
        }
    }catch(...){
        auto hr=winrt::to_hresult();
        Wh_Log(L"Start customization failed: %08X",hr);
#ifdef PRISM_PROBE
        Wh_SetIntValue(L"Error",hr);
#endif
        restore();
    }
    state.updating=false;
}
void clear() noexcept {
    state.updating=true;
    try{
#ifdef PRISM_PROBE
        probe::stop();
#endif
        if(state.visibility)Window::Current().VisibilityChanged(state.visibility);
    }catch(...){}
    state.visibility={};
    restore();
    state.updating=false;
}
UINT setupMessage(){
    static UINT msg=RegisterWindowMessageW(L"PrismStart.Ready.v1");
    return msg;
}
LRESULT CALLBACK handle(HWND h,UINT msg,WPARAM wp,LPARAM lp,UINT_PTR id,DWORD_PTR){
    if(msg==WM_NCDESTROY){
        RemoveWindowSubclass(h,handle,id);
        window=nullptr;
        clear();
    }else if(msg==setupMessage()){
        refresh();
        return 0;
    }else if(msg==WM_SETTINGCHANGE || msg==WM_THEMECHANGED ||
             (msg==WM_SHOWWINDOW && wp && !state.main.get())){
        PostMessageW(h,setupMessage(),0,0);
    }
    return DefSubclassProc(h,msg,wp,lp);
}
bool attach(HWND h,bool defer){
    HWND expected=nullptr;
    if(!window.compare_exchange_strong(expected,h))return expected==h;
    if(!SetWindowSubclass(h,handle,1,0)){window=nullptr;return false;}
    if(defer)PostMessageW(h,setupMessage(),0,0);
    else refresh();
    return true;
}
void onWindowCreated(HWND h,PCWSTR cls){
    if(!enabled.load(std::memory_order_relaxed) || IS_INTRESOURCE(cls))return;
    if(!_wcsicmp(cls,L"Windows.UI.Core.CoreWindow"))attach(h,true);
}
bool attachExisting(){
    if(!enabled.load(std::memory_order_relaxed))return false;
    auto w=GetCoreWnd();
    if(!w)return false;
    struct Call{HWND window;bool attached=false;};
    Call call{w};
    const bool ran=RunFromWindowThread(w,[](void* arg){
        auto& call=*static_cast<Call*>(arg);
        call.attached=attach(call.window,false);
    },&call);
    return ran && call.attached;
}
void settingsChanged(){
    if(!enabled.load(std::memory_order_relaxed))return;
    if(auto w=window.load())RunFromWindowThread(w,[](void*){
        clear(); refresh();
    },nullptr);
}
void uninitialize(){
    if(auto w=window.exchange(nullptr))RunFromWindowThread(w,[](void* arg){
        RemoveWindowSubclass(static_cast<HWND>(arg),handle,1);
        clear();
        if(prism::shuttingDown.load(std::memory_order_relaxed))startLens::resetCache();
    },w);
}
}  // namespace prismStart
