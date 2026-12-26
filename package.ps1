# Builds, tests and creates the downloads in dist\: the portable zip, the setup program and their checksums.
#   -InnoSetup <path>   ISCC.exe, when it is not in one of the usual places
#   -PortableOnly       without the setup program
param([string]$InnoSetup, [switch]$PortableOnly)
$ErrorActionPreference = 'Stop'
$root = $PSScriptRoot
$dist = Join-Path $root 'dist'

if ((Get-Content "$root\src\Version.h" -Raw) -notmatch 'VERSION_TEXT L"([\d.]+)"') { throw 'No version in src\Version.h.' }
$version = $Matches[1]

cmd /c "`"$root\build.cmd`""
if ($LASTEXITCODE -ne 0) { throw 'The build or a test failed.' }
if (Test-Path $dist) { Remove-Item $dist -Recurse -Force }
$folder = New-Item -ItemType Directory "$dist\ALPHA-TaskbarMonitor"

Copy-Item "$root\build\ALPHA-TaskbarMonitor.exe" $folder
Copy-Item "$root\LICENSE" "$folder\LICENSE.txt"
Copy-Item "$root\installer\Portable.txt" "$folder\README.txt"
# This file makes the program portable: it keeps its settings here.
Set-Content "$folder\settings.ini" "[Widget]`r`nPosition=Left" -Encoding ascii
# No version in the names: the buttons in the README lead to releases/latest/download/<name>.
Compress-Archive $folder "$dist\ALPHA-TaskbarMonitor-Portable.zip"
Remove-Item $folder -Recurse -Force

if (-not $PortableOnly) {
    $candidates = @($InnoSetup, (Get-Command iscc -ErrorAction SilentlyContinue).Source) +
        (${env:ProgramFiles(x86)}, $env:ProgramFiles, "$env:LOCALAPPDATA\Programs" | ForEach-Object { "$_\Inno Setup 7\ISCC.exe", "$_\Inno Setup 6\ISCC.exe" })
    $compiler = $candidates | Where-Object { $_ -and (Test-Path $_) } | Select-Object -First 1
    if (-not $compiler) { throw 'Inno Setup was not found. Use -InnoSetup <path of ISCC.exe> or -PortableOnly.' }
    & $compiler /Qp "/DVersion=$version" "$root\installer\Setup.iss"
    if ($LASTEXITCODE -ne 0) { throw 'The setup program could not be created.' }
}

$sums = Get-ChildItem $dist -File | ForEach-Object { '{0}  {1}' -f (Get-FileHash $_.FullName -Algorithm SHA256).Hash.ToLower(), $_.Name }
Set-Content "$dist\SHA256SUMS.txt" $sums -Encoding ascii
Get-ChildItem $dist | Select-Object Name, Length
