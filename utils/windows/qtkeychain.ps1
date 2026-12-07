# SPDX-License-Identifier: GPL-2.0-or-later
# Copyright (C) 2026 Mark Williams
#
# As a special exception, you have permission to link this program with the
# Oracle Client libraries and distribute executables, as long as you follow
# the requirements of the GNU GPL in regard to all of the software in the
# executable aside from Oracle client libraries.

# Builds QtKeychain (BSD 3-clause), through which TOra keeps saved passwords
# in the Windows Credential Manager, from its source against the Qt TOra is
# built with. vcpkg has a port, but that would build a second Qt. Built as a
# static library, which goes into tora.exe: windeployqt takes a
# qt6keychain.dll for a library of Qt's own and stops when Qt's folder has
# none. Built once for a version of Qt and kept. Called by build.ps1 and by the Windows job
# of .github/workflows/build.yml, from a shell that has the compiler's
# environment, before TOra is configured:
#
#   qtkeychain.ps1 -Qt C:\Qt\6.10.3\msvc2022_64 -Work C:\work\qtkeychain
#
# The folder to give CMake (CMAKE_PREFIX_PATH) is the last line it writes,
# and is always <Work>\install; its qtkeychain-license.txt goes into the
# package.

param(
    [Parameter(Mandatory)][string]$Qt,
    [Parameter(Mandatory)][string]$Work,
    [string]$Version = '0.18.0',
    # of the source archive GitHub makes for the tag
    [string]$Sha256 = '483cc947f7120f6d707c19760e1eb24fbb858707742cfeef330a2bd1ddd6b718'
)

$ErrorActionPreference = 'Stop'
$ProgressPreference = 'SilentlyContinue'

function Run([string]$what, [scriptblock]$block)
{
    Write-Output "== $what"
    & $block
    if ($LASTEXITCODE -ne 0) { throw "$what failed (exit code $LASTEXITCODE)" }
}

$qtVersion = (& "$Qt\bin\qmake.exe" -query QT_VERSION).Trim()
$install = "$Work\install"
$stamp = "$install\built-for.txt"
$want = "qtkeychain $Version static, Qt $qtVersion"
if ((Test-Path "$install\lib\qt6keychain.lib") -and (Test-Path $stamp) -and ((Get-Content $stamp -Raw).Trim() -eq $want))
{
    Write-Output "== QtKeychain: $want is there"
    Write-Output $install
    return
}

New-Item -ItemType Directory -Force $Work | Out-Null
$zip = "$Work\qtkeychain-$Version.zip"
Run 'QtKeychain: download' { curl.exe -fsSL -o $zip "https://github.com/frankosterfeld/qtkeychain/archive/refs/tags/$Version.zip" }
$got = (Get-FileHash -Algorithm SHA256 $zip).Hash.ToLower()
if ($got -ne $Sha256) { throw "QtKeychain: the download has SHA-256 $got, expected $Sha256" }
$source = "$Work\qtkeychain-$Version"
if (Test-Path $source) { Remove-Item -Recurse -Force $source }
Run 'QtKeychain: unpack' { tar -xf $zip -C $Work }
Remove-Item -Force $zip

$build = "$Work\build"
foreach ($old in $build, $install) { if (Test-Path $old) { Remove-Item -Recurse -Force $old } }
Run 'QtKeychain: configure' {
    cmake -G Ninja -S $source -B $build -DCMAKE_BUILD_TYPE=Release "-DCMAKE_PREFIX_PATH=$Qt" "-DCMAKE_INSTALL_PREFIX=$install" `
        -DBUILD_SHARED_LIBS=OFF -DBUILD_TRANSLATIONS=OFF -DBUILD_TEST_APPLICATION=OFF -DBUILD_TESTING=OFF
}
Run 'QtKeychain: build' { cmake --build $build }
Run 'QtKeychain: install' { cmake --install $build }
if (-not (Test-Path "$install\lib\qt6keychain.lib")) { throw 'the build made no qt6keychain.lib' }
# its license, for the package
Copy-Item "$source\COPYING" "$install\qtkeychain-license.txt"
Set-Content -Path $stamp -Value $want
Write-Output $install
