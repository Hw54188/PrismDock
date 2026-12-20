"""Exercise the shipped chevron and row animations in a private Windows XAML island."""
import ctypes
from ctypes import wintypes
import os
from pathlib import Path
import subprocess
import tempfile

native = Path(__file__).resolve().parents[1]
compiler = Path(os.environ["LOCALAPPDATA"]) / "Windhawk/Compiler/bin/clang++.exe"

# WindowsXamlManager requires the desktop host to declare its supported OS.
manifest = b"""<assembly xmlns="urn:schemas-microsoft-com:asm.v1" manifestVersion="1.0">
<compatibility xmlns="urn:schemas-microsoft-com:compatibility.v1"><application>
<maxversiontested Id="10.0.26100.0"/>
<supportedOS Id="{8e0f7a12-bfb3-4fe8-b9a5-48fd50a15a9a}"/>
</application></compatibility></assembly>"""

code = r"""
#include <windows.h>
#undef GetCurrentTime
#include <winrt/Windows.Foundation.h>
#include <winrt/Windows.Foundation.Collections.h>
#include <winrt/Windows.UI.Xaml.h>
#include <winrt/Windows.UI.Xaml.Controls.h>
#include <winrt/Windows.UI.Xaml.Data.h>
#include <winrt/Windows.UI.Xaml.Hosting.h>
#include <winrt/Windows.UI.Xaml.Markup.h>
#include <winrt/Windows.UI.Xaml.Media.h>
#include <cmath>
#include <chrono>
#include <cassert>
#include <vector>
#include <algorithm>
#include <cstdio>
#include <utility>
using namespace winrt::Windows::UI::Xaml;
#include "chevron.inc"
#include "reflow.inc"

void checkRow(Hosting::DesktopWindowXamlSource const& island) {
    auto root=Markup::XamlReader::Load(LR"(<Grid xmlns="http://schemas.microsoft.com/winfx/2006/xaml/presentation">
        <Border Name="Glass" />
        <StackPanel Name="Row" HorizontalAlignment="Left" Orientation="Horizontal">
            <Border Width="793"/>
            <Grid Width="44" Name="Slot"><Border Name="App" Width="24" Height="24"/></Grid>
            <Grid Name="Tray" Width="237">
                <Grid Name="SystemTrayFrameGrid">
                    <Border Width="35" Name="NotifyIconStack" HorizontalAlignment="Left"/>
                    <Border Width="32" Name="Language" HorizontalAlignment="Left" Margin="36,0,0,0"/>
                    <Border Width="32" Name="ShowDesktopStack" HorizontalAlignment="Right"/>
                </Grid>
            </Grid>
        </StackPanel>
    </Grid>)").as<Controls::Grid>();
    island.Content(root);
    auto find=[&](const wchar_t* name){return root.FindName(name).as<FrameworkElement>();};
    auto glass=find(L"Glass"), row=find(L"Row"), tray=find(L"Tray"), app=find(L"App");
    auto cap=find(L"ShowDesktopStack"), toggle=find(L"NotifyIconStack"), lang=find(L"Language");
    Media::ScaleTransform hover;
    hover.CenterX(12);hover.ScaleX(1.35);app.RenderTransform(hover);
    auto edge=[&](FrameworkElement const& e,bool right=false){
        return e.TransformToVisual(root).TransformPoint({right?float(e.ActualWidth()):0.f,0}).X;
    };
    prismReflow::Row animation;
    auto layout=[&](double w){
        // 16 visible apps. The recorded tray changes 237 -> 265 while
        // the frame increases by 14 and the centred glass grows by 28.
        double x=740-(w-237)/2;
        float width=float(x+7+837+w);
        tray.Width(w);
        glass.Margin({x,0,0,0});
        row.Margin({x+7,0,-x-7,0});
        root.Measure({width,48});
        root.Arrange({0,0,width,48});
        assert(row.ActualWidth()==837+w);
        animation.resize(row,glass,tray,1.);
    };
    layout(237);
    assert(!animation.active);
    double gap=100, jump=0;
    int frames=0;
    for(int i=0;i<40;++i){
        auto old=edge(app), oldGlass=edge(glass), oldEnd=edge(cap,true);
        layout(i%2?237:265);
        assert(animation.active);
        jump=std::max({jump,std::abs(double(edge(app)-old)),std::abs(double(edge(glass)-oldGlass)),
                       std::abs(double(edge(cap,true)-oldEnd))});
        int count=(i%3 && i!=39)?4:24;
        for(int k=1;k<=count;++k){
            animation.change.elapsed=k*prismReflow::Transition::duration/24;
            animation.paint();
            ++frames;
            gap=std::min(gap,double(edge(toggle)-edge(app,true)));
            assert(std::abs(edge(cap,true)-edge(glass,true))<.01);
            assert(std::abs(edge(toggle,true)-edge(toggle)-35)<.01);
            assert(std::abs(edge(lang,true)-edge(lang)-32)<.01);
            assert(std::abs(edge(app,true)-edge(app)-32.4)<.01);
            assert(std::abs(edge(row)-edge(glass)-7)<.01);
        }
    }
    assert(!animation.advance() && app.RenderTransform()==hover);
    assert(edge(row)==747 && edge(tray)==1584 && edge(glass,true)==1821);
    printf("%d frames, 40 reversals, app/tray gap %.3f DIP, transition jump %.3f DIP\n",frames,gap,jump);
    assert(gap>5.79 && jump<.01);
    // Skip a foreign transform without leaving the other layers displaced.
    Media::TranslateTransform foreign;
    cap.RenderTransform(foreign);
    layout(265);
    assert(!animation.active && cap.RenderTransform()==foreign && edge(row)==733);
    prismReflow::Transition change;
    assert(!change.start({747,1081,237,1}));
    assert(!change.start({725,1125,237,1})); // real app insertion
    assert(!change.start({711,1153,265,1.5})); // DPI change
}

int main() try {
    winrt::init_apartment(winrt::apartment_type::single_threaded);
    auto manager=Hosting::WindowsXamlManager::InitializeForCurrentThread();
    auto island=Hosting::DesktopWindowXamlSource();
    checkRow(island);
    auto panel=Markup::XamlReader::Load(LR"(<Grid xmlns="http://schemas.microsoft.com/winfx/2006/xaml/presentation"
        Name="ContainerGrid" Padding="2,0,0,0" BorderThickness="1,0,0,0">
        <Border Name="BackgroundBorder" Width="30" Height="32" HorizontalAlignment="Center" VerticalAlignment="Center"/>
        <ContentPresenter Name="ContentPresenter" HorizontalAlignment="Center" HorizontalContentAlignment="Center">
            <Grid><TextBlock Name="InnerTextBlock" Text="&#xED14;" FontFamily="Segoe Fluent Icons"
                FontSize="14" HorizontalAlignment="Center" VerticalAlignment="Center"/></Grid>
        </ContentPresenter>
    </Grid>)").as<Controls::Grid>();
    island.Content(panel);
    auto bg=panel.FindName(L"BackgroundBorder").as<Controls::Border>();
    auto presenter=panel.FindName(L"ContentPresenter").as<FrameworkElement>();
    auto glyph=panel.FindName(L"InnerTextBlock").as<Controls::TextBlock>();
    auto layout=[&](int width,double right){
        presenter.Margin({0,0,right,0});
        panel.Measure({float(width),48});
        panel.Arrange({0,0,float(width),48});
    };
    auto delta=[&](FrameworkElement const& visual){
        auto center=[&](FrameworkElement const& e){
            return e.TransformToVisual(panel).TransformPoint(
                {float(e.ActualWidth()/2),float(e.ActualHeight()/2)});
        };
        auto b=center(bg), g=center(visual);
        return std::hypot(g.X-b.X,g.Y-b.Y);
    };
    layout(35,6);
    double before=delta(glyph), worst=0;
    if(before<2.9 || glyph.ActualWidth()<10 || bg.ActualWidth()<28)return 1;
    prismChevron::Alignment align(panel);
    // Simulate independent shell animations. No alignment update or layout
    // pass between frames: a sibling translation would leave the icon behind.
    auto slide=Media::TranslateTransform();
    auto hover=Media::TranslateTransform();
    presenter.RenderTransform(slide);
    bg.RenderTransform(hover);
    int frames=0;
    double split=0;
    for(int width:{35,36,37,41,35}){
        for(double inset:{0.,6.,6.,0.,-6.,0.}){
            layout(width,inset);
            align.update(glyph);
            layout(width,inset);
            if(!align.icon || glyph.Opacity()!=0 || bg.Child()!=align.icon ||
               align.icon.IsHitTestVisible() || align.icon.ActualWidth()<10)return 8;
            for(double x:{0.,-16.,-32.,-12.,0.,16.,32.,7.,0.}){
                slide.X(x);
                hover.X(-x/3);
                hover.Y(x/8);
                split=std::max(split,double(delta(glyph)));
                worst=std::max(worst,double(delta(align.icon)));
                ++frames;
            }
            if(presenter.Margin().Right!=inset || bg.ActualWidth()!=30)return 2;
        }
    }
    printf("%d frames, initial %.2f DIP, independent %.2f DIP, shared %.2f DIP\n",frames,before,split,worst);
    if(worst>.01 || split<16)return 3;
    // Retain the old border as a live object while the template replaces it.
    auto old=bg;
    bg=Controls::Border();
    bg.Name(L"BackgroundBorder");
    bg.Width(30);
    bg.Height(32);
    bg.HorizontalAlignment(HorizontalAlignment::Center);
    bg.VerticalAlignment(VerticalAlignment::Center);
    panel.Children().SetAt(0,bg);
    layout(35,6);
    align.update(glyph);
    layout(35,6);
    if(!align.icon || delta(align.icon)>.01 || align.background.get()!=bg || old.Child())return 7;
    glyph.Text(L"\uE971");
    align.update(glyph);
    if(align.icon || bg.Child() || glyph.Opacity()!=1 || delta(glyph)<2.9)return 4;
    glyph.Text(L"\uED14");
    align.update(glyph);
    if(!align.icon)return 9;
    auto external=Media::TranslateTransform();
    external.X(1);
    glyph.RenderTransform(external);
    align.update(glyph);
    auto other=Controls::Grid();
    bg.Child(other);
    align.update(glyph);
    if(align.icon || bg.Child()!=other || glyph.Opacity()!=1)return 10;
    align.restore(glyph);
    if(glyph.RenderTransform()!=external || external.X()!=1)return 5;
    island.Close();
    puts("PASS: repeated drops, native arrow and external transform ownership");
    return 0;
} catch(winrt::hresult_error const& err){
    fprintf(stderr,"0x%08x %ls\n",(int)err.code(),err.message().c_str());
    return 6;
}
"""

with tempfile.TemporaryDirectory() as tmp:
    source = Path(tmp) / "chevron.cpp"
    exe = source.with_suffix(".exe")
    source.write_text(code, "utf8")
    subprocess.run([str(compiler), "-std=c++23", "-target", "x86_64-w64-mingw32",
                    "-static", "-I", str(native), str(source), "-o", str(exe),
                    "-lwindowsapp", "-lole32"], check=True)
    kernel = ctypes.WinDLL("kernel32", use_last_error=True)
    kernel.BeginUpdateResourceW.restype = wintypes.HANDLE
    handle = wintypes.HANDLE(kernel.BeginUpdateResourceW(str(exe), False))
    if not handle:
        raise ctypes.WinError(ctypes.get_last_error())
    if not kernel.UpdateResourceW(handle, 24, 1, 0, manifest, len(manifest)):
        error = ctypes.get_last_error()
        kernel.EndUpdateResourceW(handle, True)
        raise ctypes.WinError(error)
    if not kernel.EndUpdateResourceW(handle, False):
        raise ctypes.WinError(ctypes.get_last_error())
    subprocess.run([str(exe)], check=True, timeout=20)
