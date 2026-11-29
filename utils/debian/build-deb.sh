#!/bin/bash
# Builds TOra's .deb in a rootless podman container of Debian, from the
# working tree this script is in (committed or not).
#
#   build-deb.sh -a ANTLR_DIR [-o ORACLE_HOME] [-d OUT_DIR] [-r RELEASE]
#
#   -a  directory holding antlr4-cpp-runtime-4.13.2-source.zip and
#       antlr-4.13.2-complete.jar from https://www.antlr.org/download/
#   -o  Oracle client home or Instant Client SDK to build the Oracle provider
#       against, mounted read-only; without it there is no Oracle provider
#   -d  where the .deb files go (default: ./deb-out)
#   -r  Debian release (default: trixie)
set -euo pipefail

antlr= oci= out=$PWD/deb-out release=trixie
while getopts a:o:d:r: opt; do
  case $opt in
    a) antlr=$(realpath "$OPTARG") ;;
    o) oci=$(realpath "$OPTARG") ;;
    d) out=$(realpath -m "$OPTARG") ;;
    r) release=$OPTARG ;;
    *) sed -n '2,15p' "$0"; exit 2 ;;
  esac
done
[[ -n $antlr ]] || { sed -n '2,15p' "$0"; exit 2; }

here=$(cd "$(dirname "$0")" && pwd)
top=$(git -C "$here" rev-parse --show-toplevel)
image=tora-deb-build:$release
mkdir -p "$out"

podman build -t "$image" --build-arg DEBIAN_RELEASE="$release" -f "$here/Containerfile" "$antlr"

# The sources as git sees them, tracked and new files, without build trees
src=$(mktemp -d)
trap 'rm -rf "$src"' EXIT
git -C "$top" ls-files -z --cached --others --exclude-standard \
  | tar -C "$top" --null -T - --ignore-failed-read -cf - | tar -xf - -C "$src"

# label=disable: no SELinux relabeling of the mounted directories (the
# Oracle home must not be relabeled)
args=(--rm --security-opt label=disable -v "$src:/src:ro" -v "$out:/out")
[[ -n $oci ]] && args+=(-v "$oci:/oracle:ro" -e OCI_ROOT=/oracle)
podman run "${args[@]}" "$image" bash -ec '
  mkdir -p /build/tora && cp -a /src/. /build/tora/ && cd /build/tora
  dpkg-buildpackage -b -us -uc -j"$(nproc)"
  cp -v ../*.deb ../*.buildinfo ../*.changes /out/'
