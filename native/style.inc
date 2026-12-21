using namespace prism;
    peak=std::clamp(Wh_GetIntSetting(L"Motion.Magnify"),100,150);
    radius=std::clamp(Wh_GetIntSetting(L"Motion.Radius"),40,220);
    debug=Wh_GetIntSetting(L"Advanced.Diagnostics")!=0;
    BOOL animations=TRUE;
    SystemParametersInfoW(SPI_GETCLIENTAREAANIMATION,0,&animations,0);
    enabled=animations!=FALSE && Wh_GetIntSetting(L"Motion.Animation")!=0;
    plates=Wh_GetIntSetting(L"Layout.AppBackground")!=0;
    // All raw optical values go through the generated Material policy. With
    // the default custom recipe the numbers are exactly the 0.5.x clamps.
    const auto current=prismMaterial::ReadRecipe(
        quickSettings::shellHost?prismMaterial::Role::QuickSettings:prismMaterial::Role::Dock);
    prismMaterial::Report(current.recipe.role,current);
    const auto& recipe=current.recipe;
    auto corner=std::to_wstring(recipe.corner);
    auto glass=L"Glass=<WindhawkBlur BlurAmount=\""+std::to_wstring(recipe.blur)+
        L"\" TintColor=\"#18334B\" TintOpacity=\""+
        std::to_wstring(prismMaterial::TintPercent(recipe)/100.)+
        L"\" TintSaturation=\"1.35\" FallbackColor=\"#FF34495D\" />";
    auto r=L"Round="+corner;
    auto explicitSize=L"RoundJoin="+corner+L",0,0,"+corner;
    auto endSize=L"RoundEnd=0,"+corner+L","+corner+L",0";
    // Custom maps these gradients back to the exact 0.5.x literals. Only a
    // non-custom opt-in finish uses sheen / bevel / scrim to tune them.
    const std::wstring edge=prismMaterial::DockEdge(recipe);
    const std::wstring highlightStroke=prismMaterial::HighlightStroke(recipe);
    const std::wstring highlightFill=prismMaterial::HighlightFill(recipe);

    Theme rules = quickSettings::shellHost ? Theme{{
        {L"ControlCenter.ControlCenterPage", {L"RequestedTheme=Dark"}},
        {L"ControlCenter.ControlCenterPage > Grid#RootGrid > Grid#RootContent > Grid#ControlCenterRegion", {
            L"Background:=$Glass", L"CornerRadius=$Round",
            L"BorderThickness=1", L"BorderBrush:=$Edge"}},
        {L"ControlCenter.ControlCenterView > Grid#RootGrid > Grid#L1Grid > Border", {
            L"Background=Transparent"}},
        {L"ContentPresenter#PageContent, ContentPresenter#PageContent > Grid > Border", {
            L"Background=Transparent"}}
    }, {r.c_str(), glass.c_str(), edge.c_str()}} : Theme{{
    // Two layouts ship on 26H2. A tray hosted in the repeater moves with the
    // same offset as the buttons. A sibling tray uses adjoining grid columns.
        {L"Taskbar.TaskbarFrame > Grid#RootGrid@DockingStates",{
            L"Tag=horizontal",L"Tag@DockedLeft=vertical",L"Tag@DockedRight=vertical",L"Tag=>pdAxis"}},
        {L":root > ScrollViewer > ScrollContentPresenter > Border",{L"ActualWidth=>pdWidth"}},
        {L"Taskbar.TaskbarExtensionElement > ContentPresenter > SystemTray.SystemTrayFrame",{
            L"ActualWidth=>pdTray"}},
        {L":root > ScrollViewer > ScrollContentPresenter > Border > Grid",{
            LR"(ColumnDefinitions:={{$Inline?skip():`<ColumnDefinitionCollection><ColumnDefinition Width="*"/><ColumnDefinition Width="Auto"/><ColumnDefinition Width="Auto"/><ColumnDefinition Width="*"/></ColumnDefinitionCollection>`}})"}},
        {L"Taskbar.TaskbarFrame",{
            L"Width={{pdAxis==`vertical`?skip():`Auto`}}",
            L"Grid.Column={{$Inline?skip():1}}",
            L"HorizontalAlignment={{$Inline?`Left`:`Right`}}",
            L"MinWidth={{$Inline?$Offset+pdItems+7:skip()}}",
            L"MaxWidth={{pdWidth>0?pdWidth:skip()}}"}},
        {L"Taskbar.TaskbarFrame > Grid#RootGrid",{
            L"Padding={{$Inline?0:`9,0,0,0`}}"}},
        {L"Taskbar.TaskbarFrame > Grid#RootGrid > Microsoft.UI.Xaml.Controls.ItemsRepeater#TaskbarFrameRepeater",{
            L"HorizontalAlignment={{$Inline?`Left`:skip()}}",
            L"MaxWidth={{$Inline?max(10,pdWidth-7):skip()}}",L"ActualWidth=>pdItems"}},
        {L"Microsoft.UI.Xaml.Controls.ItemsRepeater#TaskbarFrameRepeater > Taskbar.ExperienceToggleButton, Microsoft.UI.Xaml.Controls.ItemsRepeater#TaskbarFrameRepeater > Taskbar.TaskListButton, Microsoft.UI.Xaml.Controls.ItemsRepeater#TaskbarFrameRepeater > Taskbar.AugmentedEntryPointButton, Microsoft.UI.Xaml.Controls.ItemsRepeater#TaskbarFrameRepeater > Taskbar.TaskbarExtensionElement, Microsoft.UI.Xaml.Controls.ItemsRepeater#TaskbarFrameRepeater > Taskbar.OverflowToggleButton",{
            L"Margin={{$Inline?$Offset+7:skip()}},0,{{$Inline?-($Offset+7):skip()}},0"}},
        {L"Taskbar.TaskbarFrame > Grid#RootGrid > Taskbar.TaskbarBackground",{
            L"Margin={{$Inline?$Offset:-9}},2,0,2"}},
        {L"Taskbar.TaskbarFrame > Grid#RootGrid > Taskbar.TaskbarBackground > Grid",{
            L"Background:=$Glass", L"BorderBrush:=$Edge",
            L"BorderThickness={{$Inline?1:`1,1,0,1`}}",
            L"CornerRadius={{$Inline?$Round:`$RoundJoin`}}"}},
        {L"Taskbar.TaskbarFrame > Grid#RootGrid > Taskbar.TaskbarBackground > Grid > Rectangle#BackgroundFill",{
            L"RadiusX=$Round", L"RadiusY=$Round",
            L"StrokeThickness=1.2",
            highlightStroke.c_str(),
            highlightFill.c_str()}},
        // Window thumbnail previews are their own TaskbarBackground flyout, not
        // taskbar buttons. Drive only that named background with the same
        // Prism glass recipe; never touch BackgroundElement or thumbnail items.
        {L"Taskbar.TaskbarBackground#HoverFlyoutBackgroundControl > Grid > Rectangle#BackgroundFill",{
            L"Fill:=$Glass", L"RadiusX=$Round", L"RadiusY=$Round",
            L"StrokeThickness=1.2", L"Stroke:=$Edge"}},
        {L"Taskbar.TaskbarFrame > Grid#RootGrid > Taskbar.TaskbarBackground > Grid > Rectangle#BackgroundStroke",{
            L"Visibility=Collapsed"}},
        {L"SystemTray.SystemTrayFrame",{
            L"Grid.Column={{$Inline?skip():2}}",L"Width=Auto",L"HorizontalAlignment=Left"}},
        {L"StackPanel#SystemTrayFrameGrid, Grid#SystemTrayFrameGrid",{
            L"Background:={{$Inline?skip():`$Glass`}}",
            L"CornerRadius={{$Inline?skip():`$RoundEnd`}}",
            L"BorderThickness={{$Inline?0:`0,1,1,0`}}",
            L"BorderBrush:={{$Inline?skip():`$Edge`}}",
            L"Margin={{$Inline?0:`0,2,0,2`}}", L"Padding=1,0,0,0"}},
        // Let the real desktop button occupy the full glass end cap.
        {L"SystemTray.Stack#ShowDesktopStack",{
            L"Visibility=Visible",L"MinWidth=32",L"Width=32"}},
        {L"SystemTray.Stack#ShowDesktopStack > * > SystemTray.IconView, SystemTray.Stack#ShowDesktopStack > * > Grid#ContainerGrid",{
            L"MinWidth=32",L"Width=32",L"Background=Transparent"}},
        // A feathered reflection under the separator. Only the outer edge
        // follows the Dock curve, the inward-facing edge is transparent.
        {L"SystemTray.Stack#ShowDesktopStack > * > SystemTray.IconView#SystemTrayIcon > Grid#ContainerGrid > Grid#ContentGrid",{
            L"Margin=0,2,0,2",L"CornerRadius=$RoundEnd",L"Grid.Column=0",L"Grid.ColumnSpan=3",L"Grid.Row=0",L"Grid.RowSpan=3",
            LR"(Background:=<LinearGradientBrush Opacity="0" StartPoint="0,0" EndPoint="1,0"><GradientStop Color="#00E1F3FF" Offset="0"/><GradientStop Color="#0AE6F6FF" Offset=".24"/><GradientStop Color="#23EDFAFF" Offset=".42"/><GradientStop Color="#4DF8FDFF" Offset=".55"/><GradientStop Color="#70F4FBFF" Offset=".82"/><GradientStop Color="#9AFFFFFF" Offset="1"/></LinearGradientBrush>)"}},
        {L"SystemTray.IconView#SystemTrayIcon > Grid#ContainerGrid > Rectangle#ShowDesktopPipe",{
            L"Visibility=Visible",L"Opacity=1",L"IsHitTestVisible=False",
            L"HorizontalAlignment=Center",L"VerticalAlignment=Center",
            L"Grid.Column=0",L"Grid.ColumnSpan=3",L"Grid.Row=0",L"Grid.RowSpan=3",
            L"Width=1.5",L"Height=24",L"RadiusX=.75",L"RadiusY=.75",L"StrokeThickness=0",
            LR"(Fill:=<LinearGradientBrush StartPoint="0,0" EndPoint="0,1"><GradientStop Color="#73FFFFFF" Offset="0"/><GradientStop Color="#DCFFFFFF" Offset=".15"/><GradientStop Color="#DCFFFFFF" Offset=".85"/><GradientStop Color="#73FFFFFF" Offset="1"/></LinearGradientBrush>)"}},
        // Preserve the shell's hit area, size just the hover layer. Padding on
        // ChevronIconView also feeds BackgroundBorder.Margin via TemplateBinding.
        {L"SystemTray.ChevronIconView", {L"MinWidth=35",L"Padding=0"}},
        {L"SystemTray.ChevronIconView > Grid#ContainerGrid > Border#BackgroundBorder",{
            L"Margin=0",L"Width=30",L"Height=32",L"HorizontalAlignment=Center",
            L"VerticalAlignment=Center",L"CornerRadius=8"}},
        {L"SystemTray.ChevronIconView > Grid#ContainerGrid",{
            L"BorderThickness=1,0,0,0",L"BorderBrush:=$Divider",L"Padding=2,0,0,0"}},
        {L"SystemTray.NotifyIconView > Grid#ContainerGrid > Border#BackgroundBorder, SystemTray.IconView > Grid#ContainerGrid > Border#BackgroundBorder, SystemTray.OmniButton > Grid > Border#BackgroundBorder",{
            L"Height=32",L"VerticalAlignment=Center",L"CornerRadius=8"}},
        {L"Taskbar.ExperienceToggleButton#LaunchListButton[AutomationProperties.AutomationId=StartButton] > Taskbar.TaskListButtonPanel#ExperienceToggleButtonRootPanel",{
            L"BorderThickness=0,0,1,0",L"BorderBrush:=$Divider"}},
        {L"Grid#IconPanel > Border#BackgroundElement, Taskbar.TaskListLabeledButtonPanel > Border#BackgroundElement, Taskbar.TaskListButtonPanel > Grid > Border#BackgroundElement, Taskbar.TaskListButtonPanel > Border#BackgroundElement, Taskbar.AugmentedEntryPointButton > * > Border#BackgroundElement, SearchUx.SearchUI.SearchButtonRootGrid > * > Border#BackgroundElement, SearchUx.SearchUI.SearchButtonRootGrid > Border#BackgroundElement",{
            L"Height=36",L"VerticalAlignment=Center",L"CornerRadius=9",L"Margin=1,0,1,0"}},
        {L"Border#OverflowFlyoutBackgroundBorder",{
            L"CornerRadius=12",L"Background:=$Glass",L"BorderThickness=1",L"BorderBrush:=$Edge"}},
        {L"TextBlock#TimeInnerTextBlock",{
            L"FontSize=12",L"FontWeight=SemiBold",L"VerticalAlignment=Center"}}
    },{
        r.c_str(),explicitSize.c_str(),endSize.c_str(),glass.c_str(),
        edge.c_str(),
        LR"(Divider=<LinearGradientBrush StartPoint="0,0" EndPoint="0,1"><GradientStop Color="#00FFFFFF" Offset=".15"/><GradientStop Color="#77FFFFFF" Offset=".32"/><GradientStop Color="#77FFFFFF" Offset=".68"/><GradientStop Color="#00FFFFFF" Offset=".85"/></LinearGradientBrush>)",
        L"Inline=(pdTray==``?0:pdAxis!=`vertical`)",
        L"Offset=max((pdWidth-pdItems-7)/2,0)"
    }};
    if (!quickSettings::shellHost) {
    // Keep the native SearchIconButton and its flyouts. Only replace its
    // blank animated visual in icon-only mode. Do not touch a search box.
    rules.targetStyles.push_back({L"Taskbar.TaskListButtonPanel#ExperienceToggleButtonRootPanel@CommonStates > Grid > Border#BackgroundElement, SearchUx.SearchUI.SearchIconButton > SearchUx.SearchUI.SearchButtonRootGrid@CommonStates > Grid > Border#BackgroundElement",{
        L"Background=Transparent",L"BorderBrush=Transparent",
        L"Background@InactivePointerOver=#3DFFFFFF",L"Background@ActivePointerOver=#3DFFFFFF",
        L"Background@InactivePointerOver_SearchIcon=#3DFFFFFF",L"Background@ActivePointerOver_SearchIcon=#3DFFFFFF",
        L"Background@InactivePressed=#560F395C",L"Background@ActivePressed=#560F395C",
        L"Background@InactivePressed_SearchIcon=#560F395C",L"Background@ActivePressed_SearchIcon=#560F395C"}});
    rules.targetStyles.push_back({L"SearchUx.SearchUI.SearchIconButton > SearchUx.SearchUI.SearchButtonRootGrid > Grid > Microsoft.UI.Xaml.Controls.AnimatedVisualPlayer#Icon",{L"Opacity=0"}});
    rules.targetStyles.push_back({L"SearchUx.SearchUI.SearchIconButton > SearchUx.SearchUI.SearchButtonRootGrid > Grid > Border#BackgroundElement",{
        LR"(Child:=<FontIcon FontFamily="Segoe Fluent Icons" Glyph="&#xE721;" FontSize="20" HorizontalAlignment="Center" VerticalAlignment="Center" IsHitTestVisible="False" Foreground="{ThemeResource SystemControlForegroundBaseHighBrush}" />)"}});
    if(!plates)
        rules.targetStyles.push_back({L"Taskbar.TaskListButton > Grid#IconPanel > Border#BackgroundElement, Taskbar.TaskListButton > Taskbar.TaskListLabeledButtonPanel > Border#BackgroundElement",{L"Opacity=0"}});
    if(Wh_GetIntSetting(L"Layout.SingleLine"))
        rules.targetStyles.push_back({L"TextBlock#DateInnerTextBlock",{L"Visibility=Collapsed"}});
    if(Wh_GetIntSetting(L"Layout.GridIcon")){
        // Center both siblings in the same space after the divider. A drop
        // can change the presenter's insets independently of the hover border.
        // Leave InsertionMarkerContainer and the native hit area alone.
        rules.targetStyles.push_back({L"SystemTray.ChevronIconView > Grid#ContainerGrid > Border#BackgroundBorder, SystemTray.ChevronIconView > Grid#ContainerGrid > ContentPresenter#ContentPresenter",{
            L"Grid.Column=0",L"Grid.ColumnSpan=3",L"Margin=0",L"HorizontalAlignment=Center"}});
        rules.targetStyles.push_back({L"SystemTray.ChevronIconView > Grid#ContainerGrid > ContentPresenter#ContentPresenter",{
            L"Padding=0",L"HorizontalContentAlignment=Center"}});
        rules.targetStyles.push_back({L"SystemTray.ChevronIconView > Grid#ContainerGrid > ContentPresenter#ContentPresenter > Grid#ContentGrid",{
            L"Margin=0",L"Padding=0",L"HorizontalAlignment=Center"}});
        rules.targetStyles.push_back({L"SystemTray.ChevronIconView > * > TextBlock#InnerTextBlock[Text=\uE971], SystemTray.ChevronIconView > * > TextBlock#InnerTextBlock[Text=\uE972]",{
            L"FontFamily=Segoe Fluent Icons",L"FontSize=14",L"Text=\uED14",
            L"TextAlignment=Center",L"HorizontalAlignment=Center",L"VerticalAlignment=Center",
            L"Margin=0",L"Padding=0"}});
    }
    }
    HIGHCONTRASTW contrast{sizeof(contrast)};
    const bool highContrast = quickSettings::shellHost &&
        SystemParametersInfoW(SPI_GETHIGHCONTRAST, sizeof(contrast), &contrast, 0) &&
        (contrast.dwFlags & HCF_HIGHCONTRASTON);
    const Theme* theme = Wh_GetIntSetting(L"MeasureOnly") || highContrast ? nullptr : &rules;
