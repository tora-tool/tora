# SPDX-License-Identifier: GPL-2.0-or-later
# Copyright (C) 2026 Mark Williams
#
# As a special exception, you have permission to link this program with the
# Oracle Client libraries and distribute executables, as long as you follow
# the requirements of the GNU GPL in regard to all of the software in the
# executable aside from Oracle client libraries.

# Puts Graphviz's dot into a Windows package of TOra, for the Query Model
# and the diagrams, so that they draw with nothing to install:
#
#   graphviz.ps1 -Work C:\work\graphviz -Package package\tora
#
# From Graphviz's own release for Windows, pinned by its checksum, go in the
# program, the libraries it needs and the plugins behind "dot -Txdot": the
# dot layout, the core formats, and GDI+ for the size of a text. TOra draws
# directed graphs only, so the other layouts and their libraries stay out.
# TOra looks in this folder and tells dot so with GVBINDIR
# (src/core/tographviz.h). To be run after the C++ runtime is in the package.

param(
    [Parameter(Mandatory)][string]$Work,
    [Parameter(Mandatory)][string]$Package
)

$ErrorActionPreference = 'Stop'
$ProgressPreference = 'SilentlyContinue'

$version = '16.1.3'
$sha256 = '8713d2d0f19294c163d56650b8bf53f41030fc4308ce2389efd075d818428573'
$url = "https://gitlab.com/api/v4/projects/4207231/packages/generic/graphviz-releases/$version/windows_10_cmake_Release_Graphviz-$version-win64.zip"

$zip = "$Work\graphviz-$version-win64.zip"
if (-not (Test-Path $zip))
{
    New-Item -ItemType Directory -Force $Work | Out-Null
    curl.exe -fsSL -o "$zip.part" $url
    if ($LASTEXITCODE -ne 0) { throw "Graphviz: download failed (exit code $LASTEXITCODE)" }
    Move-Item "$zip.part" $zip
}
$got = (Get-FileHash -Algorithm SHA256 $zip).Hash
if ($got -ne $sha256)
{
    Remove-Item -Force $zip
    throw "Graphviz: the checksum of $url is $got, not $sha256"
}
$source = "$Work\Graphviz-$version-win64\bin"
if (-not (Test-Path "$source\dot.exe")) { Expand-Archive -Force $zip $Work }

$out = "$((Resolve-Path $Package).Path)\graphviz"
if (Test-Path $out) { Remove-Item -Recurse -Force $out }
New-Item -ItemType Directory $out | Out-Null
foreach ($file in 'dot.exe', 'gvc.dll', 'cgraph.dll', 'cdt.dll', 'pathplan.dll', 'xdot.dll', 'libexpat.dll', 'z.dll',
                  'gvplugin_core.dll', 'gvplugin_dot_layout.dll', 'gvplugin_gdiplus.dll')
{
    Copy-Item "$source\$file" $out
}
# the C++ runtime TOra carries, beside dot.exe too: a program looks in its own folder
foreach ($dll in 'vcruntime140.dll', 'vcruntime140_1.dll', 'msvcp140.dll') { Copy-Item "$Package\bin\$dll" $out }

# The list of the plugins, then a drawing with nothing but Windows itself on the PATH
$saved = $env:PATH, $env:GVBINDIR
try
{
    $env:PATH = "$env:SystemRoot\System32;$env:SystemRoot"
    $env:GVBINDIR = $out
    & "$out\dot.exe" -c
    if ($LASTEXITCODE -ne 0) { throw "dot -c failed (exit code $LASTEXITCODE)" }
    if (Select-String -Quiet -SimpleMatch $out "$out\config8") { throw 'the list of the plugins holds the folder of this build' }
    [IO.File]::WriteAllText("$Work\try.dot", 'digraph g { a [label="Name"]; a -> b }')
    $drawn = (& "$out\dot.exe" -Txdot "$Work\try.dot") -join "`n"
    if ($LASTEXITCODE -ne 0 -or $drawn -notmatch '_draw_') { throw 'the copied dot draws nothing' }
}
finally
{
    $env:PATH, $env:GVBINDIR = $saved
}

$licenses = "$Package\licenses"
New-Item -ItemType Directory -Force $licenses | Out-Null
Copy-Item "$PSScriptRoot\licenses\graphviz.txt", "$PSScriptRoot\licenses\expat.txt" $licenses
if (-not (Test-Path "$licenses\zlib.txt")) { throw 'the text of zlib''s license is not in the package: run sqldrivers.ps1 first' }

Write-Output "== Graphviz $version is in the package: $([math]::Round((Get-ChildItem $out | Measure-Object Length -Sum).Sum / 1MB, 1)) MB"
