#!/usr/bin/env bash
# Regenerate the UI fonts with the Polish and Western European letters in components/app_support/fonts.
# Run by hand after an LVGL update; not part of the build. The generator runs in a
# throwaway container and reads the sources of the LVGL managed component that
# scripts/build.sh leaves behind. BUILD_HOST and BUILD_DIR as in scripts/build.sh.
set -euo pipefail
cd "$(dirname "$0")/.."

if [[ -z "${BUILD_HOST:-}" ]]; then
  # \$ is expanded by the shell that runs the command.
  project="\$PWD"
  work="\$PWD/build/fonts"
  from="$PWD/build/fonts"
  run=(bash -c)
else
  dir="${BUILD_DIR:-workspace/ws185b-firmware}"
  # Outside the build directory: scripts/build.sh runs rsync --delete there.
  project="\$HOME/$dir"
  work="\$HOME/$dir-fonts"
  from="$BUILD_HOST:$dir-fonts"
  run=(ssh "$BUILD_HOST")
fi
sources="$project/managed_components/lvgl__lvgl/scripts/built_in_font"
image="node:24.21.0-bookworm-slim@sha256:2fe369e969550cde8e867afc3fe370b260140cab4a23d467074295b42163d553"

# Docker would create a missing source folder itself, owned by root.
if ! "${run[@]}" "test -d \"$sources\""; then
  echo "LVGL is not there yet; run scripts/build.sh first." >&2
  exit 1
fi
"${run[@]}" "mkdir -p \"$work\" && docker run --rm -i -u \$(id -u):\$(id -g) -e HOME=/tmp \
  -v \"$sources:/src:ro\" -v \"$work:/out\" -w /out $image bash -s" <<'CONTAINER'
set -euo pipefail

ttf=/src/Montserrat-Medium.ttf
echo "421f26b23e2be6b98373d32acd3cb2897b154d4bf0a77d26534ce476e4cbed53  $ttf" | sha256sum --check --quiet

# The letters and quotation marks of Spanish, French, German and Portuguese (with the Polish
# O acute), then the other Polish letters.
letters=0xA1,0xAB,0xBB,0xBF,0xC0-0xFF,0x152-0x153,0x178
letters+=,0x104-0x107,0x118-0x119,0x141-0x144,0x15A-0x15B,0x179-0x17C

# generate NAME SIZE RANGES FALLBACK LINE_HEIGHT BASE_LINE [OPTION...]
# The generator derives the line metrics from the glyphs in the file. They are
# replaced with those of the fallback font, so that no label moves.
generate() {
  local name=$1 size=$2 ranges=$3 fallback=$4 line_height=$5 base_line=$6
  shift 6
  npx --yes lv_font_conv@1.5.3 --no-compress --no-prefilter --bpp 4 --size "$size" \
    --font "$ttf" -r "$ranges" "$@" \
    --format lvgl --lv-include lvgl.h --lv-font-name "$name" --lv-fallback "$fallback" -o "$name.c"
  sed -i -e "s/\(\.line_height = \)[0-9]*,/\1$line_height,/" \
    -e "s/\(\.base_line = \)[0-9]*,/\1$base_line,/" \
    -e '${/^$/d}' "$name.c"
  grep -q "\.line_height = $line_height," "$name.c"
  grep -q "\.base_line = $base_line," "$name.c"
}

# These letters only; everything else comes from the built-in Montserrat.
while read -r size line_height base_line; do
  generate "ui_font_$size" "$size" "$letters" "lv_font_montserrat_$size" "$line_height" "$base_line" --no-kerning
done <<'SIZES'
12 15 3
14 16 3
16 18 3
18 21 4
20 22 4
22 24 4
24 27 5
SIZES

# Network names and music titles: the whole Latin part from Montserrat, Chinese from the fallback.
# The fallback has no degree sign and no bullet, so those come from Montserrat too.
generate ui_font_cjk_16 16 "0x20-0x7E,0xB0,0x2022,$letters" lv_font_source_han_sans_sc_16_cjk 20 5 --force-fast-kern-format

cp /src/font_license/Montserrat/OFL.txt OFL-Montserrat.txt
CONTAINER

mkdir -p components/app_support/fonts
rsync -a --include='ui_font_*.c' --include=OFL-Montserrat.txt --exclude='*' "$from/" components/app_support/fonts/
