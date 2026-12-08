# SPDX-License-Identifier: GPL-2.0-or-later
# Copyright (C) 2026 Mark Williams
#
# As a special exception, you have permission to link this program with the
# Oracle Client libraries and distribute executables, as long as you follow
# the requirements of the GNU GPL in regard to all of the software in the
# executable aside from Oracle client libraries.

# Makes TOra's two Windows installers from the folder the package step of
# utils/windows/build.ps1 (or of the CI job) put together:
#
#   powershell -ExecutionPolicy Bypass -File utils\windows\msi.ps1 -Package build-windows\package\tora
#
#   TOra-<version>-windows-x64.msi       for all users, into Program Files
#   TOra-<version>-windows-x64-user.msi  for the current user, no administrator
#
# Needs the WiX Toolset 6 as a .NET tool (dotnet tool install wix --version
# 6.0.2) with its UI and Firewall extensions (wix extension add -g
# WixToolset.UI.wixext/6.0.2 and WixToolset.Firewall.wixext/6.0.2); -Wix names
# wix.exe when it is not on the PATH. The installers are not signed.
#
# The installer for all users adds a Windows Firewall rule for the PL/SQL
# debugger (Domain and Private networks) unless its check box is unticked or
# it is run with TORA_FIREWALL_RULE=0; see tora.wxs.
#
# The version is the project's (CMakeLists.txt), with the number of commits
# since the last tag as the fourth part: Windows compares only the first three,
# so builds of one version replace each other, and the fourth tells them apart
# in Installed apps.

param(
    [Parameter(Mandatory = $true)][string]$Package,
    [string]$Output = '.',
    [string]$Wix = 'wix'
)

$ErrorActionPreference = 'Stop'
$Source = (Resolve-Path "$PSScriptRoot\..\..").Path
$Package = (Resolve-Path $Package).Path
if (-not (Test-Path "$Package\bin\tora.exe")) { throw "no bin\tora.exe in $Package" }
if (Get-ChildItem -Recurse $Package -Include oci.dll, oraociei*.dll, orannzsbb*.dll, oraons.dll)
{
    throw 'an Oracle file is in the package; the installers carry no Oracle client'
}

# The version
$cmake = Get-Content -Raw "$Source\CMakeLists.txt"
if ($cmake -notmatch '(?s)project\s*\(\s*\w+.*?VERSION\s+(\d+)\.(\d+)\.(\d+)') { throw 'no VERSION in CMakeLists.txt' }
$version = "$($matches[1]).$($matches[2]).$($matches[3])"
$suffix = if ($cmake -match 'set\s*\(\s*TORA_VERSION_SUFFIX\s+"([^"]*)"') { $matches[1] } else { '' }
$count = 0
$describe = (git -C $Source describe --tags --long --match 'v*' 2>$null)
if ($LASTEXITCODE -eq 0 -and $describe -match '-(\d+)-g[0-9a-f]+$') { $count = [int]$matches[1] }
if ($count -gt 65535) { throw "too many commits since the last tag for a version number: $count" }
$productVersion = "$version.$count"
$name = "TOra-$version$suffix" + $(if ($count) { ".$count" } else { '' })
# What Windows lists it as, the alpha with it: every 4.0.0 has the version 4.0.0.x
$shown = "TOra $version$suffix" + $(if ($count) { ".$count" } else { '' })
Write-Output "== version $productVersion ($name), listed as $shown"

# The license, shown before installing: COPYING as RTF
$work = Join-Path ([IO.Path]::GetTempPath()) "tora-msi-$PID"
New-Item -ItemType Directory -Force $work | Out-Null
try
{
    $rtf = New-Object Text.StringBuilder
    [void]$rtf.Append("{\rtf1\ansi\ansicpg1252\deff0{\fonttbl{\f0\fmodern Consolas;}}\f0\fs16`r`n")
    foreach ($line in Get-Content "$Source\COPYING" -Encoding UTF8)
    {
        $escaped = New-Object Text.StringBuilder
        foreach ($c in $line.ToCharArray())
        {
            if ($c -eq '\' -or $c -eq '{' -or $c -eq '}') { [void]$escaped.Append('\').Append($c) }
            elseif ([int]$c -gt 127) { [void]$escaped.Append("\u$([int]$c)?") }
            else { [void]$escaped.Append($c) }
        }
        [void]$rtf.Append($escaped.ToString()).Append("\par`r`n")
    }
    [void]$rtf.Append('}')
    [IO.File]::WriteAllText("$work\license.rtf", $rtf.ToString(), [Text.Encoding]::ASCII)

    New-Item -ItemType Directory -Force $Output | Out-Null
    $Output = (Resolve-Path $Output).Path
    foreach ($variant in @(
        @{ Scope = 'perMachine'; ProductName = $shown; File = "$name-windows-x64.msi" },
        @{ Scope = 'perUserOrMachine'; ProductName = "$shown (current user)"; File = "$name-windows-x64-user.msi" }))
    {
        $msi = Join-Path $Output $variant.File
        & $Wix build "$PSScriptRoot\tora.wxs" -arch x64 -ext WixToolset.UI.wixext -ext WixToolset.Firewall.wixext `
            -d "Scope=$($variant.Scope)" -d "ProductName=$($variant.ProductName)" -d "ProductVersion=$productVersion" `
            -d "PackageDir=$Package" -d "SourceDir=$Source" -d "LicenseRtf=$work\license.rtf" `
            -intermediatefolder "$work\obj-$($variant.Scope)" -o $msi
        if ($LASTEXITCODE -ne 0) { throw "wix build failed for $($variant.File)" }
        Remove-Item -Force -ErrorAction SilentlyContinue ($msi -replace '\.msi$', '.wixpdb')
        Write-Output "== $msi"
    }
}
finally
{
    Remove-Item -Recurse -Force -ErrorAction SilentlyContinue $work
}
