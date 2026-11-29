#!/bin/bash
# Builds TOra's .deb in a rootless podman container of Debian, from the
# working tree this script is in (committed or not).
#
#   build-deb.sh -a ANTLR_DIR [-o ORACLE_HOME [-x] [-c INSTANTCLIENT_ZIP]]
#                [-d OUT_DIR] [-r RELEASE]
#
#   -a  directory holding antlr4-cpp-runtime-4.13.2-source.zip and
#       antlr-4.13.2-complete.jar from https://www.antlr.org/download/
#   -o  Oracle client home or Instant Client SDK to build the Oracle provider
#       against, mounted read-only; without it there is no Oracle provider
#   -d  where the .deb files go (default: ./deb-out)
#   -r  Debian release (default: trixie)
#
# For a build for testers only, never one given out publicly: Oracle's
# license does not allow passing these on freely.
#   -x  link Oracle's XML library (XDK) from the -o home, for XMLTYPE
#   -c  put this Oracle Instant Client zip (Basic or Basic Light, Linux
#       x64) in the package; its version gets "+instantclient"
set -euo pipefail

usage() { sed -n '2,22p' "$0"; exit 2; }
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
[[ -n $antlr ]] || usage
[[ -z $xdk && -z $iczip || -n $oci ]] || { echo "-x and -c need -o" >&2; exit 2; }

here=$(cd "$(dirname "$0")" && pwd)
top=$(git -C "$here" rev-parse --show-toplevel)
image=tora-deb-build:$release
mkdir -p "$out"

podman build -t "$image" --build-arg DEBIAN_RELEASE="$release" -f "$here/Containerfile" "$antlr"

tmp=$(mktemp -d)
trap 'rm -rf "$tmp"' EXIT
# The sources as git sees them, tracked and new files, without build trees
mkdir "$tmp/src"
git -C "$top" ls-files -z --cached --others --exclude-standard \
  | tar -C "$top" --null -T - --ignore-failed-read -cf - | tar -xf - -C "$tmp/src"

# label=disable: no SELinux relabeling of the mounted directories (the
# Oracle home must not be relabeled)
args=(--rm --security-opt label=disable -v "$tmp/src:/src:ro" -v "$out:/out")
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
