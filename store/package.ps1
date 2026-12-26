# Creates the package for the Microsoft Store: dist\ALPHA-TaskbarMonitor-<version>-Store.msix. Run build.cmd first.
# The three values are in Partner Center under the app > Product management > Product identity. Microsoft signs the
# package itself, so it has no signature here and cannot be installed by a double click.
param(
    [Parameter(Mandatory)] [string]$IdentityName,      # Package/Identity/Name
    [Parameter(Mandatory)] [string]$IdentityPublisher, # Package/Identity/Publisher, begins with CN=
    [Parameter(Mandatory)] [string]$PublisherName      # Package/Properties/PublisherDisplayName
)
$ErrorActionPreference = 'Stop'
$root = Split-Path $PSScriptRoot
if ((Get-Content "$root\src\Version.h" -Raw) -notmatch 'VERSION_TEXT L"([\d.]+)"') { throw 'No version in src\Version.h.' }
$version = $Matches[1]
$program = "$root\build\ALPHA-TaskbarMonitor.exe"
if (-not (Test-Path $program)) { throw 'Run build.cmd first.' }
$tools = Get-ChildItem "${env:ProgramFiles(x86)}\Windows Kits\10\bin\*\x64\makeappx.exe" | Sort-Object FullName | Select-Object -Last 1
if (-not $tools) { throw 'makeappx.exe of the Windows SDK was not found.' }
$tools = $tools.DirectoryName

$layout = "$root\build\store"
if (Test-Path $layout) { Remove-Item $layout -Recurse -Force }
New-Item -ItemType Directory "$layout\Assets" | Out-Null
Copy-Item $program, "$root\LICENSE" $layout

# The Store wants four numbers, and the last one must be 0.
$numbers = @($version -split '\.') + 0, 0, 0
$manifest = Get-Content "$PSScriptRoot\AppxManifest.xml" -Raw
$values = @{ IdentityName = $IdentityName; IdentityPublisher = $IdentityPublisher; PublisherName = $PublisherName; Version = "$($numbers[0]).$($numbers[1]).$($numbers[2]).0" }
foreach ($name in $values.Keys) { $manifest = $manifest.Replace("{$name}", [Security.SecurityElement]::Escape($values[$name])) }
Set-Content "$layout\AppxManifest.xml" $manifest -Encoding utf8

# The pictures, from the icon of the program. The sizes without a plate are for the taskbar, the Start menu and lists.
Add-Type -AssemblyName System.Drawing
function Save-Picture([int]$canvas, [int]$picture, [string]$name) {
    $icon = [Drawing.Icon]::new("$root\res\App.ico", 256, 256)
    $source = $icon.ToBitmap()
    $target = [Drawing.Bitmap]::new($canvas, $canvas)
    $graphics = [Drawing.Graphics]::FromImage($target)
    $graphics.InterpolationMode = 'HighQualityBicubic'
    $graphics.PixelOffsetMode = 'HighQuality'
    $edge = [int](($canvas - $picture) / 2)
    $graphics.DrawImage($source, $edge, $edge, $picture, $picture)
    $graphics.Dispose()
    $target.Save("$layout\Assets\$name.png", [Drawing.Imaging.ImageFormat]::Png)
    $target.Dispose(); $source.Dispose(); $icon.Dispose()
}
foreach ($scale in 100, 125, 150, 200, 400) {
    Save-Picture ([math]::Round(44 * $scale / 100)) ([math]::Round(36 * $scale / 100)) "Square44x44Logo.scale-$scale"
    Save-Picture ([math]::Round(150 * $scale / 100)) ([math]::Round(76 * $scale / 100)) "Square150x150Logo.scale-$scale"
    Save-Picture ([math]::Round(50 * $scale / 100)) ([math]::Round(46 * $scale / 100)) "StoreLogo.scale-$scale"
}
foreach ($size in 16, 20, 24, 30, 32, 36, 40, 48, 60, 64, 72, 80, 96, 256) {
    Save-Picture $size $size "Square44x44Logo.targetsize-$size"
    Save-Picture $size $size "Square44x44Logo.targetsize-${size}_altform-unplated"
    Save-Picture $size $size "Square44x44Logo.targetsize-${size}_altform-lightunplated"
}

# The index of the pictures, so that Windows finds the right size.
& "$tools\makepri.exe" createconfig /cf "$root\build\priconfig.xml" /dq en-us /o | Out-Null
# All sizes in one index: the separate ones per scaling are only for packages in several parts.
$config = [xml](Get-Content "$root\build\priconfig.xml" -Raw)
$parts = $config.SelectSingleNode('//packaging')
if ($parts) { [void]$parts.ParentNode.RemoveChild($parts) }
$config.Save("$root\build\priconfig.xml")
& "$tools\makepri.exe" new /pr $layout /cf "$root\build\priconfig.xml" /of "$layout\resources.pri" /o | Out-Null
if ($LASTEXITCODE -ne 0) { throw 'makepri failed.' }

New-Item -ItemType Directory -Force "$root\dist" | Out-Null
$package = "$root\dist\ALPHA-TaskbarMonitor-$version-Store.msix"
& "$tools\makeappx.exe" pack /d $layout /p $package /o | Select-Object -Last 2
if ($LASTEXITCODE -ne 0) { throw 'makeappx refused the package.' }
Get-Item $package | Select-Object Name, Length
