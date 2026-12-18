#!/bin/bash
# Builds TOra's Linux packages for every supported system at once, each in
# a podman container of its own system, and gathers them under names that
# say which system each is for.
#
#   packages.sh -a ANTLR_DIR -o ORACLE_HOME [-d OUT_DIR] [-s SOURCE_TREE]
#               [-C CACHE_DIR] [-j JOBS] [TARGET...]
#
#   TARGET  ubuntu24.04 ubuntu26.04 debian13 debian-sid fedora44 fedora45
#           (all of them by default); debian-sid is best effort, since sid
#           changes from day to day
#   -a      the ANTLR 4.13.2 downloads Debian needs (see utils/debian/build-deb.sh)
#   -o      Oracle client home or Instant Client SDK for the Oracle provider
#   -d      output folder (default ./packages): a folder and a log per
#           target, and release/ with the packages named for a release page
#   -s      the git tree to package (default: the one this script is in)
#   -C      compiler cache folder shared by the builds (see build-deb.sh)
#   -j      compiler jobs of each build (default 6). Each build gets a
#           container memory limit of 2.5 GB a job (the largest generated
#           parser takes that much) plus 1 GB, and as many builds run at
#           once as fit in 80% of the memory available when this starts;
#           the others wait. A build over its limit fails instead of
#           stalling the machine.
#
# Each package installs only on the system it was built on.
# utils/linux/test-package.sh tests one installed.
set -uo pipefail

usage() { sed -n '2,26p' "$0"; exit 2; }
antlr= oci= out=$PWD/packages source= cache= jobs=6
while getopts a:o:d:s:C:j: opt; do
  case $opt in
    a) antlr=$(realpath "$OPTARG") ;;
    o) oci=$(realpath "$OPTARG") ;;
    d) out=$(realpath -m "$OPTARG") ;;
    s) source=$(realpath "$OPTARG") ;;
    C) cache=$OPTARG ;;
    j) jobs=$OPTARG ;;
    *) usage ;;
  esac
done
shift $((OPTIND - 1))
[[ -n $antlr && -n $oci ]] || usage
targets=("$@")
[[ ${#targets[@]} -gt 0 ]] || targets=(ubuntu24.04 ubuntu26.04 debian13 debian-sid fedora44 fedora45)

here=$(cd "$(dirname "$0")/.." && pwd)
common=(-o "$oci")
[[ -n $source ]] && common+=(-s "$source")
[[ -n $cache ]] && common+=(-C "$cache")

[[ $jobs =~ ^[1-9][0-9]*$ ]] || usage
memory=$(( jobs * 2560 + 1024 ))                                              # MiB
available=$(awk '/^MemAvailable:/ { print int($2 / 1024) }' /proc/meminfo)   # MiB
at_once=$(( available * 8 / 10 / memory ))
(( at_once > ${#targets[@]} )) && at_once=${#targets[@]}
(( at_once < 1 )) && { echo "too little memory for one build of $jobs jobs (${available} MiB available): give a smaller -j" >&2; exit 2; }
echo "${#targets[@]} builds, $at_once at once, $jobs jobs and ${memory} MiB each"
common+=(-j "$jobs" -m "${memory}m")
mkdir -p "$out/release"

build() {
  local target=$1 dir=$out/$1
  rm -rf "$dir"
  case $target in
    ubuntu24.04) "$here/debian/build-deb.sh" -r noble "${common[@]}" -d "$dir" ;;
    ubuntu26.04) "$here/debian/build-deb.sh" -r resolute "${common[@]}" -d "$dir" ;;
    debian13)    "$here/debian/build-deb.sh" -r trixie -a "$antlr" "${common[@]}" -d "$dir" ;;
    debian-sid)  "$here/debian/build-deb.sh" -r sid -a "$antlr" "${common[@]}" -d "$dir" ;;
    fedora*)     "$here/rpm/build-rpm.sh" -r "${target#fedora}" "${common[@]}" -d "$dir" ;;
    *) echo "unknown target $target" >&2; return 2 ;;
  esac
}

running=0
for target in "${targets[@]}"; do
  if (( running >= at_once )); then wait -n; running=$((running - 1)); fi
  ( start=$SECONDS
    if build "$target" > "$out/$target.log" 2>&1; then
      echo "$target: built in $((SECONDS - start)) s"
    else
      echo "$target: FAILED after $((SECONDS - start)) s, see $out/$target.log"
    fi ) &
  running=$((running + 1))
done
wait

# Release names: the system in the name, "~" written "." as GitHub would
for target in "${targets[@]}"; do
  case $target in
    fedora*)
      for f in "$out/$target"/tora-[0-9]*.rpm; do
        [[ -e $f ]] && cp "$f" "$out/release/"
      done ;;
    *)
      for f in "$out/$target"/tora_*_amd64.deb; do
        [[ -e $f ]] || continue
        version=$(basename "$f" _amd64.deb); version=${version#tora_}; version=${version%%+*}
        cp "$f" "$out/release/tora_${version//\~/.}_${target}_amd64.deb"
      done ;;
  esac
done
ls -l "$out/release"
