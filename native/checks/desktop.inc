namespace desktopTest {
void walk(F e,UIElement const& root,int level,std::wstring& s){
    if(!e||level>18)return;
    auto r=bounds(e,root);
    auto cls=winrt::get_class_name(e);
    auto margin=e.Margin();
    wchar_t row[540];
    swprintf_s(row,L"%*s%s#%s x%.1f y%.1f w%.1f h%.1f hit%d vis%d opacity%.2f min%.1f max%.1f margin%.1f,%.1f\n",level,L"",cls.c_str(),e.Name().c_str(),r.X,r.Y,r.Width,r.Height,e.IsHitTestVisible(),int(e.Visibility()),e.Opacity(),e.MinWidth(),e.MaxWidth(),margin.Left,margin.Right);
    s+=row;
    if(e.Name()==L"ShowDesktopPipe"){
        s+=L"column="+std::to_wstring(Controls::Grid::GetColumn(e))+L" span="+std::to_wstring(Controls::Grid::GetColumnSpan(e))+L" clip="+std::to_wstring(bool(e.Clip()))+L"\n";
        auto g=parent(e).as<Controls::Grid>();
        for(auto col:g.ColumnDefinitions())s+=L"column width="+std::to_wstring(col.ActualWidth())+L"\n";
    }
    if(auto g=e.try_as<Controls::Grid>()){
        for(auto group:VisualStateManager::GetVisualStateGroups(g)){
            s+=L"states ";s+=group.Name();s+=L" ";
            for(auto state:group.States()){s+=state.Name();s+=L",";}s+=L"\n";
        }
    }
    int n=V::GetChildrenCount(e);
    for(int i=0;i<n;i++)walk(V::GetChild(e,i).try_as<F>(),root,level+1,s);
}
void check() noexcept try{
    for(auto& [id,n]:nodes){
        if(n->kind!=L"desktop")continue;
        auto e=n->weak.get();if(!e||!e.XamlRoot())continue;
        auto root=e.XamlRoot().Content();
        auto r=bounds(e,root);
        if(r.Width<1||r.X<0)continue;
        std::wstring s;
        walk(e,root,0,s);
        for(auto& [key,node]:nodes)if(node->kind==L"surface"){
            auto f=node->weak.get();if(!f||f.XamlRoot()!=e.XamlRoot())continue;
            auto glass=bounds(f,root);
            s+=L"DockRight="+std::to_wstring(glass.X+glass.Width)+L"\n";
        }
        for(float y:{5.f,12.f,24.f,36.f,42.f}){
            s+=std::to_wstring(int(y))+L" hits ";
            for(int i=-3;i<int(r.Width)+14;i++){
                wchar_t code=L'.';
                auto hits=V::FindElementsInHostCoordinates(wf::Point{r.X+i+.5f,r.Y+y},root);
                for(auto hit:hits){
                    auto f=hit.try_as<F>();
                    for(int j=0;f&&j<16;++j){
                        if(f==e){code=L'+';break;}
                        f=parent(f);
                    }
                    break;
                }
                s+=code;
            }
            s+=L"\n";
        }
        for(auto& [key,node]:nodes)if(node->kind==L"pipe"){
            auto f=node->weak.get();if(!f||f.XamlRoot()!=e.XamlRoot())continue;
            auto grid=parent(f);
            auto box=bounds(grid,root);
            auto shape=f.as<Shapes::Rectangle>();
            auto go=[&](int mode,float x,bool down){
                int state=desktopState(box,x,box.Y+box.Height/2,down);
                if(!paintDesktop(f,lightTarget(state)))return false;
                auto light=endLight(f);
                return mode==state && light && std::abs(light.Opacity()-lightTarget(mode))<.001 &&
                    shape.Width()<=2 && shape.StrokeThickness()==0;
            };
            bool hot=go(1,box.X+box.Width-.5f,false),pressed=go(2,box.X+.5f,true),rest=go(0,box.X-1,false);
            s+=L"Hover="+std::to_wstring(hot)+L" Press="+std::to_wstring(pressed)+L" Restore="+std::to_wstring(rest)+L"\n";
            paintDesktop(f,node->desktopLight);
        }
        snapshot::write(L"desktop.txt",s.data(),s.size()*2);
        break;
    }
}catch(...){Wh_SetIntValue(L"DesktopTestError",winrt::to_hresult());}
}
