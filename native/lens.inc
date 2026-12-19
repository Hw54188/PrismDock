// The effect operates on the live Composition backdrop in logical pixels, applied
// before the taskbar icons are drawn. No screen capture or wallpaper copy.
namespace prismLens {
using Source=wge::IGraphicsEffectSource;
inline auto over(Source a,Source b,D2D1_COMPOSITE_MODE mode){
    auto c=winrt::make_self<CompositeEffect>();c->Mode=mode;
    c->Sources.push_back(a);c->Sources.push_back(b);return c;
}
inline PCWSTR StatusKey(prismMaterial::Role role) noexcept {
    return role==prismMaterial::Role::QuickSettings?L"QuickSettingsLens":
           role==prismMaterial::Role::Preview?L"PreviewLens":L"Lens";
}
inline PCWSTR RadiusKey(prismMaterial::Role role) noexcept {
    return role==prismMaterial::Role::QuickSettings?L"QuickSettingsLensMaskRadius":
           role==prismMaterial::Role::Preview?L"PreviewLensMaskRadius":L"LensMaskRadius";
}
inline PCWSTR FailureKey(prismMaterial::Role role) noexcept {
    return role==prismMaterial::Role::QuickSettings?L"QuickSettingsLensFailure":
           role==prismMaterial::Role::Preview?L"PreviewLensFailure":L"LensFailure";
}
inline void record(PCWSTR text,prismMaterial::Role role) noexcept {
    if(Wh_GetIntSetting(L"Advanced.Diagnostics")) Wh_SetStringValue(StatusKey(role),text);
}
// Keep recent geometry maps across settings reloads. A live effect retains
// its own brush even when a previous recipe leaves this UI-thread cache.
struct SurfaceCache {
    static constexpr size_t capacity=16;
    using Brush=wuc::CompositionSurfaceBrush;
    std::list<std::pair<std::wstring,Brush>> entries;
    uint64_t hits=0,misses=0;
    Brush lookup(PCWSTR key){
        for(auto it=entries.begin();it!=entries.end();++it){
            if(it->first!=key)continue;
            entries.splice(entries.begin(),entries,it);
            ++hits;
            return it->second;
        }
        return nullptr;
    }
    void remember(PCWSTR key,Brush const& brush){
        entries.emplace_front(key,brush);
        if(entries.size()>capacity)entries.pop_back();
        ++misses;
    }
    void clear() noexcept {
        entries.clear();
        hits=misses=0;
    }
};
thread_local SurfaceCache fieldCache;
inline void resetCache() noexcept {
    fieldCache.clear();
}
inline void reportCache(prismMaterial::Role role) noexcept {
    if(!Wh_GetIntSetting(L"Advanced.Diagnostics"))return;
    wchar_t text[160];
    swprintf_s(text,L"Hits=%llu Misses=%llu Entries=%zu",
        (unsigned long long)fieldCache.hits,(unsigned long long)fieldCache.misses,
        fieldCache.entries.size());
    Wh_SetStringValue(role==prismMaterial::Role::QuickSettings?L"MaterialCacheQuickSettings":
                      role==prismMaterial::Role::Preview?L"MaterialCachePreview":L"MaterialCacheDock",text);
}
// Two geometry maps. One packs coverage (G) and rim light (B). The other
// holds independent RGB sampling weights. XAML scales both with the Dock.
// No pixel in this texture comes from the desktop.
static wuc::CompositionSurfaceBrush field(wuc::Compositor const& compositor,
                                         int w,int h,int refraction,int dispersion,
                                         int corner,bool spectral){
    wchar_t cacheKey[128];
    const auto compositorId=static_cast<unsigned long long>(
        reinterpret_cast<uintptr_t>(winrt::get_abi(compositor)));
    swprintf_s(cacheKey,L"%llx:%d:%d:%d:%d:%d",compositorId,w,h,refraction,
        spectral?dispersion:-1,corner);
    if(auto hit=fieldCache.lookup(cacheKey))return hit;
    const float gain=std::clamp(refraction,1,100)*.01f;
    const float radius=float(corner);
    const float chroma=spectral?float(dispersion)*.01f:-1.f;
    constexpr int head=sizeof(BITMAPFILEHEADER)+sizeof(BITMAPINFOHEADER);
    std::vector<BYTE> bytes(head+w*h*4);
    BITMAPFILEHEADER fh{};fh.bfType=0x4d42;fh.bfSize=bytes.size();fh.bfOffBits=head;
    BITMAPINFOHEADER ih{};ih.biSize=sizeof(ih);ih.biWidth=w;ih.biHeight=h;
    ih.biPlanes=1;ih.biBitCount=32;ih.biSizeImage=w*h*4;
    memcpy(bytes.data(),&fh,sizeof(fh));memcpy(bytes.data()+sizeof(fh),&ih,sizeof(ih));
    auto ramp=[](float t){return std::clamp(t,0.f,1.f);};
    for(int y=0;y<h;y++)for(int x=0;x<w;x++){
        float dx=radius-.5f-std::min(x,w-1-x),dy=radius-.5f-std::min(y,h-1-y);
        float d=radius-(dx>0&&dy>0?std::sqrt(dx*dx+dy*dy):std::max(dx,dy));
        int i=head+4*(w*y+x);
        if(chroma<0){
            float a=ramp((10.5f-d)/7.f);
            float shine=ramp(1.f-d/6.5f);
            bytes[i]=BYTE((y<h/2?66:48)*shine*shine*ramp(gain*1.25f));
            bytes[i+1]=BYTE(255*a*a*(3-2*a)*ramp(gain*1.36f));
        }else{
            // Model dispersion as slightly different refractive indices.
            // The nonzero floor avoids dividing by zero on a dark rim.
            for(int c=0;c<3;c++){
                float shift=(c-1)*chroma*(1.2f+gain*1.45f);
                float u=ramp((d-4.5f-gain*5.f+shift)/6.5f);
                bytes[i+c]=BYTE(2+253*u*u*u);
            }
        }
        bytes[i+3]=255;
    }
    winrt::com_ptr<IStream> mem;
    mem.attach(SHCreateMemStream(bytes.data(),static_cast<UINT>(bytes.size())));
    if(!mem)throw winrt::hresult_error(E_OUTOFMEMORY);
    winrt::Windows::Storage::Streams::IRandomAccessStream stream{nullptr};
    winrt::check_hresult(CreateRandomAccessStreamOverStream(mem.get(),BSOS_DEFAULT,winrt::guid_of<decltype(stream)>(),winrt::put_abi(stream)));
    auto brush=compositor.CreateSurfaceBrush(Media::LoadedImageSurface::StartLoadFromStream(stream));
    brush.Stretch(wuc::CompositionStretch::Fill);
    fieldCache.remember(cacheKey,brush);
    return brush;
}
wuc::CompositionBrush create(wuc::Compositor const& compositor,wuc::CompositionBackdropBrush const& scene,
                             Source base,Source tint,prismMaterial::Role role) noexcept {
    unsigned stage=0;
    try {
        const auto current=prismMaterial::ReadRecipe(role);
        const auto& recipe=current.recipe;
        if(Wh_GetIntSetting(L"Advanced.Diagnostics")){
            const auto radiusText=std::to_wstring(recipe.corner);
            Wh_SetStringValue(RadiusKey(role),radiusText.c_str());
        }
        const bool quick=role==prismMaterial::Role::QuickSettings;
        const bool preview=role==prismMaterial::Role::Preview;
        const int width=quick?360:preview?512:1000;
        const int height=quick?390:preview?240:44;
        // Apply a spatial bias BEFORE the low-pass filter. The kernel
        // centroid moves away from the nearest edge as the mask rises.
        auto weights=field(compositor,width,height,recipe.refraction,recipe.dispersion,
                           recipe.corner,false);
        auto cover=winrt::make_self<ColorMatrixEffect>();
        cover->Name(L"Coverage");
        cover->Source=wuc::CompositionEffectSourceParameter(L"Rim");
        std::fill_n(cover->Matrix,20,0.f);
        cover->AlphaMode=D2D1_COLORMATRIX_ALPHA_MODE_STRAIGHT;
        cover->Matrix[7]=1.f;
        auto spectrum=field(compositor,width,height,recipe.refraction,recipe.dispersion,
                            recipe.corner,true);
        reportCache(role);
        auto blend=[](Source a, Source b,D2D1_BLEND_MODE mode){
            auto c=over(a,b,D2D1_COMPOSITE_MODE_SOURCE_OVER);
            c->Blend=mode;return c;
        };
        stage=10;
        auto feed=blend(wuc::CompositionEffectSourceParameter(L"backdrop"),wuc::CompositionEffectSourceParameter(L"Spectrum"),D2D1_BLEND_MODE_MULTIPLY);
        feed->Name(L"Field");
        auto bent=winrt::make_self<GaussianBlurEffect>();
        bent->BlurAmount=6.2f;
        bent->Name(L"Deflect");
        bent->BorderMode=D2D1_BORDER_MODE_HARD;
        bent->Source=*feed;
        auto energy=winrt::make_self<GaussianBlurEffect>();
        energy->Name(L"Energy");
        energy->BlurAmount=bent->BlurAmount;
        energy->BorderMode=D2D1_BORDER_MODE_HARD;
        energy->Source=wuc::CompositionEffectSourceParameter(L"Spectrum");
        stage=14;
        auto energyMap=compositor.CreateEffectFactory(*energy).CreateBrush();
        energyMap.SetSourceParameter(L"Spectrum",spectrum);
        // Per channel: G(scene * weight) / G(weight). The Composition
        // division mode uses the second input as the numerator.
        auto normalize=blend(wuc::CompositionEffectSourceParameter(L"Norm"),*bent,D2D1_BLEND_MODE_DIVISION);
        normalize->Name(L"Normalize");
        auto patch=over(*cover,*normalize,D2D1_COMPOSITE_MODE_SOURCE_IN);
        patch->Name(L"RimSample");
        auto mix=over(base,*patch,D2D1_COMPOSITE_MODE_SOURCE_OVER);
        mix->Name(L"Mix");
        auto final=over(*mix,tint,D2D1_COMPOSITE_MODE_SOURCE_OVER);
        auto light=winrt::make_self<ColorMatrixEffect>();
        light->Name(L"Fresnel");
        light->Source=wuc::CompositionEffectSourceParameter(L"Rim");
        std::fill_n(light->Matrix,20,0.f);
        light->Matrix[11]=1.f;
        light->Matrix[16]=.90f;light->Matrix[17]=.96f;light->Matrix[18]=1.f;
        final->Sources.push_back(*light);
        stage=21;
        bool glint=true;
        wuc::CompositionEffectFactory factory{nullptr};
        try{factory=compositor.CreateEffectFactory(*final);winrt::check_hresult(factory.ExtendedError());}
        catch(...){
            // Retain the optical path on builds with a tighter graph budget.
            final->Sources.pop_back();glint=false;
            factory=compositor.CreateEffectFactory(*final);
        }
        winrt::check_hresult(factory.ExtendedError());
        stage=22;auto brush=factory.CreateBrush();
        stage=23;brush.SetSourceParameter(L"backdrop",scene);
        stage=26;brush.SetSourceParameter(L"Rim",weights);
        stage=27;
        brush.SetSourceParameter(L"Spectrum",spectrum);
        brush.SetSourceParameter(L"Norm",energyMap);
        if(Wh_GetIntSetting(L"Advanced.Diagnostics"))Wh_SetStringValue(FailureKey(role),L"");
        const bool chromatic=recipe.chromatic;
        record(glint?(chromatic?L"Active=1 Rounded=1 Glint=1 RGB=1":L"Active=1 Rounded=1 Glint=1 RGB=0"):
                     (chromatic?L"Active=1 Rounded=1 Glint=0 RGB=1":L"Active=1 Rounded=1 Glint=0 RGB=0"),role);
        return brush;
    }catch(...){
        auto err=winrt::to_hresult();
        if(Wh_GetIntSetting(L"Advanced.Diagnostics")) Wh_SetStringValue(FailureKey(role),winrt::to_message().c_str());
        wchar_t msg[120];swprintf_s(msg,L"Active=0 Stage=%u Error=%08X",stage,(unsigned)err);record(msg,role);
        Wh_Log(L"Prism optical fallback: %s",msg);
        return nullptr;
    }
}
} // namespace prismLens
