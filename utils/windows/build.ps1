# SPDX-License-Identifier: GPL-2.0-or-later
# Copyright (C) 2026 Mark Williams
#
# As a special exception, you have permission to link this program with the
# Oracle Client libraries and distribute executables, as long as you follow
# the requirements of the GNU GPL in regard to all of the software in the
# executable aside from Oracle client libraries.

# Builds TOra on a Windows computer of our own, the way the Windows job of
# .github/workflows/build.yml does, and packs it as a zip for testers and,
# with the WiX Toolset, as the two installers (see msi.ps1):
#
#   powershell -ExecutionPolicy Bypass -File utils\windows\build.ps1 -OciRoot C:\path\to\oracle\client
#
# Needs, installed beforehand: Visual Studio 2022 (or its Build Tools) with
# the C++ workload and its CMake; and in the folder -Tools: git\ (MinGit),
# jdk\ (Java 17 or later, for the ANTLR tool), Qt\<version>\msvc2022_64
# (from aqtinstall). What is missing beyond that is fetched into -Tools once
# and kept: vcpkg with the ANTLR runtime and the client libraries of
# MySQL/MariaDB and PostgreSQL and OpenSSL, the ANTLR tool, QScintilla,
# QtKeychain (see qtkeychain.ps1) and the sources of Qt's MySQL driver (see
# sqldrivers.ps1).
#
# The Oracle client is only read for its headers and import library; it is
# not part of the package (TESTING.md in the zip says how to add one).

param(
    [string]$Tools = "$env:USERPROFILE\tools",
    [string]$OciRoot = $env:ORACLE_HOME,
    [string]$QtVersion = '6.10.3',
    [string]$QScintillaVersion = '2.14.1',
    [string]$AntlrVersion = '4.13.2',
    [string]$Build = '',
    [string]$Output = "$env:USERPROFILE\tora-builds"
)

$ErrorActionPreference = 'Stop'
$ProgressPreference = 'SilentlyContinue'
$Source = (Resolve-Path "$PSScriptRoot\..\..").Path
if (-not $Build) { $Build = "$Source\build-windows" }
$Qt = "$Tools\Qt\$QtVersion\msvc2022_64"

function Run([string]$what, [scriptblock]$block)
{
    Write-Output "== $what"
    & $block
    if ($LASTEXITCODE -ne 0) { throw "$what failed (exit code $LASTEXITCODE)" }
}

foreach ($needed in "$Tools\git\cmd\git.exe", "$Tools\jdk\bin\java.exe", "$Qt\bin\qmake.exe")
{
    if (-not (Test-Path $needed)) { throw "missing: $needed" }
}
if (-not $OciRoot -or -not (Test-Path $OciRoot)) { throw 'give -OciRoot: an Oracle client with its SDK, or a full client' }

# The compiler's environment, as the Developer Command Prompt has it
$vswhere = "${env:ProgramFiles(x86)}\Microsoft Visual Studio\Installer\vswhere.exe"
$vs = & $vswhere -latest -products * -requires Microsoft.VisualStudio.Component.VC.Tools.x86.x64 -property installationPath
if (-not $vs) { throw 'no Visual Studio 2022 with the C++ tools' }
cmd /c "`"$vs\VC\Auxiliary\Build\vcvars64.bat`" >nul && set" | ForEach-Object {
    if ($_ -match '^([^=]+)=(.*)$') { Set-Item "env:$($matches[1])" $matches[2] }
}
$env:PATH = "$Tools\git\cmd;$Tools\jdk\bin;$Qt\bin;$env:PATH"

# vcpkg with the ANTLR runtime, and the client libraries that go into the
# package (libpq is also what TOra itself asks about a PostgreSQL session)
$vcpkg = "$Tools\vcpkg"
if (-not (Test-Path "$vcpkg\vcpkg.exe"))
{
    if (-not (Test-Path $vcpkg)) { Run 'vcpkg: clone' { git clone --quiet https://github.com/microsoft/vcpkg.git $vcpkg } }
    Run 'vcpkg: bootstrap' { & "$vcpkg\bootstrap-vcpkg.bat" -disableMetrics }
}
# (OpenSSL comes with libpq; TOra links its libcrypto itself, for the export
# of saved connections; libxlsxwriter writes the Excel workbooks of the export)
Run 'ANTLR runtime, MariaDB Connector/C, libpq, OpenSSL, libxlsxwriter, SQLite' { & "$vcpkg\vcpkg.exe" install antlr4:x64-windows libmariadb:x64-windows libpq:x64-windows openssl:x64-windows zlib:x64-windows libxlsxwriter:x64-windows sqlite3:x64-windows --disable-metrics }

# The ANTLR tool
$jar = "$Tools\antlr-$AntlrVersion-complete.jar"
if (-not (Test-Path $jar))
{
    Run 'ANTLR tool' { curl.exe -fsSL -o $jar "https://www.antlr.org/download/antlr-$AntlrVersion-complete.jar" }
}

# QScintilla, built for this Qt
$qsci = "$Tools\qscintilla-$QScintillaVersion-qt$QtVersion"
if (-not (Test-Path "$qsci\bin\qscintilla2_qt6.dll"))
{
    $work = "$Tools\dl\qscintilla"
    if (Test-Path $work) { Remove-Item -Recurse -Force $work }
    New-Item -ItemType Directory -Force $work | Out-Null
    Run 'QScintilla: download' { curl.exe -fsSL -o "$work\qsci.zip" "https://www.riverbankcomputing.com/static/Downloads/QScintilla/$QScintillaVersion/QScintilla_src-$QScintillaVersion.zip" }
    Run 'QScintilla: unpack' { tar -xf "$work\qsci.zip" -C $work }
    Push-Location "$work\QScintilla_src-$QScintillaVersion\src"
    try
    {
        Run 'QScintilla: qmake' { qmake qscintilla.pro CONFIG+=release }
        Run 'QScintilla: build' { nmake /nologo release }
        New-Item -ItemType Directory -Force "$qsci\include\Qsci", "$qsci\lib", "$qsci\bin" | Out-Null
        Copy-Item Qsci\*.h "$qsci\include\Qsci\"
        Copy-Item release\qscintilla2_qt6.lib "$qsci\lib\"
        Copy-Item release\qscintilla2_qt6.dll "$qsci\bin\"
    }
    finally { Pop-Location }
}

# QtKeychain, built for this Qt: saved passwords go to the Credential Manager
$keychain = "$Tools\qtkeychain-qt$QtVersion"
Run 'QtKeychain' { & "$PSScriptRoot\qtkeychain.ps1" -Qt $Qt -Work $keychain }
$keychain = "$keychain\install"

# TOra
Run 'Configure' {
    cmake -S $Source -B $Build -G Ninja -DCMAKE_BUILD_TYPE=RelWithDebInfo `
        "-DCMAKE_TOOLCHAIN_FILE=$vcpkg\scripts\buildsystems\vcpkg.cmake" -DVCPKG_TARGET_TRIPLET=x64-windows `
        "-DCMAKE_PREFIX_PATH=$Qt;$keychain" "-DANTLR4_JAR=$jar" "-DQScintilla_ROOT=$qsci" "-DOCI_ROOT=$OciRoot"
}
Run 'Build' { ninja -C $Build }
$env:PATH = "$qsci\bin;$env:PATH"
Run 'Test' { ctest --test-dir $Build --output-on-failure }

# The package, as the CI job makes it
$package = "$Build\package"
if (Test-Path $package) { Remove-Item -Recurse -Force $package }
New-Item -ItemType Directory -Force "$package\tora\bin" | Out-Null
Copy-Item "$Build\bin\tora.exe", "$Build\bin\trotl.dll", "$Build\bin\antlr4-runtime.dll", "$qsci\bin\qscintilla2_qt6.dll" "$package\tora\bin\"
Copy-Item -Recurse "$Build\lib" "$package\tora\"
Get-ChildItem -Recurse "$package\tora\lib" -Include *.pdb, *.ilk, *.exp, *.lib | Remove-Item -Force
# The debug symbols of TOra's own binaries are in no package: beside it, for a crash dump
$symbols = "$Build\symbols"
New-Item -ItemType Directory -Force $symbols | Out-Null
Get-ChildItem -Recurse "$Build\bin", "$Build\lib" -Include tora.pdb, trotl.pdb, libporacle.pdb | Copy-Item -Destination $symbols
# QScintilla is named too: it needs Qt libraries that tora.exe does not name
Run 'windeployqt' { windeployqt --release --no-translations --no-compiler-runtime "$package\tora\bin\tora.exe" "$package\tora\bin\qscintilla2_qt6.dll" }
# Microsoft's C++ runtime beside tora.exe ("app-local", which Microsoft's
# redistribution terms allow), so that TOra starts on a computer without the
# Visual C++ Redistributable, whose installer needs administrator rights
$crt = Get-ChildItem -Directory "$env:VCToolsRedistDir\x64" -Filter 'Microsoft.VC*.CRT' | Select-Object -First 1
if (-not $crt) { throw "no C++ runtime under $env:VCToolsRedistDir\x64" }
Copy-Item "$($crt.FullName)\*.dll" "$package\tora\bin\"
foreach ($dll in 'vcruntime140.dll', 'vcruntime140_1.dll', 'msvcp140.dll')
{
    if (-not (Test-Path "$package\tora\bin\$dll")) { throw "the package lacks $dll" }
}
# MySQL, MariaDB and PostgreSQL: Qt's drivers and their client libraries
Run 'Database drivers' { & "$PSScriptRoot\sqldrivers.ps1" -Qt $Qt -Vcpkg $vcpkg -Work "$Tools\sqldrivers" -Package "$package\tora" }
# (libpq brought OpenSSL's libcrypto, which tora.exe needs as well)
if (-not (Get-ChildItem "$package\tora\bin" -Filter 'libcrypto-*.dll')) { throw 'the package lacks OpenSSL''s libcrypto' }
if (-not (Test-Path "$package\tora\bin\xlsxwriter.dll")) { throw 'the package lacks libxlsxwriter' }
Copy-Item "$keychain\qtkeychain-license.txt" "$package\tora\licenses\qtkeychain.txt"
# Graphviz's dot, for the Query Model and the diagrams
& "$PSScriptRoot\graphviz.ps1" -Work "$Tools\graphviz" -Package "$package\tora"
Copy-Item "$Source\README.md", "$Source\TESTING.md", "$Source\LICENSING-NOTES.md", "$Source\COPYING", "$Source\COPYING.GPL2", "$Source\COPYING.ORACLE-EXCEPTION" "$package\tora\"
if (Get-ChildItem -Recurse $package -Include oci.dll, oraociei*.dll, orannzsbb*.dll, oraons.dll)
{
    throw 'an Oracle file got into the package'
}

# Started with nothing but Windows itself on the PATH, so that a library
# missing from the package is noticed here (not the C++ runtime: this
# computer has it in System32 from Visual Studio, hence the check above)
$saved = $env:PATH
$env:PATH = "$env:SystemRoot\System32;$env:SystemRoot"
$env:QT_PLUGIN_PATH = ''
$process = Start-Process -FilePath "$package\tora\bin\tora.exe" -PassThru
Start-Sleep -Seconds 15
$env:PATH = $saved
if ($process.HasExited) { throw "the packaged tora.exe ended by itself with exit code $($process.ExitCode)" }
Stop-Process -Id $process.Id -Force
$process.WaitForExit()   # the file is the zip's to read only when the process is gone
Write-Output '== the packaged program starts'

$describe = (git -C $Source describe --tags --always).Trim()
New-Item -ItemType Directory -Force $Output | Out-Null
$zip = "$Output\TOra-windows-x64-$describe.zip"
if (Test-Path $zip) { Remove-Item -Force $zip }
Compress-Archive -Path "$package\tora" -DestinationPath $zip
Write-Output "== $zip"

# The installers, when the WiX Toolset is at hand (in -Tools: dotnet\ from
# dotnet-install.ps1, wix\ from "dotnet tool install wix --version 6.0.2
# --tool-path wix", and "wix extension add -g" of WixToolset.UI.wixext/6.0.2
# and WixToolset.Firewall.wixext/6.0.2)
$wix = "$Tools\wix\wix.exe"
if (Test-Path $wix)
{
    if (Test-Path "$Tools\dotnet") { $env:DOTNET_ROOT = "$Tools\dotnet" }
    Run 'Installers' { & "$PSScriptRoot\msi.ps1" -Package "$package\tora" -Output $Output -Wix $wix }
}
else
{
    Write-Output "== no installers: no $wix"
}
