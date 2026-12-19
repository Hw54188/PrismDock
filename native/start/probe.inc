namespace probe {
using namespace Media;
winrt::event_token rendered{};
bool started=false;
int applyUs=0;
bool baseline=false;
std::wstring samples;
std::chrono::steady_clock::time_point start;
void verify(FrameworkElement main,FrameworkElement side,FrameworkElement search,FrameworkElement root){
    auto check=[](FrameworkElement fe,PCWSTR key){
        if(!fe){Wh_SetStringValue(key,L"Absent");return;}
        auto b=fe.as<Controls::Border>();
        wchar_t result[200];
        swprintf_s(result,L"W=%.0f H=%.0f Radius=%.0f Edge=%d Glass=%d Theme=%d",
            fe.ActualWidth(),fe.ActualHeight(),b.CornerRadius().TopLeft,
            !!b.BorderBrush().try_as<LinearGradientBrush>(),
            !!b.Background().try_as<XamlCompositionBrushBase>(),int(fe.ActualTheme()));
        Wh_SetStringValue(key,result);
    };
    check(main,L"Main"); check(side,L"Phone"); check(search,L"Search");
    Wh_SetIntValue(L"Dark",root.ActualTheme()==ElementTheme::Dark);
}
void show(){
    start=std::chrono::steady_clock::now();
    started=true;
    if(!rendered)rendered=CompositionTarget::Rendered([](auto&&,auto&& args) noexcept {
        if(!started)return;
        auto us=std::chrono::duration_cast<std::chrono::microseconds>(std::chrono::steady_clock::now()-start).count();
        started=false;
        Wh_SetIntValue(L"VisibleToRenderUs",int(us));
        Wh_SetIntValue(L"FrameUs",int(args.FrameDuration().count()/10));
        Wh_SetIntValue(L"ApplyUs",applyUs);
        try{
            if(samples.size()>400)samples.clear();
            samples+=std::to_wstring(us)+L"/"+std::to_wstring(applyUs)+L" ";
            Wh_SetStringValue(baseline?L"NativeSamples":L"GlassSamples",samples.c_str());
        }catch(...){}
    });
}
void stop(){
    if(rendered) CompositionTarget::Rendered(rendered);
    rendered={}; started=false; samples.clear();
}
}
