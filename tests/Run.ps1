# Run from PowerShell on Windows with VS 2022 Desktop development with C++.
param([switch]$Watch)

$ErrorActionPreference = 'Stop'
Push-Location (Split-Path $PSScriptRoot -Parent)
try {
    $vswhere = Join-Path "${env:ProgramFiles(x86)}" 'Microsoft Visual Studio\Installer\vswhere.exe'
    $vs = & $vswhere -latest -products * -requires Microsoft.VisualStudio.Component.VC.Tools.x86.x64 -property installationPath
    if (!$vs) { throw 'Install Visual Studio 2022 C++ Build Tools.' }
    Import-Module (Join-Path $vs 'Common7\Tools\Microsoft.VisualStudio.DevShell.dll')
    Enter-VsDevShell -VsInstallPath $vs -SkipAutomaticLocation -DevCmdArguments '-arch=x64 -host_arch=x64' | Out-Null
    $wil = 'packages\Microsoft.Windows.ImplementationLibrary.1.0.200519.2\include'
    if (!(Test-Path $wil)) { throw 'Restore packages.config with MSBuild first.' }
    New-Item -ItemType Directory -Force -Path x64\test | Out-Null
    foreach ($name in 'AudioOutputTests', 'ConnectionTests') {
        $out = "x64\test\$name"
        & cl.exe /nologo /std:c++20 /W4 /WX /EHsc /permissive- /DUNICODE /D_UNICODE /utf-8 "/I$wil" "/Fo:$out.obj" "/Fe:$out.exe" "tests\$name.cpp" user32.lib ole32.lib uuid.lib windowsapp.lib shlwapi.lib d2d1.lib shell32.lib gdi32.lib
        if ($LASTEXITCODE) { throw "$name build failed" }
        if ($Watch -and $name -eq 'ConnectionTests') { & "$out.exe" --watch }
        else { & "$out.exe" }
        if ($LASTEXITCODE) { throw "$name failed with exit code $LASTEXITCODE" }
        Write-Host "$name OK"
    }
}
finally {
    Pop-Location
}
