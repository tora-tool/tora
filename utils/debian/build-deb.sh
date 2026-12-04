#!/bin/bash
# Builds TOra's .deb in a rootless podman container of Debian or Ubuntu,
# from the working tree this script is in (committed or not).
#
#   build-deb.sh [-a ANTLR_DIR] [-o ORACLE_HOME [-x] [-c INSTANTCLIENT_ZIP]]
#                [-d OUT_DIR] [-r RELEASE]
#
#   -a  directory holding antlr4-cpp-runtime-4.13.2-source.zip and
#       antlr-4.13.2-complete.jar from https://www.antlr.org/download/;
#       needed for Debian, whose ANTLR (4.9) is too old for TOra
#   -o  Oracle client home or Instant Client SDK to build the Oracle provider
#       against, mounted read-only; without it there is no Oracle provider
#   -d  where the .deb files go (default: ./deb-out)
#   -r  trixie (Debian 13, the default) or noble (Ubuntu 24.04, which uses
#       its own ANTLR runtime and has no Qt 6 qtermwidget)
#
# For a build for testers only, never one given out publicly: Oracle's
# license does not allow passing these on freely.
#   -x  link Oracle's XML library (XDK) from the -o home, for XMLTYPE
#   -c  put this Oracle Instant Client zip (Basic or Basic Light, Linux
#       x64) in the package; its version gets "+instantclient"
set -euo pipefail

usage() { sed -n '2,24p' "$0"; exit 2; }
antlr= oci= out=$PWD/deb-out release=trixie xdk= iczip=
while getopts a:o:d:r:xc: opt; do
  case $opt in
    a) antlr=$(realpath "$OPTARG") ;;
    o) oci=$(realpath "$OPTARG") ;;
    d) out=$(realpath -m "$OPTARG") ;;
    r) release=$OPTARG ;;
    x) xdk=1 ;;
    c) iczip=$(realpath "$OPTARG") ;;
    *) usage ;;
  esac
done
build=()
case $release in
  noble)
    # the tool of the runtime's version, 4.10; SHA-256 of the jar whose SHA-1
    # matched the one Maven Central publishes
    build=(--build-arg BASE=docker.io/library/ubuntu:24.04 --build-arg ANTLR=distro
           --build-arg ANTLR_VERSION=4.10
           --build-arg ANTLR_TOOL_SHA256=fb5cf682be74aafb6cf355b118bb5b2fa4a10abd4bc0a59fb7883f597ecc7201
           --build-arg TERMINAL=)
    profiles=pkg.tora.noterminal ;;
  *)
    [[ -n $antlr ]] || usage
    build=(--build-arg BASE=docker.io/library/debian:$release)
    profiles= ;;
esac
[[ -z $xdk && -z $iczip || -n $oci ]] || { echo "-x and -c need -o" >&2; exit 2; }

here=$(cd "$(dirname "$0")" && pwd)
top=$(git -C "$here" rev-parse --show-toplevel)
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
      -e DEB_BUILD_PROFILES="$profiles")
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
  if [ -n "${TORA_INSTANTCLIENT:-}" ]; then
    sed -i "1s/^tora (\([^)]*\))/tora (\1+instantclient)/" debian/changelog
  fi
  dpkg-buildpackage -b -us -uc -j"$(nproc)"
  cp -v ../*.deb ../*.buildinfo ../*.changes /out/'
