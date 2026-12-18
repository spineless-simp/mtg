#!/bin/bash
set -eu
src=$(dirname "$(realpath "$0")")
root=${XMAGE_ROOT:-/tmp/mtg-engine-p1}
export PATH="$root/usr/lib/jvm/java-27-openjdk/bin:$PATH"
export CLASSPATH=".:$root/xmage/mage-server/lib/*:$root/xmage/mage-server/plugins/*"
tmp=$(mktemp -d)
trap 'rm -rf -- "$tmp"' EXIT
cd "$tmp"
javac -d . "$src/Setup.java"
timeout 60 java -Xmx1g Setup "$@"
