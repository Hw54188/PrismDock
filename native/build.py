"""Build the unified Prism Dock / Quick Settings / Start Windhawk mod."""
from pathlib import Path
import hashlib
import json
import os
import re
import subprocess
import sys
import time

import settings as unified_settings
import material as material_policy

here = Path(__file__).resolve().parent
wh = Path(os.environ["LOCALAPPDATA"]) / "Windhawk"
test = "--test" in sys.argv
capture = "--capture" in sys.argv


def digest(path):
    return hashlib.sha256(path.read_bytes()).hexdigest()


def part(file):
    return (here / file).read_text("utf-8-sig") + "\n"


# Both pinned GPL upstream sources are hash-checked before any of their lines
# enter the generated single-file mod.
src = here / "baseline-20261218-194705" / "windows-11-taskbar-styler.wh.cpp"
assert digest(src) == "91ff9039dfb79dd0c838ddab448329c7c5a8fea48919f3e6363387d3e2380e23"
start_src = here / "start" / "styler-1.8.cpp"
assert digest(start_src) == "45445a38b0a1edbc7438937b476d3859c589008f03e83118d103238f5ba758c2"
s = src.read_text("utf-8-sig").splitlines()
s8 = start_src.read_text("utf-8-sig").splitlines()


def lines(a, b):
    return "\n".join(s[a - 1:b]) + "\n"


def lines8(a, b):
    return "\n".join(s8[a - 1:b]) + "\n"


metadata = part("metadata.inc")
version_match = re.search(r"(?m)^// @version\s+(\S+)", metadata)
assert version_match, "metadata.inc has no version"
version = version_match.group(1)

engine = (lines(621, 641) + lines(11527, 11532) + lines(11617, 21505) +
          part("style.inc") + lines(21630, 22329))


def replace(find, sub):
    global engine
    assert engine.count(find) == 1, (find[:100], engine.count(find))
    engine = engine.replace(find, sub)


# Publish the watcher before XAML can deliver the first element on another thread.
start = engine.index('\n\n    // winrt::check_hresult(m_XamlDiagnostics.as<IVisualTreeService3>()')
end = engine.index('\n}\n\nVisualTreeWatcher::~', start)
replace(engine[start:end], '')
replace('    void UnadviseVisualTreeChange();', '''    HRESULT Start();
    void WaitForActivation();
    void Retire() { m_retired = true; }
    void UnadviseVisualTreeChange();''')
replace('    void RecordCallbackThread();', '''    void RecordCallbackThread();
    void Advise() noexcept;
    void ConfirmTaskbar(wux::FrameworkElement const& element) noexcept;
    winrt::handle m_worker;
    std::atomic<bool> m_retired{false};
    std::atomic<bool> m_needsUnadvise{false};
    std::atomic<bool> m_checkTaskbar{false};''')
replace('    Wh_Log(L"UnadviseVisualTreeChange VisualTreeWatcher");',
        '''    if (!m_needsUnadvise.exchange(false)) return;
    Wh_Log(L"UnadviseVisualTreeChange VisualTreeWatcher");''')
replace('        ExchangeVisualTreeWatcher(winrt::make_self<VisualTreeWatcher>(site));',
        '''        auto watcher = winrt::make_self<VisualTreeWatcher>(site);
        ExchangeVisualTreeWatcher(watcher);
        return watcher->Start();''')
replace('    std::swap(g_visualTreeWatcher, watcher);',
        '''    if (g_visualTreeWatcher) g_visualTreeWatcher->Retire();
    std::swap(g_visualTreeWatcher, watcher);''')
replace('    RecordCallbackThread();', '''    if (m_retired.load()) return S_OK;
    const bool checkTaskbar = m_checkTaskbar.load();
    RecordCallbackThread();''')
replace('                    ApplyCustomizations(elementId, frameworkElement, element.Type);',
        '''                    ApplyCustomizations(elementId, frameworkElement, element.Type);
                    if (checkTaskbar) ConfirmTaskbar(frameworkElement);''')
replace('        watcher->UnadviseVisualTreeChange();',
        '''        watcher->WaitForActivation();
        watcher->UnadviseVisualTreeChange();''')
replace('void InitializeSettingsAndTap() {', part('watcher.inc') + '\nvoid InitializeSettingsAndTap() {')
replace('    HRESULT hr = InjectWindhawkTAP();\n    if (FAILED(hr)) {',
        '''    Wh_SetIntValue(ActivationErrorKey(), E_PENDING);
    if (!quickSettings::shellHost) Wh_SetIntValue(L"DockLiveAfterAdvise", 0);
    HRESULT hr = InjectWindhawkTAP();
    if (FAILED(hr)) {
        Wh_SetIntValue(ActivationErrorKey(), hr);
        g_initialized = false;''')
replace('struct ThemeTargetStyles {',
        'namespace prismMaterial {\n' + material_policy.runtime_tables() +
        part("material_runtime.inc") + '}  // namespace prismMaterial\n' +
        part("config.inc") + part("quick-settings.inc") + '\nstruct ThemeTargetStyles {')
replace('thread_local std::unordered_set<HWND> g_taskbarSurfaceSubclassedWindows;',
        'thread_local std::unordered_set<HWND> g_taskbarSurfaceSubclassedWindows;\n' +
        part("chevron.inc") + part("motion.inc"))
replace('    switch (uMsg) {\n        case WM_PAINT:\n            ResetTaskbarWindowSurface(hWnd);', '''    if (uMsg == WM_TIMER && wParam == prism::timerId()) {
        prism::tick(hWnd);
        return 0;
    }
    if (uMsg == WM_SETTINGCHANGE) {
        ++prism::motionVersion;
        prism::requestFrame(hWnd);
    }
    switch (uMsg) {
        case WM_PAINT:
            ResetTaskbarWindowSurface(hWnd);''')
replace('            g_taskbarSurfaceSubclassedWindows.erase(hWnd);',
        '            prism::forgetHost(hWnd);\n            g_taskbarSurfaceSubclassedWindows.erase(hWnd);')
replace('    g_taskbarSurfaceSubclassedWindows.insert(hWnd);',
        '    g_taskbarSurfaceSubclassedWindows.insert(hWnd);\n    prism::requestFrame(hWnd);')
replace("    // The app's resources can be reset during initialization, even after the",
        '''    prism::observe(elementId,element);
    // The app's resources can be reset during initialization, even after the''')
replace('winrt::Windows::Foundation::IInspectable SetOrClearValue(',
        '''namespace prism {
void setHighlightOwner(DependencyObject const& element, wf::IInspectable const& value, bool styleValue);
}

winrt::Windows::Foundation::IInspectable SetOrClearValue(''')
replace('        property == Shapes::Shape::FillProperty()) {\n        auto it = std::find_if(g_delayedBackgroundFillSet.begin(),',
        '''        property == Shapes::Shape::FillProperty()) {
        prism::setHighlightOwner(elementDo, value, styleValue);
        auto it = std::find_if(g_delayedBackgroundFillSet.begin(),''')
replace('void CleanupCustomizations(ElementId elementId) {',
        'void CleanupCustomizations(ElementId elementId) {\n    prism::forget(elementId);')
replace('void UninitializeForCurrentThread() {',
        'void UninitializeForCurrentThread() {\n    prism::stop();')
replace('    if (!g_settings.clickThroughTaskbar) {\n        return;\n    }\n\n    auto source = inspectable.try_as<wuxh::DesktopWindowXamlSource>();',
        '    auto source = inspectable.try_as<wuxh::DesktopWindowXamlSource>();')
replace('    wuc::Compositor m_compositor;', '''    bool m_prismMain = false;
    bool m_prismPanel = false;
    bool m_prismPreview = false;
    bool m_companion = false;
    wuc::Compositor m_compositor;''')
replace('    auto createProxy = [&](winrt::hstring const& themeResourceKey)', '''    try {
        auto parent=Media::VisualTreeHelper::GetParent(element);
        auto parentFe=parent ? parent.try_as<FrameworkElement>() : nullptr;
        m_prismMain=parent && winrt::get_class_name(parent)==L"Taskbar.TaskbarBackground";
        m_prismPanel=quickSettings::shellHost && fe && fe.Name()==L"ControlCenterRegion";
        m_companion=parentFe && parentFe.Name()==L"CompanionRoot";
        DependencyObject node=element;
        for(int depth=0;depth<4 && node;++depth){
            auto named=node.try_as<FrameworkElement>();
            if(named && named.Name()==L"HoverFlyoutBackgroundControl"){
                m_prismPreview=true;
                if(Wh_GetIntSetting(L"Advanced.Diagnostics"))Wh_SetIntValue(L"PreviewGlassAttached",1);
                break;
            }
            node=Media::VisualTreeHelper::GetParent(node);
        }
    }catch(...){}
    auto createProxy = [&](winrt::hstring const& themeResourceKey)''')
# Blend and Composite expose the same single UINT32 Mode property.
replace("    D2D1_COMPOSITE_MODE Mode = D2D1_COMPOSITE_MODE_SOURCE_OVER;", """    D2D1_COMPOSITE_MODE Mode = D2D1_COMPOSITE_MODE_SOURCE_OVER;
    std::optional<D2D1_BLEND_MODE> Blend;""")
replace("*id = CLSID_D2D1Composite;", "*id = Blend ? CLSID_D2D1Blend : CLSID_D2D1Composite;")
c1 = engine.index("HRESULT CompositeEffect::GetProperty(")
c2 = engine.index("HRESULT CompositeEffect::GetSource(", c1)
prop = engine[c1:c2]
replace(prop, prop.replace("CreateUInt32((UINT32)Mode)", "CreateUInt32(Blend ? UINT32(*Blend) : UINT32(Mode))"))

# Start's single-pass lens and the shared brush changes needed to drive it.
replace('wuc::CompositionBrush XamlBlurBrush::CreateEffectBrush()',
        part("lens.inc") + part("start/lens.inc") + '\nwuc::CompositionBrush XamlBlurBrush::CreateEffectBrush()')
replace("    // 2. Saturation (optional)", "    winrt::com_ptr<ColorMatrixEffect> satMatrix;")
replace("        auto satMatrix = ", "        satMatrix = ")
replace("    auto factory = m_compositor.CreateEffectFactory(*compositeEffect);", '''#ifdef PRISM_PROBE
    if(prismConfig::host==prismConfig::Host::ShellHost)Wh_SetStringValue(L"QuickBrush",m_prismPanel?L"panel":L"other");
#endif
    if(m_prismMain || m_prismPanel || m_prismPreview){
        const auto lensRole=m_prismPanel?prismMaterial::Role::QuickSettings:m_prismPreview?prismMaterial::Role::Preview:prismMaterial::Role::Dock;
        int amount=prismMaterial::ReadRecipe(lensRole).recipe.refraction;
        if(amount>0){
            if(auto lens=prismLens::create(m_compositor,backdropBrush,topOfStack,*floodEffect,lensRole))return lens;
        }else prismLens::record(L"Active=0 Disabled=1",lensRole);
    }
#ifdef PRISM_PROBE
    if(prismConfig::host==prismConfig::Host::StartMenu){
        Wh_SetIntValue(L"StartBrushSat",satMatrix?1:0);
        Wh_SetIntValue(L"StartBrushBlur",int(m_blurAmount*100));
        Wh_SetIntValue(L"StartBrushCompanion",m_companion?1:0);
    }
#endif
    if(satMatrix && prismConfig::host==prismConfig::Host::StartMenu){
        if(auto glass=startLens::create(m_compositor,backdropBrush,*blurEffect,*satMatrix,*compositeEffect,m_companion))return glass;
    }
    auto factory = m_compositor.CreateEffectFactory(*compositeEffect);''')
replace("        CompositionBrush(ShouldUseFallback() ? CreateFallbackBrush()\n                                             : CreateEffectBrush());", """        try {
#ifdef PRISM_PROBE
            if(prismConfig::host==prismConfig::Host::StartMenu)Wh_SetIntValue(L"StartBrushFallback",ShouldUseFallback()?1:0);
            if(prismConfig::host==prismConfig::Host::ShellHost)Wh_SetIntValue(L"QuickFallback",ShouldUseFallback()?1:0);
#endif
            CompositionBrush(ShouldUseFallback() ? CreateFallbackBrush() : CreateEffectBrush());
        } catch(...) {
            CompositionBrush(CreateFallbackBrush());
        }""")
replace('    EnsureTaskbarSurfaceSubclasses();\n\n    ProcessAllStylesFromSettings();',
        '    if (!quickSettings::shellHost) EnsureTaskbarSurfaceSubclasses();\n\n    ProcessAllStylesFromSettings();')
replace('    BOOL bTextualClassName = ((ULONG_PTR)lpClassName & ~(ULONG_PTR)0xffff) != 0;', '''    if (prismConfig::host == prismConfig::Host::StartMenu) {
        prismStart::onWindowCreated(hWnd, lpClassName);
        return;
    }
    if (prismConfig::host == prismConfig::Host::ShellHost) {
        if (quickSettings::Enabled() && quickSettings::IsPanel(hWnd)) {
            quickSettings::Attach(hWnd, true);
        }
        return;
    }
    if (!prismConfig::dockActive.load(std::memory_order_relaxed)) {
        return;
    }

    BOOL bTextualClassName = ((ULONG_PTR)lpClassName & ~(ULONG_PTR)0xffff) != 0;''')
replace('            if (_wcsicmp(szClassName, L"XamlExplorerHostIslandWindow") == 0 ||',
        '''            if (quickSettings::shellHost) {
                if (quickSettings::IsPanel(hWnd)) param.hWnds->push_back(hWnd);
                return TRUE;
            }

            if (_wcsicmp(szClassName, L"XamlExplorerHostIslandWindow") == 0 ||''')

if capture:
    replace('const bool inside=enabled && inHost;', 'const bool inside=enabled && inHost && snapshot::d.shot>1;')
    replace("namespace prism {\nusing F=FrameworkElement;",
            "#include <winrt/Windows.UI.Xaml.Media.Imaging.h>\nnamespace prism {\nusing F=FrameworkElement;")
    replace('void tick(HWND h) noexcept {', part('checks/snapshot.inc') + part('checks/desktop.inc') + '\nvoid tick(HWND h) noexcept {')
    replace('bool desktopPending=updateDesktop(h,screen,pt,inHost,frameTime);',
            'bool desktopPending=!snapshot::d.desktop && updateDesktop(h,screen,pt,inHost,frameTime);')
    replace('        if(debug && sample.phase){', '        if(report)desktopTest::check();\n        if(debug && sample.phase){')
    replace('        bool report=debug', '        if(debug && now>=ready) snapshot::process(now);\n        bool report=debug')
    replace('void stop() noexcept {', 'namespace snapshot {void reset() noexcept;}\nvoid stop() noexcept {\n    snapshot::reset();')

# Start only contributes the three pinned pieces: GetCoreWnd plus the two
# namespace slices, with its probe compiled only into diagnostic builds.
engine += lines8(21771, 21803) + "\n"
if test:
    engine += part("start/probe.inc")
engine += part("start/start.inc") + part("mod.inc")

code = (metadata + unified_settings.metadata() +
        ("#define PRISM_PROBE\n" if test else "") +
        "#include <windows.h>\n#include <shcore.h>\n" + engine)
if not test:
    code = re.sub(r'^#ifdef PRISM_PROBE\n.*?^#endif\n',
                  lambda m: m[0].split('#else\n')[-1].split('#endif')[0] if '#else\n' in m[0] else '',
                  code, flags=re.S | re.M)
    assert 'PRISM_PROBE' not in code and 'probe::' not in code and 'apply(w,opening);' in code
assert '@version         ' + version in code
out = here / 'prism-dock.wh.cpp'
out.write_bytes(code.encode("utf-8"))
if '--source' in sys.argv:
    sys.exit()

compiler = wh / 'Compiler'
target = here / 'prism-dock.dll'
tmp = here / 'prism-dock.build.dll'
args = [
    str(compiler / 'bin/clang++.exe'), '-std=c++23', '-O2', '-shared', '-DUNICODE',
    '-D_UNICODE', '-DWINVER=0x0A00', '-D_WIN32_WINNT=0x0A00', '-D_WIN32_IE=0x0A00',
    '-DNTDDI_VERSION=0x0A000008', '-D__USE_MINGW_ANSI_STDIO=0', '-DWH_MOD',
    '-DWH_MOD_ID=L"local@prism-dock"', f'-DWH_MOD_VERSION=L"{version}"',
    str(wh / 'Engine/1.7.3/64/windhawk.lib'), '-x', 'c++', str(out), '-include',
    'windhawk_api.h', '-target', 'x86_64-w64-mingw32', '-Wl,--export-all-symbols',
    '-o', str(tmp), *re.search(r'@compilerOptions\s+(.+)', code).group(1).split(),
]
t = time.monotonic()
proc = subprocess.run(args, cwd=compiler, capture_output=True)
(here / 'build.log').write_bytes(proc.stdout + proc.stderr)
if proc.returncode:
    print(proc.stderr.decode(errors="replace")[:4200].encode("ascii", "replace").decode())
    sys.exit(1)
tmp.replace(target)
manifest = {
    'version': version,
    'test': test,
    'capture': capture,
    'prism-dock.wh.cpp': digest(out),
    'prism-dock.dll': digest(target),
}
(here / 'build.json').write_text(json.dumps(manifest, indent=2))
print('Built in', round(time.monotonic() - t, 1), 's', manifest)
