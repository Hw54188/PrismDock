// The taskbar uses a separate refracted image over a blurred center. Here the
// same RGB weighting biases the menu's existing blur. Only one blur samples
// the live desktop. The normalization brush only sees a static geometry mask.
namespace startLens {
using Source = wge::IGraphicsEffectSource;
Source blend(Source a, Source b, D2D1_BLEND_MODE mode, PCWSTR name) {
    auto effect=winrt::make_self<CompositeEffect>();
    effect->Blend=mode;
    effect->Name(name);
    effect->Sources={a,b};
    return *effect;
}
wuc::CompositionSurfaceBrush weights(wuc::Compositor const& compositor,
                                      bool companion, float amount) {
    // Two logical pixels per texel. XAML stretches the map with the panel.
    const int w=companion?139:417, h=432;
    constexpr int head=sizeof(BITMAPFILEHEADER)+sizeof(BITMAPINFOHEADER);
    std::vector<BYTE> data(head+4*w*h,255);
    BITMAPFILEHEADER file{};
    file.bfType=0x4d42; file.bfSize=data.size(); file.bfOffBits=head;
    BITMAPINFOHEADER info{};
    info.biSize=sizeof(info); info.biWidth=w; info.biHeight=h;
    info.biPlanes=1; info.biBitCount=32; info.biSizeImage=w*h*4;
    memcpy(data.data(),&file,sizeof(file));
    memcpy(data.data()+sizeof(file),&info,sizeof(info));
    const float r=std::clamp(Wh_GetIntSetting(L"StartGlass.Corner"),6,24);
    const float chroma=std::clamp(Wh_GetIntSetting(L"StartGlass.Dispersion"),0,100)*.01f;
    for(int y=0;y<h;y++){
        float dy=r-1-2*std::min(y,h-1-y);
        for(int x=0;x<w;x++){
            if(dy<0 && x==16) x=w-16;
            float dx=r-1-2*std::min(x,w-1-x);
            float d=r-(dx>0 && dy>0?std::sqrt(dx*dx+dy*dy):std::max(dx,dy));
            for(int c=0;c<3;c++){
                float shift=(c-1)*chroma*(1.2f+amount*1.45f);
                float t=std::clamp((d-3.f-amount*4.f+shift)/8.f,0.f,1.f);
                data[head+4*(y*w+x)+c]=BYTE(255-234*amount*(1-t*t*t));
            }
        }
    }
    winrt::com_ptr<IStream> memory;
    memory.attach(SHCreateMemStream(data.data(),static_cast<UINT>(data.size())));
    if(!memory)throw winrt::hresult_error(E_OUTOFMEMORY);
    winrt::Windows::Storage::Streams::IRandomAccessStream stream{nullptr};
    winrt::check_hresult(CreateRandomAccessStreamOverStream(memory.get(),BSOS_DEFAULT,
                         winrt::guid_of<decltype(stream)>(),winrt::put_abi(stream)));
    auto brush=compositor.CreateSurfaceBrush(Media::LoadedImageSurface::StartLoadFromStream(stream));
    brush.Stretch(wuc::CompositionStretch::Fill);
    return brush;
}

wuc::CompositionBrush create(wuc::Compositor const& compositor,
                            wuc::CompositionBackdropBrush const& scene,
                            GaussianBlurEffect& blur, ColorMatrixEffect& saturation,
                            CompositeEffect& final, bool companion) noexcept {
    unsigned stage=0;
    float amount=std::clamp(Wh_GetIntSetting(L"StartGlass.Refraction"),0,100)*.01f;
#ifdef PRISM_PROBE
    Wh_SetIntValue(companion?L"SideLensAmount":L"MainLensAmount",int(amount*10000));
    Wh_SetIntValue(companion?L"SideLensBlur":L"MainLensBlur",int(blur.BlurAmount*100));
#endif
    if(amount==0 || blur.BlurAmount==0)return nullptr;
    auto input=blur.Source;
    auto original=saturation.Source;
    auto border=blur.BorderMode;
    try {
        stage=1;
#ifdef PRISM_PROBE
        const auto weightsStart=std::chrono::steady_clock::now();
#endif
        auto mask=weights(compositor,companion,amount);
#ifdef PRISM_PROBE
        const auto weightsEnd=std::chrono::steady_clock::now();
        Wh_SetIntValue(companion?L"SideLensWeightsUs":L"MainLensWeightsUs",
            int(std::chrono::duration_cast<std::chrono::microseconds>(weightsEnd-weightsStart).count()));
#endif
        stage=2;
        auto weight=wuc::CompositionEffectSourceParameter(L"Weight");
        auto norm=winrt::make_self<GaussianBlurEffect>();
        norm->Source=weight;
        norm->BlurAmount=blur.BlurAmount;
        norm->BorderMode=D2D1_BORDER_MODE_HARD;
        auto energy=compositor.CreateEffectFactory(*norm).CreateBrush();
        energy.SetSourceParameter(L"Weight",mask);
        stage=3;
        blur.Source=blend(input,weight,D2D1_BLEND_MODE_MULTIPLY,L"Field");
        blur.BorderMode=D2D1_BORDER_MODE_HARD;
        saturation.Source=blend(wuc::CompositionEffectSourceParameter(L"Energy"),
                                original,D2D1_BLEND_MODE_DIVISION,L"Normalize");
        stage=4;
#ifdef PRISM_PROBE
        const auto factoryStart=std::chrono::steady_clock::now();
#endif
        auto factory=compositor.CreateEffectFactory(final);
        winrt::check_hresult(factory.ExtendedError());
#ifdef PRISM_PROBE
        const auto factoryEnd=std::chrono::steady_clock::now();
        Wh_SetIntValue(companion?L"SideLensFactoryUs":L"MainLensFactoryUs",
            int(std::chrono::duration_cast<std::chrono::microseconds>(factoryEnd-factoryStart).count()));
#endif
        stage=5;
        auto brush=factory.CreateBrush();
        brush.SetSourceParameter(L"backdrop",scene);
        brush.SetSourceParameter(L"Weight",mask);
        brush.SetSourceParameter(L"Energy",energy);
#ifdef PRISM_PROBE
        const auto brushEnd=std::chrono::steady_clock::now();
        Wh_SetIntValue(companion?L"SideLensBrushUs":L"MainLensBrushUs",
            int(std::chrono::duration_cast<std::chrono::microseconds>(brushEnd-factoryEnd).count()));
#endif
#ifdef PRISM_PROBE
        Wh_SetIntValue(companion?L"SideLens":L"MainLens",1);
        Wh_SetIntValue(companion?L"SideLensError":L"MainLensError",0);
#endif
        return brush;
    }catch(...){
        auto hr=winrt::to_hresult();
        blur.Source=input;
        blur.BorderMode=border;
        saturation.Source=original;
        Wh_Log(L"Start glass: regular blur fallback %08X",hr);
#ifdef PRISM_PROBE
        Wh_SetIntValue(companion?L"SideLensError":L"MainLensError",int(hr));
        Wh_SetIntValue(companion?L"SideLensStage":L"MainLensStage",int(stage));
#endif
        return nullptr;
    }
}
} // namespace startLens
