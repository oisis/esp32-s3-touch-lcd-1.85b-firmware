#!/usr/bin/env bash
# Builds and runs the tests of the plain-C modules on this computer.
set -euo pipefail

root=$(cd "$(dirname "$0")/.." && pwd)
build=$(mktemp -d)
trap 'rm -r "$build"' EXIT

flags=(-std=c11 -Wall -Wextra -Werror -fno-sanitize-recover=all)

# Some toolchains ship an AddressSanitizer that aborts even an empty program
# (old Apple clang on a newer macOS).
echo 'int main(void) { return 0; }' > "$build/probe.c"
if { cc -fsanitize=address "$build/probe.c" -o "$build/probe" && "$build/probe"; } >/dev/null 2>&1; then
    flags+=(-fsanitize=address,undefined)
else
    echo "WARNING: AddressSanitizer does not work with this cc; running with UBSan only" >&2
    flags+=(-fsanitize=undefined)
fi

# Further arguments are more source files of the module.
run() {
    local name=$1 source_dir=$2
    shift 2
    cc "${flags[@]}" -I "$root/$source_dir" \
        "$root/tests/host/test_$name.c" "$root/$source_dir/$name.c" "$@" -o "$build/$name" -lm
    "$build/$name"
}

run wifi_keymap components/Settings
run wifi_rules components/network_service
run tailscale_rules components/tailscale_service
run time_line components/network_service
run ui_text components/app_support
run regions components/network_service
run wallpaper_rules components/app_support
run standby_rules components/app_support "$root/components/app_support/eyes.c"
run eyes components/app_support
run drum_rules components/app_support
run usb_disk_rules components/usb_disk
run ams_parse components/Remote

# The weather parser needs cJSON, which comes with ESP-IDF and is not part of this repository.
if [ -n "${CJSON_DIR:-}" ]; then
    # Its own flags are ESP-IDF's business, so only the module and its test are built with ours.
    cc -std=c11 -c "$CJSON_DIR/cJSON.c" -o "$build/cJSON.o"
    cc "${flags[@]}" -I "$root/components/Weather/custom" -I "$root/components/app_support" -isystem "$CJSON_DIR" \
        "$root/tests/host/test_weather_model.c" "$root/components/Weather/custom/weather_model.c" \
        "$root/components/app_support/ui_text.c" "$build/cJSON.o" -o "$build/weather_model" -lm
    "$build/weather_model"
else
    echo "weather_model: SKIPPED (set CJSON_DIR to the directory with cJSON.c and cJSON.h)"
fi
