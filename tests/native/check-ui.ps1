param([string]$Executable = "$PSScriptRoot\..\..\build\native-smoke\Release\AUST_WIFI.exe", [switch]$DropDownOnly)
$ErrorActionPreference = 'Stop'
Add-Type -AssemblyName UIAutomationClient
Add-Type -AssemblyName UIAutomationTypes
Add-Type -AssemblyName System.Drawing
Add-Type -AssemblyName System.Windows.Forms
Add-Type @'
using System;
using System.Runtime.InteropServices;
public static class NativeUiTest {
  [StructLayout(LayoutKind.Sequential)] public struct RECT { public int Left, Top, Right, Bottom; }
  [DllImport("user32.dll")] public static extern bool GetWindowRect(IntPtr hwnd, out RECT rect);
  [DllImport("user32.dll")] public static extern bool SetWindowPos(IntPtr hwnd, IntPtr after, int x, int y, int w, int h, uint flags);
  [DllImport("user32.dll")] public static extern bool PostMessage(IntPtr hwnd, uint msg, IntPtr wparam, IntPtr lparam);
  [DllImport("user32.dll")] public static extern bool SetForegroundWindow(IntPtr hwnd);
  [DllImport("user32.dll")] public static extern bool SetCursorPos(int x, int y);
  [DllImport("user32.dll")] public static extern uint GetDpiForWindow(IntPtr hwnd);
  [DllImport("user32.dll")] public static extern void mouse_event(uint flags, uint x, uint y, uint data, UIntPtr extraInfo);
}
'@
$exe = (Resolve-Path $Executable).Path
$binary = [Text.Encoding]::Unicode.GetString([IO.File]::ReadAllBytes($exe))
if (!$binary.Contains('NativeSmokeTest')) { throw 'UI automation requires a separate -EnableSmokeTests build. Refusing to launch a production profile.' }
$output = [IO.Path]::GetFullPath("$PSScriptRoot\..\..\build\native-ui")
New-Item -ItemType Directory -Force -Path $output | Out-Null
$p = Start-Process -FilePath $exe -ArgumentList '--show --smoke-test' -PassThru
try {
    $window = $null
    for ($i=0; $i -lt 30; $i++) {
        Start-Sleep -Milliseconds 500
        if ($p.HasExited) { throw "Native app exited: $($p.ExitCode)" }
        $condition = [System.Windows.Automation.PropertyCondition]::new([System.Windows.Automation.AutomationElement]::ProcessIdProperty, $p.Id)
        $window = [System.Windows.Automation.AutomationElement]::RootElement.FindFirst([System.Windows.Automation.TreeScope]::Children, $condition)
        if ($window -and $window.Current.Name -eq 'AUST WiFi') { break }
    }
    if (!$window -or $window.Current.Name -ne 'AUST WiFi') { throw 'Native main window was not found.' }
    $hwnd = [IntPtr]$window.Current.NativeWindowHandle
    function Find-Id([string]$id) {
        $c = [System.Windows.Automation.PropertyCondition]::new([System.Windows.Automation.AutomationElement]::AutomationIdProperty, $id)
        return $window.FindFirst([System.Windows.Automation.TreeScope]::Descendants, $c)
    }
    function Request-Page([string]$name) {
        $nameCondition = [System.Windows.Automation.PropertyCondition]::new([System.Windows.Automation.AutomationElement]::NameProperty, $name)
        $typeCondition = [System.Windows.Automation.PropertyCondition]::new([System.Windows.Automation.AutomationElement]::ControlTypeProperty, [System.Windows.Automation.ControlType]::ListItem)
        $item = $window.FindFirst([System.Windows.Automation.TreeScope]::Descendants, [System.Windows.Automation.AndCondition]::new($nameCondition,$typeCondition))
        if (!$item) {
            $toggle = Find-Id 'TogglePaneButton'
            if ($toggle) { $toggle.GetCurrentPattern([System.Windows.Automation.InvokePattern]::Pattern).Invoke(); Start-Sleep -Milliseconds 300 }
            $item = $window.FindFirst([System.Windows.Automation.TreeScope]::Descendants, [System.Windows.Automation.AndCondition]::new($nameCondition,$typeCondition))
        }
        if (!$item) { throw "Missing navigation item: $name" }
        $pattern = $null
        if ($item.TryGetCurrentPattern([System.Windows.Automation.SelectionItemPattern]::Pattern,[ref]$pattern)) { $pattern.Select() }
        elseif ($item.TryGetCurrentPattern([System.Windows.Automation.InvokePattern]::Pattern,[ref]$pattern)) { $pattern.Invoke() }
        else { throw "Navigation item cannot be activated: $name" }
        Start-Sleep -Milliseconds 400
    }
    function Select-Page([string]$name) {
        Request-Page $name
        if ((Find-Id 'PageTitle').Current.Name -ne $name) { throw "Wrong page title: $name" }
        Write-Output "PASS page: $name"
    }
    function Invoke-Id([string]$id) {
        $element=Find-Id $id
        if(!$element) {throw "Missing control: $id"}
        $element.GetCurrentPattern([System.Windows.Automation.InvokePattern]::Pattern).Invoke()
        Start-Sleep -Milliseconds 300
    }
    function Set-Text([string]$id,[string]$value) {
        (Find-Id $id).GetCurrentPattern([System.Windows.Automation.ValuePattern]::Pattern).SetValue($value)
        Start-Sleep -Milliseconds 100
    }
    function Invoke-DialogAction([string]$name) {
        $byName=[System.Windows.Automation.PropertyCondition]::new([System.Windows.Automation.AutomationElement]::NameProperty,$name)
        $byPid=[System.Windows.Automation.PropertyCondition]::new([System.Windows.Automation.AutomationElement]::ProcessIdProperty,$p.Id)
        $condition=[System.Windows.Automation.AndCondition]::new($byName,$byPid)
        $action=[System.Windows.Automation.AutomationElement]::RootElement.FindAll([System.Windows.Automation.TreeScope]::Descendants,$condition) |
            Where-Object {$_.Current.ControlType -eq [System.Windows.Automation.ControlType]::Button -and !$_.Current.IsOffscreen -and $_.Current.IsEnabled} | Select-Object -First 1
        if(!$action) {Screenshot 'dialog-error'; throw "Missing dialog action: $name"}
        $action.GetCurrentPattern([System.Windows.Automation.InvokePattern]::Pattern).Invoke()
        Start-Sleep -Milliseconds 400
    }
    function Test-Drafts {
        Select-Page '账号'
        Set-Text 'StudentUser' "synthetic-$($p.Id)"
        Set-Text 'StudentPassword' ''
        if(!(Find-Id 'SaveAccountsButton').Current.IsEnabled) {throw 'Draft is not marked as unsaved.'}
        Invoke-Id 'SaveAccountsButton'
        if(!(Find-Id 'StudentError') -or (Find-Id 'StudentError').Current.IsOffscreen) {throw 'Missing field-level validation.'}
        if([System.Windows.Automation.AutomationElement]::FocusedElement.Current.AutomationId -ne 'StudentPassword') {throw 'Validation did not focus the missing password.'}
        Set-Text 'StudentUser' 'synthetic-student'
        Set-Text 'StudentPassword' 'synthetic-test-only'
        [NativeUiTest]::SetForegroundWindow($hwnd) | Out-Null
        (Find-Id 'StudentPassword').SetFocus()
        [System.Windows.Forms.SendKeys]::SendWait('^s')
        Start-Sleep -Milliseconds 400
        if((Find-Id 'SaveAccountsButton').Current.IsEnabled -or (Find-Id 'DraftStatus').Current.Name -ne '账号已保存') {throw 'Ctrl+S did not save the account.'}
        Write-Output 'PASS inline validation, focus and keyboard save'
        Set-Text 'StudentUser' 'unsaved-draft'
        Request-Page '首页'
        [NativeUiTest]::SetForegroundWindow($hwnd) | Out-Null
        [System.Windows.Forms.SendKeys]::SendWait('{ESC}')
        Start-Sleep -Milliseconds 400
        if((Find-Id 'PageTitle').Current.Name -ne '账号') {throw 'Escape discarded the draft.'}
        Request-Page '首页'
        Invoke-DialogAction '继续编辑'
        if((Find-Id 'PageTitle').Current.Name -ne '账号') {throw 'Continue editing unexpectedly navigated.'}
        if((Find-Id 'StudentUser').GetCurrentPattern([System.Windows.Automation.ValuePattern]::Pattern).Current.Value -ne 'unsaved-draft') {throw 'Unsaved draft was lost.'}
        Request-Page '首页'
        Invoke-DialogAction '放弃修改'
        if((Find-Id 'PageTitle').Current.Name -ne '首页') {throw 'Discard did not navigate.'}
        Select-Page '账号'
        if((Find-Id 'StudentUser').GetCurrentPattern([System.Windows.Automation.ValuePattern]::Pattern).Current.Value -ne 'synthetic-student') {throw 'Discard changed the saved account.'}
        Set-Text 'StudentUser' 'close-draft'
        [NativeUiTest]::PostMessage($hwnd,0x0010,[IntPtr]::Zero,[IntPtr]::Zero) | Out-Null
        Start-Sleep -Milliseconds 400
        Invoke-DialogAction '继续编辑'
        if($p.HasExited) {throw 'Closing lost the draft.'}
        Invoke-Id 'RevertAccountsButton'
        Set-Text 'StudentUser' ''
        Set-Text 'StudentPassword' ''
        Invoke-Id 'SaveAccountsButton'
        Write-Output 'PASS continue editing, discard and close protection'
        Select-Page '首页'
        if(!(Find-Id 'ConfigureButton') -or (Find-Id 'ConfigureButton').Current.IsOffscreen) {throw 'Missing configure-account action.'}
        Invoke-Id 'ConfigureButton'
        if((Find-Id 'PageTitle').Current.Name -ne '账号') {throw 'Configure action did not navigate.'}
        Select-Page '关于与更新'
        if(!(Find-Id 'CheckUpdateButton').Current.IsEnabled) {Start-Sleep -Seconds 2}
        Invoke-Id 'CheckUpdateButton'
        Invoke-Id 'CancelUpdateButton'
        Start-Sleep -Milliseconds 400
        if((Find-Id 'UpdateText').Current.Name -notmatch '已取消检查更新') {throw 'User cancellation was reported as a failure.'}
        Write-Output 'PASS empty-state action and update cancellation feedback'
    }
    function Assert-NavigationLayout {
        $title = Find-Id 'PageTitle'
        $typeCondition = [System.Windows.Automation.PropertyCondition]::new([System.Windows.Automation.AutomationElement]::ControlTypeProperty, [System.Windows.Automation.ControlType]::ListItem)
        $items = $window.FindAll([System.Windows.Automation.TreeScope]::Descendants, $typeCondition)
        foreach ($item in $items) {
            if($item.Current.Name -notin @('首页','账号','设置','关于与更新')) { continue }
            if ($item.Current.IsOffscreen) { continue }
            $rect = $item.Current.BoundingRectangle
            if ($rect.Right -gt $title.Current.BoundingRectangle.Left + 1) {
                throw "Navigation overlaps the page title: pane right=$($rect.Right), title left=$($title.Current.BoundingRectangle.Left)"
            }
        }
        Write-Output 'PASS navigation and content do not overlap after selection'
    }
    function Assert-StatusBounds {
        $status=Find-Id 'NetworkStatus'
        $bounds=$status.Current.BoundingRectangle
        $condition=[System.Windows.Automation.PropertyCondition]::new([System.Windows.Automation.AutomationElement]::ControlTypeProperty,[System.Windows.Automation.ControlType]::Text)
        $text=$status.FindAll([System.Windows.Automation.TreeScope]::Descendants,$condition) | Where-Object {!$_.Current.IsOffscreen}
        if(@($text).Count -lt 2) {throw 'Status title or message is missing.'}
        foreach($element in $text) {
            $rect=$element.Current.BoundingRectangle
            if($rect.Bottom -gt $bounds.Bottom-4 -or $rect.Top -lt $bounds.Top+4) {throw 'Status text is clipped or lacks vertical padding.'}
        }
        Write-Output 'PASS status title and message fit inside the native InfoBar'
    }
    function Screenshot([string]$name) {
        [NativeUiTest]::SetForegroundWindow($hwnd) | Out-Null
        [NativeUiTest]::SetCursorPos(10,10) | Out-Null
        Start-Sleep -Milliseconds 800
        $rect = [NativeUiTest+RECT]::new()
        [NativeUiTest]::GetWindowRect($hwnd,[ref]$rect) | Out-Null
        $bitmap = [Drawing.Bitmap]::new($rect.Right-$rect.Left,$rect.Bottom-$rect.Top)
        $graphics = [Drawing.Graphics]::FromImage($bitmap)
        try {
            $graphics.CopyFromScreen($rect.Left,$rect.Top,0,0,$bitmap.Size)
            $bitmap.Save("$output\$name.png",[Drawing.Imaging.ImageFormat]::Png)
        } finally { $graphics.Dispose(); $bitmap.Dispose() }
    }
    function Open-Navigation {
        $toggle = Find-Id 'TogglePaneButton'
        $toggle.GetCurrentPattern([System.Windows.Automation.InvokePattern]::Pattern).Invoke()
        Start-Sleep -Milliseconds 400
    }
    function Set-Theme([string]$label) {
        Select-Page '设置'
        $theme = Find-Id 'ThemePicker'
        $theme.GetCurrentPattern([System.Windows.Automation.ExpandCollapsePattern]::Pattern).Expand()
        Start-Sleep -Milliseconds 300
        $nameCondition = [System.Windows.Automation.PropertyCondition]::new([System.Windows.Automation.AutomationElement]::NameProperty,$label)
        $typeCondition = [System.Windows.Automation.PropertyCondition]::new([System.Windows.Automation.AutomationElement]::ControlTypeProperty,[System.Windows.Automation.ControlType]::ListItem)
        $processCondition = [System.Windows.Automation.PropertyCondition]::new([System.Windows.Automation.AutomationElement]::ProcessIdProperty,$p.Id)
        $optionCondition = [System.Windows.Automation.AndCondition]::new($nameCondition,$typeCondition)
        $option = [System.Windows.Automation.AutomationElement]::RootElement.FindFirst([System.Windows.Automation.TreeScope]::Descendants,[System.Windows.Automation.AndCondition]::new($optionCondition,$processCondition))
        if (!$option) { throw "Theme option is missing: $label" }
        $option.GetCurrentPattern([System.Windows.Automation.SelectionItemPattern]::Pattern).Select()
        Start-Sleep -Milliseconds 400
    }
    function Assert-DropDown([string]$page, [string]$id, [string[]]$options, [string]$screenshot, [string]$expectedTheme) {
        Select-Page $page
        $combo = Find-Id $id
        $combo.GetCurrentPattern([System.Windows.Automation.ExpandCollapsePattern]::Pattern).Expand()
        Start-Sleep -Milliseconds 300
        Screenshot $screenshot
        $typeCondition = [System.Windows.Automation.PropertyCondition]::new([System.Windows.Automation.AutomationElement]::ControlTypeProperty,[System.Windows.Automation.ControlType]::ListItem)
        $processCondition = [System.Windows.Automation.PropertyCondition]::new([System.Windows.Automation.AutomationElement]::ProcessIdProperty,$p.Id)
        $items = [System.Windows.Automation.AutomationElement]::RootElement.FindAll([System.Windows.Automation.TreeScope]::Descendants,[System.Windows.Automation.AndCondition]::new($typeCondition,$processCondition)) |
            Where-Object { !$_.Current.IsOffscreen -and $_.Current.Name -in $options -and $_.Current.BoundingRectangle.Width -gt 0 }
        $visibleNames = @($items | ForEach-Object { $_.Current.Name } | Sort-Object -Unique)
        if (@($visibleNames).Count -ne $options.Count) { throw "Dropdown $id is missing visible options: $($visibleNames -join ', ')." }
        $windowRect = [NativeUiTest+RECT]::new()
        [NativeUiTest]::GetWindowRect($hwnd,[ref]$windowRect) | Out-Null
        $scale = [NativeUiTest]::GetDpiForWindow($hwnd)/96.0
        $bitmap = [Drawing.Bitmap]::new("$output\$screenshot.png")
        if($expectedTheme -eq '跟随系统') {
            $surface=$bitmap.GetPixel($bitmap.Width-48,[int](80*$scale))
            $expectedTheme=if($surface.GetBrightness() -lt 0.45) {'深色'} else {'浅色'}
        }
        function Luminance([Drawing.Color]$color) {
            $channels=@($color.R,$color.G,$color.B) | ForEach-Object { $v=$_/255.0; if($v -le 0.04045) {$v/12.92} else {[Math]::Pow(($v+0.055)/1.055,2.4)} }
            return 0.2126*$channels[0]+0.7152*$channels[1]+0.0722*$channels[2]
        }
        try {
            $different = 0
            foreach ($item in $items) {
                $row = $item.Current.BoundingRectangle
                $left = [int]($row.Left-$windowRect.Left+9*$scale)
                $right = [int]($row.Right-$windowRect.Left-40*$scale)
                $background=$bitmap.GetPixel($right,[int](($row.Top+$row.Bottom)/2-$windowRect.Top))
                if(($expectedTheme -eq '深色' -and $background.GetBrightness() -gt 0.45) -or ($expectedTheme -eq '浅色' -and $background.GetBrightness() -lt 0.6)) { throw "$id popup does not match $expectedTheme." }
                $backLight=Luminance $background
                $inkLight=$backLight
                for($y=[int]($row.Top-$windowRect.Top+6*$scale); $y -lt [int]($row.Bottom-$windowRect.Top-6*$scale); $y++) {
                    for($x=[int]($row.Left-$windowRect.Left+16*$scale); $x -lt [int]([Math]::Min($row.Right-40*$scale,$row.Left+120*$scale)-$windowRect.Left); $x++) {
                        $light=Luminance ($bitmap.GetPixel($x,$y))
                        if($expectedTheme -eq '深色') {$inkLight=[Math]::Max($inkLight,$light)} else {$inkLight=[Math]::Min($inkLight,$light)}
                    }
                }
                $ratio=([Math]::Max($backLight,$inkLight)+0.05)/([Math]::Min($backLight,$inkLight)+0.05)
                if($ratio -lt 4.5) {throw "$id option text lacks contrast: $ratio"}
                for($y=[int]($row.Top-$windowRect.Top+8*$scale); $y -lt [int]($row.Bottom-$windowRect.Top-8*$scale); $y++) {
                    if($bitmap.GetPixel($left,$y).ToArgb() -ne $bitmap.GetPixel($right,$y).ToArgb()) { $different++ }
                }
            }
            if($different -gt 2) { throw "Underlying text bleeds through $id ($different nonuniform background pixels)." }
            Write-Output "PASS opaque, theme-matched and readable dropdown: $id ($expectedTheme)"
        } finally { $bitmap.Dispose() }
        # Selection is exercised as well as expansion; selecting the current value is harmless.
        $current = $combo.GetCurrentPattern([System.Windows.Automation.SelectionPattern]::Pattern).Current.GetSelection()[0].Current.Name
        ($items | Where-Object { $_.Current.Name -eq $current } | Select-Object -First 1).GetCurrentPattern([System.Windows.Automation.SelectionItemPattern]::Pattern).Select()
    }
    foreach($theme in @('浅色','深色','跟随系统','深色','浅色')) {
        Set-Theme $theme
        Assert-DropDown '设置' 'ThemePicker' @('跟随系统','浅色','深色') "theme-dropdown-$theme" $theme
        Assert-DropDown '账号' 'Carrier' @('电信学生出口','联通学生出口','移动学生出口') "carrier-dropdown-$theme" $theme
    }
    Select-Page '设置'
    $themeControl=Find-Id 'ThemePicker'
    $themePattern=$themeControl.GetCurrentPattern([System.Windows.Automation.ExpandCollapsePattern]::Pattern)
    $themePattern.Expand()
    Start-Sleep -Milliseconds 300
    [NativeUiTest]::SetForegroundWindow($hwnd) | Out-Null
    [System.Windows.Forms.SendKeys]::SendWait('{ESC}')
    Start-Sleep -Milliseconds 300
    if($themePattern.Current.ExpandCollapseState -ne [System.Windows.Automation.ExpandCollapseState]::Collapsed) {throw 'Escape did not close the native dropdown.'}
    Write-Output 'PASS keyboard Escape closes dropdowns without changing settings'
    if($DropDownOnly) {
        [NativeUiTest]::PostMessage($hwnd,0x0010,[IntPtr]::Zero,[IntPtr]::Zero) | Out-Null
        if(!$p.WaitForExit(15000) -or $p.ExitCode) { throw 'Application did not stop cleanly.' }
        return
    }
    Test-Drafts
    function Assert-OpaquePane {
        $scale = [NativeUiTest]::GetDpiForWindow($hwnd) / 96.0
        [NativeUiTest]::SetWindowPos($hwnd,[IntPtr]::Zero,100,100,[int](944*$scale),[int](680*$scale),0x0040) | Out-Null
        Select-Page '首页'
        Select-Page '关于与更新'
        Open-Navigation
        Screenshot 'pane-about'
        Open-Navigation
        Select-Page '首页'
        Open-Navigation
        Screenshot 'pane-home'
        $about = [Drawing.Bitmap]::new("$output\pane-about.png")
        $homeImage = [Drawing.Bitmap]::new("$output\pane-home.png")
        try {
            $different = 0
            for ($y=[int](60*$scale); $y -lt [int](95*$scale); $y++) {
                for ($x=[int](56*$scale); $x -lt [int](200*$scale); $x++) {
                    if ($about.GetPixel($x,$y).ToArgb() -ne $homeImage.GetPixel($x,$y).ToArgb()) { $different++ }
                }
            }
            if ($different -gt 5) { throw "Page text bleeds through the navigation header ($different differing pixels)." }
            Write-Output 'PASS open navigation header is opaque across different pages'
        } finally { $about.Dispose(); $homeImage.Dispose() }
        $nameCondition = [System.Windows.Automation.PropertyCondition]::new([System.Windows.Automation.AutomationElement]::NameProperty,'首页')
        $typeCondition = [System.Windows.Automation.PropertyCondition]::new([System.Windows.Automation.AutomationElement]::ControlTypeProperty,[System.Windows.Automation.ControlType]::ListItem)
        $selected = $window.FindAll([System.Windows.Automation.TreeScope]::Descendants,[System.Windows.Automation.AndCondition]::new($nameCondition,$typeCondition)) |
            Where-Object { !$_.Current.IsOffscreen -and $_.Current.BoundingRectangle.Width -gt 0 } | Select-Object -First 1
        if (!$selected) { throw 'The open navigation item is not visible.' }
        $rect = $selected.Current.BoundingRectangle
        [NativeUiTest]::SetCursorPos([int]($rect.Left+$rect.Width/2),[int]($rect.Top+$rect.Height/2)) | Out-Null
        [NativeUiTest]::mouse_event(0x0002,0,0,0,[UIntPtr]::Zero)
        [NativeUiTest]::mouse_event(0x0004,0,0,0,[UIntPtr]::Zero)
        Start-Sleep -Milliseconds 400
        Assert-NavigationLayout
        Write-Output 'PASS invoking the selected page also closes the transient pane'
    }
    Set-Theme '浅色'
    Assert-OpaquePane
    foreach ($page in @('首页','账号','设置','关于与更新')) { Select-Page $page; Assert-NavigationLayout }
    foreach ($width in @(720,800,944,960,999,1000,1100)) {
        [NativeUiTest]::SetWindowPos($hwnd,[IntPtr]::Zero,100,100,$width,680,0x0040) | Out-Null
        Start-Sleep -Milliseconds 300
        Select-Page '首页'
        Assert-StatusBounds
        Select-Page '关于与更新'
        Assert-NavigationLayout
        if ($width -eq 944 -or $width -eq 960) { Screenshot "about-$width" }
    }
    Select-Page '首页'
    [NativeUiTest]::SetWindowPos($hwnd,[IntPtr]::Zero,100,100,1100,760,0x0040) | Out-Null
    Screenshot 'home-wide'
    [NativeUiTest]::SetWindowPos($hwnd,[IntPtr]::Zero,100,100,720,520,0x0040) | Out-Null
    Screenshot 'home-compact'
    Select-Page '账号'
    if (!(Find-Id 'StudentPassword').Current.IsPassword) { throw 'Password accessibility exposure.' }
    Write-Output 'PASS password controls are protected'
    Screenshot 'accounts-compact'
    $teacherSection=Find-Id 'TeacherSection'
    $teacherSection.GetCurrentPattern([System.Windows.Automation.ExpandCollapsePattern]::Pattern).Expand()
    Start-Sleep -Milliseconds 300
    if (!(Find-Id 'TeacherPassword').Current.IsPassword) { throw 'Teacher password is not protected.' }
    Set-Theme '深色'
    Screenshot 'settings-dark'
    Assert-OpaquePane
    Select-Page '首页'
    Screenshot 'home-dark'
    [NativeUiTest]::PostMessage($hwnd,0x0010,[IntPtr]::Zero,[IntPtr]::Zero) | Out-Null
    if (!$p.WaitForExit(15000)) { throw 'Application did not stop cleanly.' }
    if ($p.ExitCode) { throw "Native app failed: $($p.ExitCode)" }
    Write-Output "PASS clean shutdown; screenshots: $output"
} finally {
    if (!$p.HasExited) { Stop-Process -Id $p.Id }
}
