$ErrorActionPreference = 'Stop'
Set-StrictMode -Version Latest
$Root = Split-Path -Parent $PSScriptRoot
$Build = Join-Path $Root 'build'
if ($env:VSCMD_ARG_TGT_ARCH -ne 'x64') { throw 'Use an x64 Visual Studio 2022 Native Tools developer shell.' }
New-Item -ItemType Directory -Force $Build | Out-Null
foreach ($Name in @('settings','engine','native')) {
    $Source = Join-Path $Root "tests\${Name}_tests.cpp"
    $Exe = Join-Path $Build "${Name}_tests.exe"
    & cl.exe /nologo /std:c++17 /EHsc /utf-8 /O2 /MT /W4 /GS /D_WIN32_WINNT=0x0A00 "/Fo$Build\${Name}_tests.obj" "/Fe$Exe" $Source /link /SUBSYSTEM:CONSOLE /MACHINE:X64 user32.lib gdi32.lib comctl32.lib uxtheme.lib dwmapi.lib shell32.lib winhttp.lib bcrypt.lib
    if ($LASTEXITCODE -ne 0) { throw "Compilation failed: $Name" }
    & $Exe
    if ($LASTEXITCODE -ne 0) { throw "Test failed: $Name" }
}
