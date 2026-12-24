#!/usr/bin/env bash
# Build the firmware in Docker. Results: dist/firmware.bin (whole image for address 0x0)
# and dist/app.bin (the application alone, for address 0x20000).
# BUILD_HOST=<ssh host> builds on that computer instead, in its BUILD_DIR
# (workspace/ws185b-firmware in the home folder). Other files in that folder are deleted.
set -euo pipefail
cd "$(dirname "$0")/.."

image="espressif/idf:v5.5.4@sha256:b9f2d6ea1c19e0c9f7959bdb74a9e3c775642f9d0f3b841937c5fa3363db892b"
# The version goes into the remote shell, so accept only plain numbers. Settings shows it without
# the commit, which is left out when a source archive without git is built.
version="$(cat version.txt)"
if [[ ! "$version" =~ ^[0-9]+\.[0-9]+\.[0-9]+$ ]]; then
  echo "version.txt must hold a version such as 1.2.0" >&2
  exit 1
fi
# Tags are excluded: their names would reach the remote shell.
commit="$(git describe --always --dirty --exclude='*' 2>/dev/null || true)"
version="$version${commit:++$commit}"

# sdkconfig is regenerated so that sdkconfig.defaults stays the only source of settings.
# \$ is expanded by the shell that starts Docker.
build="docker run --rm -u \$(id -u):\$(id -g) -e HOME=/tmp -e IDF_CCACHE_ENABLE=1 \
  -e CCACHE_DIR=/project/.ccache -v \"\$PWD:/project\" -w /project $image \
  bash -c 'rm -f sdkconfig && idf.py -DIDF_TARGET=esp32s3 -DPROJECT_VER=$version build \
  && idf.py merge-bin -o firmware.bin && idf.py size'"

mkdir -p dist
if [[ -z "${BUILD_HOST:-}" ]]; then
  bash -c "$build"
  cp build/firmware.bin dist/firmware.bin
  cp build/01_factory.bin dist/app.bin
else
  dir="${BUILD_DIR:-workspace/ws185b-firmware}"
  # rsync --delete empties this directory, so accept only a plain path below the remote home.
  part='[A-Za-z0-9_][A-Za-z0-9._-]*'
  if [[ ! "$dir" =~ ^$part(/$part)+$ ]]; then
    echo "BUILD_DIR must be a relative path such as workspace/name (A-Za-z0-9._-, no leading dot or dash): $dir" >&2
    exit 1
  fi
  ssh "$BUILD_HOST" "mkdir -p '$dir'"
  # Changed files get a fresh time: with their own, older one ninja would keep stale objects.
  rsync -a --no-times --checksum --delete --exclude=/.git --exclude=/build --exclude=/dist --exclude=/managed_components \
    --exclude=/sdkconfig --exclude=/sdkconfig.old --exclude=/.ccache ./ "$BUILD_HOST:$dir/"
  ssh "$BUILD_HOST" "cd '$dir' && $build"
  rsync -a "$BUILD_HOST:$dir/build/firmware.bin" dist/firmware.bin
  rsync -a "$BUILD_HOST:$dir/build/01_factory.bin" dist/app.bin
  rsync -a "$BUILD_HOST:$dir/dependencies.lock" dependencies.lock
fi
cd dist
if command -v sha256sum >/dev/null; then sums=(sha256sum); else sums=(shasum -a 256); fi
"${sums[@]}" firmware.bin app.bin | tee SHA256SUMS
