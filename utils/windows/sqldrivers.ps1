# SPDX-License-Identifier: GPL-2.0-or-later
# Copyright (C) 2026 Mark Williams
#
# As a special exception, you have permission to link this program with the
# Oracle Client libraries and distribute executables, as long as you follow
# the requirements of the GNU GPL in regard to all of the software in the
# executable aside from Oracle client libraries.

# Puts into a Windows package of TOra what it needs to reach MySQL, MariaDB
# and PostgreSQL, so that those work as installed, with nothing to add:
#
#   - Qt's MySQL driver (qsqlmysql.dll). Qt's own packages for Windows do
#     not carry it, so it is built here from the sources of the same Qt,
#     against MariaDB Connector/C (LGPL 2.1 or later), with the library
#     and its plugins: the ways to log in, caching_sha2_password among them.
#   - PostgreSQL's client library (libpq.dll, PostgreSQL License) with what
#     it needs, for Qt's PostgreSQL driver, which Qt's packages do carry.
#
# And, as it comes from vcpkg too, libxlsxwriter (BSD 2-clause, with minizip
# and zlib) for the Excel workbooks of the export, when it was installed.
#
# They all come from vcpkg. Called by build.ps1 and by the Windows job
# of .github/workflows/build.yml, after windeployqt, from a shell that has
# the compiler's environment:
#
#   sqldrivers.ps1 -Qt C:\Qt\6.10.3\msvc2022_64 -Vcpkg C:\vcpkg -Work C:\work\sqldrivers -Package package\tora

param(
    [Parameter(Mandatory)][string]$Qt,
    [Parameter(Mandatory)][string]$Vcpkg,
    [Parameter(Mandatory)][string]$Work,
    [Parameter(Mandatory)][string]$Package,
    [string]$Triplet = 'x64-windows'
)

$ErrorActionPreference = 'Stop'
$ProgressPreference = 'SilentlyContinue'

function Run([string]$what, [scriptblock]$block)
{
    Write-Output "== $what"
    & $block
    if ($LASTEXITCODE -ne 0) { throw "$what failed (exit code $LASTEXITCODE)" }
}

Run 'MariaDB Connector/C and libpq' { & "$Vcpkg\vcpkg.exe" install "libmariadb:$Triplet" "libpq:$Triplet" --disable-metrics }
$installed = "$Vcpkg\installed\$Triplet"
foreach ($needed in "$installed\bin\libmariadb.dll", "$installed\bin\libpq.dll", "$installed\include\mysql\mysql.h")
{
    if (-not (Test-Path $needed)) { throw "missing after vcpkg: $needed" }
}

# The driver, built once for a version of Qt and kept
$version = (& "$Qt\bin\qmake.exe" -query QT_VERSION).Trim()
$driver = "$Work\qsqlmysql-$version\qsqlmysql.dll"
if (-not (Test-Path $driver))
{
    $source = "$Work\qtbase-$version"
    if (-not (Test-Path "$source\src\plugins\sqldrivers\CMakeLists.txt"))
    {
        New-Item -ItemType Directory -Force $Work | Out-Null
        $minor = $version -replace '\.\d+$', ''
        $name = "qtbase-everywhere-src-$version"
        Run 'Qt sources: download' { curl.exe -fsSL -o "$Work\$name.zip" "https://download.qt.io/archive/qt/$minor/$version/submodules/$name.zip" }
        # only the drivers: the whole of qtbase is some 30,000 files
        Run 'Qt sources: unpack' { tar -xf "$Work\$name.zip" -C $Work "$name/src/plugins/sqldrivers" }
        if (Test-Path $source) { Remove-Item -Recurse -Force $source }
        Rename-Item "$Work\$name" $source
        Remove-Item -Force "$Work\$name.zip"
    }
    $build = "$Work\build-$version"
    if (Test-Path $build) { Remove-Item -Recurse -Force $build }
    Run 'MySQL driver: configure' {
        & "$Qt\bin\qt-cmake.bat" -G Ninja -S "$source\src\plugins\sqldrivers" -B $build -DCMAKE_BUILD_TYPE=Release `
            "-DCMAKE_INSTALL_PREFIX=$build\install" `
            "-DMySQL_INCLUDE_DIR=$installed\include\mysql" "-DMySQL_LIBRARY=$installed\lib\libmariadb.lib" `
            -DFEATURE_sql_mysql=ON -DFEATURE_sql_psql=OFF -DFEATURE_sql_odbc=OFF -DFEATURE_sql_sqlite=OFF `
            -DFEATURE_sql_oci=OFF -DFEATURE_sql_db2=OFF -DFEATURE_sql_ibase=OFF -DFEATURE_sql_mimer=OFF
    }
    Run 'MySQL driver: build' { cmake --build $build }
    $built = Get-ChildItem -Recurse $build -Filter qsqlmysql.dll | Select-Object -First 1
    if (-not $built) { throw 'the build made no qsqlmysql.dll' }
    New-Item -ItemType Directory -Force (Split-Path $driver) | Out-Null
    Copy-Item $built.FullName $driver
}

# Into the package: the driver beside Qt's others, the libraries beside
# tora.exe, the plugins of Connector/C where TOra tells it to look
# (connection/toqmysqlprovider.cpp)
$bin = "$Package\bin"
if (-not (Test-Path "$bin\sqldrivers\qsqlpsql.dll")) { throw "no qsqlpsql.dll in $bin\sqldrivers: run windeployqt first" }
Copy-Item $driver "$bin\sqldrivers\"

# a library and, through dumpbin, every library of vcpkg's it names
function Deploy([string]$dll)
{
    if (Test-Path "$bin\$dll") { return }
    Copy-Item "$installed\bin\$dll" "$bin\"
    foreach ($line in (& dumpbin /nologo /dependents "$installed\bin\$dll"))
    {
        $name = $line.Trim()
        if ($name -match '\.dll$' -and (Test-Path "$installed\bin\$name")) { Deploy $name }
    }
}
Deploy 'libmariadb.dll'
Deploy 'libpq.dll'
if (Test-Path "$installed\bin\xlsxwriter.dll") { Deploy 'xlsxwriter.dll' }
# and what tora.exe itself names of vcpkg's: zlib, for the workbooks the import reads,
# and SQLite, for the work copy of an assisted import
foreach ($line in (& dumpbin /nologo /dependents "$bin\tora.exe"))
{
    $name = $line.Trim()
    if ($name -match '\.dll$' -and (Test-Path "$installed\bin\$name")) { Deploy $name }
}

$plugins = "$installed\plugins\libmariadb"
if (Test-Path $plugins)
{
    New-Item -ItemType Directory -Force "$Package\lib\tora\mariadb" | Out-Null
    foreach ($plugin in Get-ChildItem $plugins -Filter *.dll)
    {
        Copy-Item $plugin.FullName "$Package\lib\tora\mariadb\"
        foreach ($line in (& dumpbin /nologo /dependents $plugin.FullName))
        {
            $name = $line.Trim()
            if ($name -match '\.dll$' -and (Test-Path "$installed\bin\$name")) { Deploy $name }
        }
    }
}

# The texts of the licenses, as vcpkg keeps them
$licenses = "$Package\licenses"
New-Item -ItemType Directory -Force $licenses | Out-Null
# of each library that went into the package
$ports = [ordered]@{ libmariadb = 'libmariadb.dll'; libpq = 'libpq.dll'; openssl = 'libssl-3-x64.dll'; zlib = 'libz.dll'; lz4 = 'lz4.dll'; zstd = 'zstd.dll'; libxlsxwriter = 'xlsxwriter.dll'; minizip = 'libminizip.dll'; sqlite3 = 'sqlite3.dll' }
foreach ($port in $ports.Keys)
{
    $text = "$installed\share\$port\copyright"
    if ((Test-Path "$bin\$($ports[$port])") -and (Test-Path $text)) { Copy-Item $text "$licenses\$port.txt" }
}

Write-Output '== MySQL, MariaDB and PostgreSQL drivers are in the package:'
Get-ChildItem "$bin\sqldrivers\qsqlmysql.dll", "$bin\sqldrivers\qsqlpsql.dll", "$bin\libmariadb.dll", "$bin\libpq.dll" | Select-Object Name, Length
