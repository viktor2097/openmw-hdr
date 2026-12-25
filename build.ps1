$ErrorActionPreference = "Stop"

$Root = Split-Path -Parent $MyInvocation.MyCommand.Path
$BuildDir = Join-Path $Root "build"
$DistDir = Join-Path $Root "dist"

$VsWhere = "${env:ProgramFiles(x86)}\Microsoft Visual Studio\Installer\vswhere.exe"
$VcVars = $null
if (Test-Path $VsWhere) {
    $vsPaths = & $VsWhere -all -products * -requires Microsoft.VisualStudio.Component.VC.Tools.x86.x64 -property installationPath
    foreach ($p in $vsPaths) {
        $cand = Join-Path $p "VC\Auxiliary\Build\vcvars64.bat"
        if (Test-Path $cand) { $VcVars = $cand; break }
    }
}
if (-not $VcVars) {
    throw "Could not locate Visual Studio x64 C++ Build Tools (vcvars64.bat)."
}

New-Item -ItemType Directory -Force -Path $BuildDir | Out-Null
New-Item -ItemType Directory -Force -Path (Join-Path $DistDir "shaders") | Out-Null

$batPath = Join-Path $BuildDir "build_msvc.bat"
@"
@echo off
call "$VcVars" >nul 2>&1
if errorlevel 1 exit /b 1

cl /nologo /std:c++20 /EHsc /O2 /MT /W4 /DUNICODE /D_UNICODE /DWIN32_LEAN_AND_MEAN /DNOMINMAX ^
    /I"$Root\src" /I"$Root\shared" /I"$Root\third_party\reshade" /Fo"$BuildDir\\" /c ^
    "$Root\src\config.cpp" ^
    "$Root\src\hdr_presenter.cpp" ^
    "$Root\src\reshade_addon.cpp"
if errorlevel 1 exit /b 1

link /nologo /DLL /IMPLIB:"$BuildDir\openmw_true_hdr.lib" /OUT:"$DistDir\openmw_true_hdr.addon64" ^
    "$BuildDir\config.obj" ^
    "$BuildDir\hdr_presenter.obj" ^
    "$BuildDir\reshade_addon.obj" ^
    user32.lib gdi32.lib d3d11.lib dxgi.lib d3dcompiler.lib dcomp.lib
if errorlevel 1 exit /b 1
"@ | Set-Content -Path $batPath -Encoding ASCII

cmd /c "`"$batPath`""
if ($LASTEXITCODE -ne 0) { throw "Build failed with exit code $LASTEXITCODE" }

Copy-Item -Force (Join-Path $Root "config\openmw_hdr.ini") (Join-Path $DistDir "openmw_hdr.ini")
Copy-Item -Force (Join-Path $Root "shaders\true_hdr.omwfx") (Join-Path $DistDir "shaders\true_hdr.omwfx")
Copy-Item -Force (Join-Path $Root "README.md") (Join-Path $DistDir "README.md")
Copy-Item -Force (Join-Path $Root "LICENSE") (Join-Path $DistDir "LICENSE")

Write-Host "Build succeeded: $DistDir\openmw_true_hdr.addon64"
