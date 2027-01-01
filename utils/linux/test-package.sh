#!/bin/bash
# Installs a TOra package in a clean podman container of the system it was
# built for and runs the smoke test from the installed copy.
#
#   test-package.sh [-o ORACLE_HOME | -i INSTANTCLIENT_ZIP] [-x NAMES] PACKAGE [mysql|postgres]
#
#   PACKAGE  a file named as utils/linux/packages.sh names them: the system
#            is read from the name (_ubuntu24.04_, _debian13_, .fc45. ...)
#   -o       an Oracle client home, mounted read-only and set as ORACLE_HOME
#   -i       an Instant Client zip, unpacked into ~/oracle in the container,
#            as a user would: no ORACLE_HOME, no link in a system folder
#   -x       packages of the system installed beside TOra's, by their names
#            there (a second client library, say: -x libmariadb3)
#
# The logins come from the environment, as for utils/smoke-test.sh
# (TORA_TEST_*); they are passed to the container by name and never
# printed. Other TORA_ variables (TORA_SMOKE_ONLY ...) are passed too. The
# container uses the host's network, so the test servers are reached as
# from the host. Its output is printed; the exit status is the smoke test's.
set -uo pipefail

usage() { sed -n '2,20p' "$0"; exit 2; }
oci= zip= beside=
while getopts o:i:x: opt; do
  case $opt in
    o) oci=$(realpath "$OPTARG") ;;
    i) zip=$(realpath "$OPTARG") ;;
    x) beside=$OPTARG ;;
    *) usage ;;
  esac
done
shift $((OPTIND - 1))
[[ $# -ge 1 && -f $1 ]] || usage
package=$(realpath "$1"); mode=${2:-}
file=$(basename "$package")
case $file in
  *_ubuntu24.04_*)  image=docker.io/library/ubuntu:24.04 ;;
  *_ubuntu26.04_*)  image=docker.io/library/ubuntu:26.04 ;;
  *_debian13_*)     image=docker.io/library/debian:trixie ;;
  *_debian-sid_*)   image=docker.io/library/debian:sid ;;
  *.fc[0-9][0-9].*) release=${file##*.fc}; image=registry.fedoraproject.org/fedora:${release%%.*} ;;
  *) echo "the system cannot be read from the name $file" >&2; exit 2 ;;
esac
case $file in
  *.deb) install="apt-get update -qq && DEBIAN_FRONTEND=noninteractive apt-get install -y -qq /pkg/$file unzip $beside" ;;
  *.rpm) install="dnf -y -q install /pkg/$file unzip $beside" ;;
esac

here=$(cd "$(dirname "$0")/.." && pwd)
name=tora-test-$$
args=(-d --name "$name" --network host --security-opt label=disable
      -v "$(dirname "$package")":/pkg:ro -v "$here/smoke-test.sh":/smoke-test.sh:ro)
[[ -n $oci ]] && args+=(-v "$oci:$oci:ro")
[[ -n $zip ]] && args+=(-v "$(dirname "$zip")":/ic:ro)
trap 'podman rm -f "$name" >/dev/null 2>&1' EXIT
podman run "${args[@]}" "$image" sleep infinity >/dev/null || exit 1
podman exec "$name" sh -c "$install" > /dev/null || { echo "$file: installing failed"; exit 1; }
if [[ -n $zip ]]; then
  podman exec "$name" sh -c "mkdir -p /root/oracle && unzip -q /ic/$(basename "$zip") -d /root/oracle" || exit 1
fi
podman exec "$name" sh -c 'tora --version 2>&1 | head -1'

env=()
for variable in $(compgen -e | grep '^TORA_'); do
  env+=(-e "$variable")
done
[[ -n $oci ]] && env+=(-e ORACLE_HOME="$oci")
podman exec "${env[@]}" "$name" sh /smoke-test.sh $mode /usr/bin/tora
