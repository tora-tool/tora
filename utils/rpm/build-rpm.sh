#!/bin/bash
# Builds TOra's rpm in a rootless podman container of Fedora, from the
# working tree this script is in (committed or not), or the one -s names.
#
#   build-rpm.sh [-r FEDORA_RELEASE] [-o ORACLE_HOME] [-d OUT_DIR]
#                [-s SOURCE_TREE] [-C CACHE_DIR] [-j JOBS] [-m MEMORY]
#
#   -r  the Fedora release to build on, such as 45 (the default) or 44; the
#       package installs on that release
#   -o  Oracle client home or Instant Client SDK to build the Oracle provider
#       against, mounted read-only (default: $ORACLE_HOME); nothing of it is
#       put in the package
#   -d  where the rpm files go (default: ./rpm-out)
#   -s  the git tree to package (default: the one this script is in), for
#       example a worktree of a release tag
#   -C  a compiler cache folder (ccache) shared by builds; default
#       ${XDG_CACHE_HOME:-~/.cache}/tora-packages/ccache, "none" for none
#   -j  compiler jobs (default: the number of processors); the largest
#       generated parser takes about 2.5 GB to compile
#   -m  memory limit of the build container, such as 12g (default none)
set -euo pipefail

usage() { sed -n '2,22p' "$0"; exit 2; }
release=45 oci=${ORACLE_HOME:-} out=$PWD/rpm-out source=
cache=${XDG_CACHE_HOME:-$HOME/.cache}/tora-packages/ccache
jobs=$(nproc) memory=
while getopts r:o:d:s:C:j:m: opt; do
  case $opt in
    r) release=$OPTARG ;;
    o) oci=$OPTARG ;;
    d) out=$(realpath -m "$OPTARG") ;;
    s) source=$(realpath "$OPTARG") ;;
    C) cache=$OPTARG ;;
    j) jobs=$OPTARG ;;
    m) memory=$OPTARG ;;
    *) usage ;;
  esac
done
[[ $release =~ ^[0-9]+$ ]] || usage
[[ -n $oci ]] || { echo "no Oracle client home: give -o or set ORACLE_HOME" >&2; exit 2; }
oci=$(realpath "$oci")

here=$(cd "$(dirname "$0")" && pwd)
top=$(git -C "${source:-$here}" rev-parse --show-toplevel)
spec=$top/rpm/tora.spec
version=$(awk '$2 == "tora_version" { print $3 }' "$spec")
suffix=$(awk '$2 == "tora_suffix" { print $3 }' "$spec")
name=tora-$version-$suffix
image=tora-rpm-build:$release
mkdir -p "$out"

tmp=$(mktemp -d)
trap 'rm -rf "$tmp"' EXIT
mkdir -p "$tmp/context" "$tmp/rpmbuild/SOURCES" "$tmp/rpmbuild/SPECS"
cp "$spec" "$tmp/context/tora.spec"
podman build -t "$image" --build-arg BASE=registry.fedoraproject.org/fedora:$release \
  -f "$here/Containerfile" "$tmp/context"

# The sources as git sees them, tracked and new files, without build trees
git -C "$top" ls-files -z --cached --others --exclude-standard \
  | tar -C "$top" --null -T - --ignore-failed-read --transform "s,^,$name/," -czf "$tmp/rpmbuild/SOURCES/$name.tar.gz"
cp "$spec" "$tmp/rpmbuild/SPECS/"

# label=disable: no SELinux relabeling of the mounted directories (the
# Oracle home must not be relabeled)
args=(--rm --security-opt label=disable -v "$tmp/rpmbuild:/root/rpmbuild" -v "$oci:/oracle:ro")
if [[ $cache != none ]]; then
  # objects compiled before are taken from the cache: the path of the
  # sources is the same in every build of a version
  mkdir -p "$cache"
  args+=(-v "$(realpath "$cache"):/ccache" -e CCACHE_DIR=/ccache -e CCACHE_BASEDIR=/root/rpmbuild
         -e CMAKE_C_COMPILER_LAUNCHER=ccache -e CMAKE_CXX_COMPILER_LAUNCHER=ccache)
fi
# a build over its limit fails; without one it can take all memory
[[ -n $memory ]] && args+=(--memory "$memory" --memory-swap "$memory")
podman run "${args[@]}" "$image" rpmbuild -bb /root/rpmbuild/SPECS/tora.spec --define "oracle_home /oracle" \
  --define "_smp_build_ncpus $jobs"
cp -v "$tmp"/rpmbuild/RPMS/*/*.rpm "$out/"
