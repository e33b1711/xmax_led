#!/usr/bin/env bash
# Sichert den aktuellen Stand nach versionen/vN_DATUM[_notiz]/
# Aufruf: tools/sichern.sh [notiz]
set -euo pipefail
cd "$(dirname "$0")/.."
mkdir -p versionen
n=1
while compgen -G "versionen/v${n}_*" >/dev/null; do n=$((n+1)); done
notiz="${1:-}"; notiz="${notiz//[^[:alnum:]-]/-}"
ziel="versionen/v${n}_$(date +%F)${notiz:+_$notiz}"
mkdir "$ziel"
cp -a index.html README.md tools druck renderings "$ziel/"
echo "$ziel"
