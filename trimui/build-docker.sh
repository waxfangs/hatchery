#!/bin/sh
# Builds HATCHERY for the stock TrimUI system (ARM64), on an older Debian so it runs with the system's older libraries.
set -e
cd "$(dirname "$0")/.."
docker run --rm --platform linux/arm64 -v "$PWD":/src -w /src public.ecr.aws/docker/library/debian:bullseye sh -c '
  rm -f /etc/apt/sources.list.d/*
  try() {
    printf "%s\n" "$@" > /etc/apt/sources.list
    echo "--- trying: $*"
    apt-get -o Acquire::Check-Valid-Until=false update -qq &&
    apt-get install -y -qq gcc make libsdl2-dev libmbedtls-dev ca-certificates >/dev/null
  }
  try "deb http://deb.debian.org/debian bullseye main" "deb http://archive.debian.org/debian-security bullseye-security main" ||
  try "deb http://archive.debian.org/debian bullseye main" "deb http://archive.debian.org/debian-security bullseye-security main" ||
  try "deb http://deb.debian.org/debian bullseye main" "deb http://deb.debian.org/debian-security bullseye-security main" ||
  { echo "no working package source for bullseye"; exit 1; }
  make clean && make trimui TLS=1 && make getall TLS=1 &&
  cp /usr/share/doc/libmbedtls-dev/copyright dist/Apps/HATCHERY/licenses/MbedTLS.txt &&
  cd dist/Apps/HATCHERY && { SDL_VIDEODRIVER=dummy timeout -s TERM 8 ./hatchery || true; }'   # does it open?
echo
echo "Done: dist/Apps"
