# Run inside an x64 Visual Studio 2022 Native Tools developer shell.
$ErrorActionPreference = 'Stop'
Set-StrictMode -Version Latest
$Root = Split-Path -Parent $PSScriptRoot
$Build = Join-Path $Root 'build'
if (-not (Get-Command cl.exe -ErrorAction SilentlyContinue) -or -not (Get-Command rc.exe -ErrorAction SilentlyContinue)) {
    throw 'Open an x64 Native Tools Command Prompt for Visual Studio 2022, then run this script.'
}
if ($env:VSCMD_ARG_TGT_ARCH -ne 'x64') { throw 'Use an x64 developer prompt (VSCMD_ARG_TGT_ARCH must be x64).' }
New-Item -ItemType Directory -Force $Build | Out-Null
function Invoke-Checked([string]$Tool, [string[]]$Arguments) {
    & $Tool @Arguments
    if ($LASTEXITCODE -ne 0) { throw "$Tool failed: exit $LASTEXITCODE" }
}
Push-Location (Join-Path $Root 'src')
try {
    Invoke-Checked 'rc.exe' @('/nologo',"/fo$Build\resources.res",'resources.rc')
    Invoke-Checked 'cl.exe' @('/nologo','/std:c++17','/EHsc','/utf-8','/O2','/MT','/W4','/GS','/guard:cf','/D_WIN32_WINNT=0x0A00',
      "/Fo$Build\main.obj","/Fe$Build\Clickory.exe",'main.cpp',"$Build\resources.res",'/link','/SUBSYSTEM:WINDOWS','/MACHINE:X64',
      '/DYNAMICBASE','/HIGHENTROPYVA','/NXCOMPAT','/GUARD:CF','/Brepro','/MANIFEST:NO','user32.lib','gdi32.lib','comctl32.lib','uxtheme.lib','dwmapi.lib','shell32.lib','winhttp.lib','bcrypt.lib')
} finally { Pop-Location }
if ((Get-Item "$Build\Clickory.exe").Length -ge 2MB) { throw 'Executable exceeds 2 MiB size target.' }
$sha = [System.Security.Cryptography.SHA256]::Create()
try {
    $bytes = [System.IO.File]::ReadAllBytes("$Build\Clickory.exe")
    $Hash = [BitConverter]::ToString($sha.ComputeHash($bytes)).Replace('-', '').ToLowerInvariant()
} finally { $sha.Dispose() }
Set-Content -LiteralPath "$Build\SHA256SUMS.txt" -Value "$Hash  Clickory.exe" -Encoding Ascii
Write-Host "Built Clickory.exe (SHA-256 $Hash)"
