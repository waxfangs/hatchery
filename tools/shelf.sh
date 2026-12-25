#!/bin/sh
# lays out what the Brick fetches: sh tools/shelf.sh firmwares app-binary version shelf-folder
# index.txt, and every file under its fingerprint. Older files stay, for a Brick holding a slightly older index.
set -e
FW=$1; APP=$2; V=$3; OUT=$4
mkdir -p "$OUT/files"
put() { S=$(sha256sum "$1" | cut -d' ' -f1); cp "$1" "$OUT/files/$S"; }
{
    echo "HATCHERY 1"
    put "$APP"; echo "app $V $(stat -c %s "$APP") $S"
    for f in "$FW"/*/*; do
        case "$f" in */STOCK/*.bin|*JT-4000_INTFLASH*) echo "Behringer's file doesn't go online: $f" >&2; exit 1;; esac
        put "$f"; echo "file $(stat -c %s "$f") $S ${f#"$FW"/}"
    done
} > "$OUT/index.new"
mv "$OUT/index.new" "$OUT/index.txt"
