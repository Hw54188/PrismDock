"""Exercise the shipped chevron correction in a private Windows XAML island."""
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
#include <winrt/Windows.UI.Xaml.Hosting.h>
#include <winrt/Windows.UI.Xaml.Markup.h>
#include <winrt/Windows.UI.Xaml.Media.h>
#include <cmath>
#include <cstdio>
using namespace winrt::Windows::UI::Xaml;
#include "chevron.inc"

int main() try {
    winrt::init_apartment(winrt::apartment_type::single_threaded);
    auto manager=Hosting::WindowsXamlManager::InitializeForCurrentThread();
    auto island=Hosting::DesktopWindowXamlSource();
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
    auto delta=[&](){
        auto center=[&](FrameworkElement const& e){
            return e.TransformToVisual(panel).TransformPoint(
                {float(e.ActualWidth()/2),float(e.ActualHeight()/2)});
        };
        auto b=center(bg), g=center(glyph);
        return std::hypot(g.X-b.X,g.Y-b.Y);
    };
    layout(35,6);
    double before=delta(), worst=0;
    if(before<2.9 || glyph.ActualWidth()<10 || bg.ActualWidth()<28)return 1;
    prismChevron::Alignment align(panel);
    for(int width:{35,36,37,41,35}){
        for(double inset:{0.,6.,6.,0.,-6.,0.}){
            layout(width,inset);
            for(int pass=0;pass<4;++pass){
                align.update(glyph);
                worst=std::max(worst,double(delta()));
            }
            if(presenter.Margin().Right!=inset || bg.ActualWidth()!=30)return 2;
        }
    }
    printf("Initial offset %.2f DIP, maximum corrected offset %.2f DIP\n",before,worst);
    if(worst>.01)return 3;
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
    if(delta()>.01 || align.background.get()!=bg)return 7;
    glyph.Text(L"\uE971");
    align.update(glyph);
    if(align.shift || delta()<2.9)return 4;
    glyph.Text(L"\uED14");
    align.update(glyph);
    auto external=Media::TranslateTransform();
    external.X(1);
    glyph.RenderTransform(external);
    align.update(glyph);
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
