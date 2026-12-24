#!/bin/bash
# Builds TOra's .deb in a rootless podman container of Debian or Ubuntu,
# from the working tree this script is in (committed or not), or the one -s
# names.
#
#   build-deb.sh [-a ANTLR_DIR] [-o ORACLE_HOME [-x] [-c INSTANTCLIENT_ZIP]]
#                [-d OUT_DIR] [-r RELEASE] [-s SOURCE_TREE] [-C CACHE_DIR]
#                [-j JOBS] [-m MEMORY]
#
#   -a  directory holding antlr4-cpp-runtime-4.13.2-source.zip and
#       antlr-4.13.2-complete.jar from https://www.antlr.org/download/;
#       needed for Debian, whose ANTLR (4.9) is too old for TOra; both are
#       checked against the SHA-256 sums below
#   -o  Oracle client home or Instant Client SDK to build the Oracle provider
#       against, mounted read-only; without it there is no Oracle provider
#   -d  where the .deb files go (default: ./deb-out)
#   -r  trixie (Debian 13, the default), sid (Debian unstable), noble
#       (Ubuntu 24.04) or resolute (Ubuntu 26.04); the Ubuntu ones use their
#       own ANTLR runtime and have no Qt 6 qtermwidget. Each system names its
#       libraries its own way, so a package installs only on the system it
#       was built on, and carries it in its version (+deb13, +sid,
#       +ubuntu24.04, +ubuntu26.04).
#   -C  a compiler cache folder (ccache) shared by builds; default
#       ${XDG_CACHE_HOME:-~/.cache}/tora-packages/ccache, "none" for none
#   -j  compiler jobs (default: the number of processors); the largest
#       generated parser takes about 2.5 GB to compile
#   -m  memory limit of the build container, such as 12g (default none)
#   -s  the git tree to package (default: the one this script is in), for
#       example a worktree of a release tag
#
# For a build for testers only, never one given out publicly: Oracle's
# license does not allow passing these on freely.
#   -x  link Oracle's XML library (XDK) from the -o home, for XMLTYPE
#   -c  put this Oracle Instant Client zip (Basic or Basic Light, Linux
#       x64) in the package; its version gets "+instantclient"
set -euo pipefail

usage() { sed -n '2,38p' "$0"; exit 2; }
antlr= oci= out=$PWD/deb-out release=trixie xdk= iczip= source=
cache=${XDG_CACHE_HOME:-$HOME/.cache}/tora-packages/ccache
jobs=$(nproc) memory=
while getopts a:o:d:r:xc:s:C:j:m: opt; do
  case $opt in
    a) antlr=$(realpath "$OPTARG") ;;
    o) oci=$(realpath "$OPTARG") ;;
    d) out=$(realpath -m "$OPTARG") ;;
    r) release=$OPTARG ;;
    x) xdk=1 ;;
    c) iczip=$(realpath "$OPTARG") ;;
    s) source=$(realpath "$OPTARG") ;;
    C) cache=$OPTARG ;;
    j) jobs=$OPTARG ;;
    m) memory=$OPTARG ;;
    *) usage ;;
  esac
done
build=()
suffix=
case $release in
  noble|resolute)
    # the tool of the runtime's version, 4.10; SHA-256 of the jar whose SHA-1
    # matched the one Maven Central publishes
    if [[ $release == noble ]]; then base=24.04; else base=26.04; fi
    suffix=+ubuntu$base
    build=(--build-arg BASE=docker.io/library/ubuntu:$base --build-arg ANTLR=distro
           --build-arg ANTLR_VERSION=4.10
           --build-arg ANTLR_TOOL_SHA256=fb5cf682be74aafb6cf355b118bb5b2fa4a10abd4bc0a59fb7883f597ecc7201
           --build-arg TERMINAL=)
    profiles=pkg.tora.noterminal ;;
  trixie|sid)
    [[ -n $antlr ]] || usage
    # antlr.org publishes no sums: these are of the files as downloaded,
    # the jar's SHA-1 being the one Maven Central publishes
    (cd "$antlr" && sha256sum -c --quiet - <<'SUMS'
0ed13668906e86dbc0dcddf30fdee68c10203dea4e83852b4edb810821bee3c4  antlr4-cpp-runtime-4.13.2-source.zip
eae2dfa119a64327444672aff63e9ec35a20180dc5b8090b7a6ab85125df4d76  antlr-4.13.2-complete.jar
SUMS
    )
    build=(--build-arg BASE=docker.io/library/debian:$release)
    if [[ $release == trixie ]]; then suffix=+deb13; else suffix=+sid; fi
    # sid changes from day to day and keeps a library's name across a change
    # of its classes: build against today's sid, not a cached image of it
    [[ $release == sid ]] && build+=(--pull=always --no-cache)
    profiles= ;;
  *) usage ;;
esac
[[ -z $xdk && -z $iczip || -n $oci ]] || { echo "-x and -c need -o" >&2; exit 2; }

here=$(cd "$(dirname "$0")" && pwd)
top=$(git -C "${source:-$here}" rev-parse --show-toplevel)
image=tora-deb-build:$release
mkdir -p "$out"

tmp=$(mktemp -d)
trap 'rm -rf "$tmp"' EXIT
if [[ -z $antlr ]]; then
  antlr=$tmp/context
  mkdir "$antlr"
fi
podman build -t "$image" "${build[@]}" -f "$here/Containerfile" "$antlr"

# The sources as git sees them, tracked and new files, without build trees
mkdir "$tmp/src"
git -C "$top" ls-files -z --cached --others --exclude-standard \
  | tar -C "$top" --null -T - --ignore-failed-read -cf - | tar -xf - -C "$tmp/src"

# label=disable: no SELinux relabeling of the mounted directories (the
# Oracle home must not be relabeled)
args=(--rm --security-opt label=disable -v "$tmp/src:/src:ro" -v "$out:/out"
      -e DEB_BUILD_PROFILES="$profiles" -e TORA_SUFFIX="$suffix" -e TORA_JOBS="$jobs")
# a build over its limit fails; without one it can take all memory
[[ -n $memory ]] && args+=(--memory "$memory" --memory-swap "$memory")
if [[ $cache != none ]]; then
  # objects compiled before are taken from the cache: the path of the
  # sources is the same in every build
  mkdir -p "$cache"
  args+=(-v "$(realpath "$cache"):/ccache" -e CCACHE_DIR=/ccache -e CCACHE_BASEDIR=/build
         -e CMAKE_C_COMPILER_LAUNCHER=ccache -e CMAKE_CXX_COMPILER_LAUNCHER=ccache)
fi
[[ -n $oci ]] && args+=(-v "$oci:/oracle:ro" -e OCI_ROOT=/oracle)
[[ -n $xdk ]] && args+=(-e TORA_WITH_XDK=1)
if [[ -n $iczip ]]; then
  mkdir "$tmp/ic"
  unzip -q "$iczip" -d "$tmp/ic"
  icdir=$(cd "$tmp/ic" && echo instantclient_*)
  [[ -f $tmp/ic/$icdir/libclntsh.so ]] || { echo "no Instant Client in $iczip" >&2; exit 1; }
  args+=(-v "$tmp/ic:/ic:ro" -e TORA_INSTANTCLIENT="/ic/$icdir")
fi
podman run "${args[@]}" "$image" bash -ec '
  mkdir -p /build/tora && cp -a /src/. /build/tora/ && cd /build/tora
  if [ -n "$TORA_SUFFIX" ]; then
    sed -i "1s/^tora (\([^)]*\))/tora (\1$TORA_SUFFIX)/" debian/changelog
  fi
  if [ -n "${TORA_INSTANTCLIENT:-}" ]; then
    sed -i "1s/^tora (\([^)]*\))/tora (\1+instantclient)/" debian/changelog
  fi
  dpkg-buildpackage -b -us -uc -j"$TORA_JOBS"
  cp -v ../*.deb ../*.buildinfo ../*.changes /out/'
