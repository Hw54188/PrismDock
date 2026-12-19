// Diagnostic builds only. Export only the taskbar's own XAML visual, never the screen.
namespace snapshot {
using namespace winrt::Windows::UI::Xaml::Media::Imaging;
using Buffer=winrt::Windows::Storage::Streams::IBuffer;
struct DebugState {
    RenderTargetBitmap bmp{nullptr};
    wf::IAsyncAction drawing{nullptr};
    wf::IAsyncOperation<Buffer> pixels{nullptr};
    int shot=0;
    F desktop{nullptr};
    Controls::Panel chart{nullptr};
    wf::IInspectable saved{nullptr};
    ULONGLONG next=0;
    std::vector<std::pair<Controls::Border,Media::Brush>> overrides;
    std::wstring report;
};
thread_local DebugState d;
void restore(){
    if(d.desktop)try{
        paintDesktop(d.desktop,0);
        d.desktop=nullptr;
    }catch(...){}
    if(d.chart)try{
        auto prop=Controls::Panel::BackgroundProperty();
        if(d.saved==DependencyProperty::UnsetValue())d.chart.ClearValue(prop);
        else d.chart.SetValue(prop,d.saved);
        d.chart=nullptr;
    }catch(...){}
    for(auto& pair:d.overrides)try { pair.first.Background(pair.second); }catch(...){}
    d.overrides.clear();
}
void reset() noexcept {
    try{restore();d={};}catch(...){}
}
void write(PCWSTR filename,const void* data,DWORD len){
    wchar_t storage[MAX_PATH]{};
    if(!Wh_GetModStoragePath(storage,ARRAYSIZE(storage)))return;
    auto path=std::filesystem::path(storage)/filename;
    auto f=CreateFileW(path.c_str(),GENERIC_WRITE,FILE_SHARE_READ,nullptr,CREATE_ALWAYS,FILE_ATTRIBUTE_NORMAL,nullptr);
    if(f!=INVALID_HANDLE_VALUE){DWORD written;WriteFile(f,data,len,&written,nullptr);CloseHandle(f);}
}
void scan(F e,std::wstring kind,int depth,bool tint,UIElement const& content){
    if(!e||depth>29)return;
    auto cls=winrt::get_class_name(e);
    if(cls==L"Taskbar.TaskListButton")kind=L"App";
    if(cls==L"Taskbar.ExperienceToggleButton")kind=L"StartTask";
    if(cls==L"Taskbar.AugmentedEntryPointButton")kind=L"Widget";
    if(cls==L"SearchUx.SearchUI.SearchButtonControl" ||cls==L"SearchUx.SearchUI.SearchIconButton")kind=L"Search";
    if(cls==L"SystemTray.ChevronIconView")kind=L"Chevron";
    if(cls==L"SystemTray.NotifyIconView")kind=L"Notify";
    if(cls==L"SystemTray.OmniButton")kind=L"Quick";
    if(cls==L"SystemTray.IconView" && kind.empty())kind=L"Status";
    auto name=e.Name();
    if(!tint && (kind==L"Search"||kind==L"StartTask"||kind==L"App") && name==L"BackgroundElement"){
        auto r=bounds(e,content);
        wchar_t row[440];
        swprintf_s(row,L"# %s %s %s %.1f %.1f %.1f %.1f vis=%d alpha=%.2f depth=%d\n",kind.c_str(),cls.c_str(),name.c_str(),r.X,r.Y,r.Width,r.Height,int(e.Visibility()),e.Opacity(),depth);
        d.report+=row;
        if(kind!=L"App"){
            auto b=e.as<Controls::Border>();
            auto a=b.Background()?b.Background().try_as<Media::SolidColorBrush>():nullptr;
            d.report+=L"# Plate "+kind+L" "+std::to_wstring(a?int(a.Color().A):-1)+L"\n";
        }
    }
    if(kind.size() && (name==L"BackgroundBorder"||name==L"BackgroundElement"||name==L"Background"||name==L"BackgroundRectangle")){
        if(auto b=e.try_as<Controls::Border>()){
            auto r=bounds(e,content);
            if(r.X>=0 && r.Width>0 && r.Height>0){
                if(!tint){
                    wchar_t row[320];
                    auto m=e.Margin();auto c=b.CornerRadius();
                    swprintf_s(row,L"%s %s %.1f %.1f %.1f %.1f %.1f %.1f %.1f %.1f %.1f\n",kind.c_str(),name.c_str(),r.X,r.Y,r.Width,r.Height,c.TopLeft,m.Left,m.Top,m.Right,m.Bottom);
                    d.report+=row;

                }else if(kind==L"Chevron"||kind==L"Widget"||kind==L"Search"||kind==L"StartTask"||kind==L"Quick"||kind==L"Notify"||
                        (kind==L"App"&&std::none_of(d.overrides.begin(),d.overrides.end(),[](auto &p){return p.first.Name()==L"BackgroundElement"&&p.first.ActualWidth()>=30;}))){
                    auto local=b.ReadLocalValue(Controls::Border::BackgroundProperty());
                    if(local && local!=DependencyProperty::UnsetValue()&&!local.try_as<Media::Brush>())return;
                    d.overrides.emplace_back(b,b.Background());
                    b.Background(Media::SolidColorBrush({100,255,255,255}));
                }
            }
        }
    }
    int count=V::GetChildrenCount(e);
    for(int i=0;i<count;++i){
        auto child=V::GetChild(e,i);
        if(child)scan(child.try_as<F>(),kind,depth+1,tint,content);
    }
}
void process(ULONGLONG now) noexcept {
    if(d.shot>1||now<d.next)return;
    try {
        F frame{nullptr};
        for(auto& [id,n]:nodes)if(n->kind==L"frame" && (frame=n->weak.get()) && frame.ActualWidth()>0)break;
        if(!frame || frame.ActualWidth()<200 ||frame.ActualHeight()>120){restore();return;}
        if(d.pixels){
            if(d.pixels.Status()==wf::AsyncStatus::Started)return;
            auto pixels=d.pixels.GetResults();
            auto w=d.bmp.PixelWidth(),h=d.bmp.PixelHeight();
            if(w>0 && w<=10000 && h>0 && h<=240 && pixels.Length()==4u*w*h){
                std::vector<BYTE> data(sizeof(BITMAPFILEHEADER)+sizeof(BITMAPINFOHEADER)+pixels.Length());
                auto header=(BITMAPFILEHEADER*)data.data();
                header->bfType=0x4d42;header->bfSize=data.size();header->bfOffBits=sizeof(*header)+sizeof(BITMAPINFOHEADER);
                auto info=(BITMAPINFOHEADER*)(data.data()+sizeof(*header));info->biSize=sizeof(*info);info->biWidth=w;info->biHeight=-h;info->biPlanes=1;info->biBitCount=32;
                memcpy(data.data()+header->bfOffBits,pixels.data(),pixels.Length());
                if(w>=260){
                    constexpr unsigned crop=260;
                    auto start=header->bfOffBits;
                    for(int y=0;y<h;++y)memmove(data.data()+start+y*crop*4,pixels.data()+4*((y+1)*w-crop),crop*4);
                    info->biWidth=crop;header->bfSize=start+crop*h*4;
                    write(d.shot?L"end-active.bmp":L"end-rest.bmp",data.data(),header->bfSize);
                    info->biWidth=w;header->bfSize=data.size();
                    memcpy(data.data()+start,pixels.data(),pixels.Length());
                }
                write(!d.shot?L"rest.bmp":d.shot==1?L"tint.bmp":L"lens.bmp",data.data(),data.size());
            }
            restore();d.pixels=nullptr;d.bmp=nullptr;++d.shot;d.next=now+100;return;
        }
        if(d.drawing){
            if(d.drawing.Status()==wf::AsyncStatus::Started)return;
            d.drawing.GetResults();d.drawing=nullptr;d.pixels=d.bmp.GetPixelsAsync();return;
        }
        auto root=frame.XamlRoot().Content();
        if(d.next!=1){
            auto panel=V::GetChild(frame,0).try_as<Controls::Panel>();
            if(!panel){d.shot=3;return;}
            auto prop=Controls::Panel::BackgroundProperty();
            d.saved=panel.ReadLocalValue(prop);
            if(d.saved && d.saved!=DependencyProperty::UnsetValue()&&!d.saved.try_as<Media::Brush>()){d.shot=3;return;}
            Media::LinearGradientBrush b;
            b.StartPoint({0.83f,0});b.EndPoint({1,0.14f});
            for(float x:{0.f,1.f}){
                Media::GradientStop stop;stop.Offset(x);
                stop.Color(x<.5f?winrt::Windows::UI::Color{255,210,212,225}:winrt::Windows::UI::Color{255,142,157,178});
                b.GradientStops().Append(stop);
            }
            d.chart=panel;panel.Background(b);
            for(auto& [id,n]:nodes)if(n->kind==L"pipe"){
                auto f=n->weak.get();if(!f)continue;
                d.desktop=f;
                paintDesktop(f,lightTarget(d.shot));
                break;
            }
            d.next=1;return;
        }
        if(!d.shot)scan(frame,L"",0,false,root);
        if(!d.shot)write(L"shapes.txt",d.report.data(),d.report.size()*2);
        d.bmp=RenderTargetBitmap();
        d.drawing=d.bmp.RenderAsync(frame);
    }catch(...){restore();d.shot=3;Wh_SetIntValue(L"SnapshotError",winrt::to_hresult());}
}
}
