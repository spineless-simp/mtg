#!/bin/bash
set -eu
src=$(dirname "$(realpath "$0")")
zip=$(realpath "$1")
echo "b6f5d182aafd40e531e05647a15245456ff9e7e3d5ef684cd946af397150f191  $zip" | sha256sum -c -
temp=$(mktemp -d)
trap 'rm -rf -- "$temp"' EXIT
cd "$temp"
unzip -q "$zip" 'xmage/mage-server/lib/*' 'xmage/mage-server/plugins/*'
export CLASSPATH='.:xmage/mage-server/lib/*:xmage/mage-server/plugins/*'
javac -d . "$src/Probe.java"
timeout 15 java Probe
