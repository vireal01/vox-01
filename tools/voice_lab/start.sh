#!/bin/bash
set -euo pipefail

lab=$(cd "$(dirname "$0")" && pwd)
root=$(cd "$lab/../.." && pwd)
build="$root/build/voice-lab"
mkdir -p "$build"

checkout() {
    local path=$1 url=$2 revision=$3
    if [[ ! -d "$path" ]]; then
        git clone --no-checkout "$url" "$path"
        git -C "$path" checkout --detach "$revision"
    fi
    if [[ $(git -C "$path" rev-parse HEAD) != "$revision" || -n $(git -C "$path" status --porcelain) ]]; then
        echo "Expected a clean checkout at $revision in $path" >&2
        exit 1
    fi
}

tools=${VOX_TTS_TOOLS_DIR:-"$build/TinyTTSTools"}
pico=${VOX_PICO_DIR:-"$build/esp-picotts"}
checkout "$tools" https://github.com/pschatzmann/TinyTTSTools.git 99a190ddf5cdbb3e4b050b7f6a5e1a8c24f25cd1
checkout "$pico" https://github.com/DiUS/esp-picotts.git 4ff043750e937587194a5cfc7c8b1bfe494183ae

# Apply the experiment to a build copy of the exact pin.
tools_src="$build/tinyttstools-src"
mkdir -p "$tools_src"
cp -R "$tools/src/." "$tools_src/"
patch -s -d "$tools_src" -p1 < "$lab/formant-f1-gain.patch"
patch -s -d "$tools_src" -p1 < "$lab/formant-joins.patch"
patch -s -d "$tools_src" -p1 < "$root/main/audio/diphone-adpcm-cache.patch"
patch -s -d "$tools_src" -p1 < "$lab/diphone-joins-v1.patch"

python3 "$root/scripts/build_phrase_packs.py" --output "$build/procedural_packs.hpp"

sdk=$(xcrun --show-sdk-path)
pico_lib="$pico/pico/lib"
objects=()
for source in "$pico_lib"/*.c; do
    object="$build/$(basename "${source%.c}").o"
    flags=()
    if [[ $source == */picoos.c ]]; then
        flags=(-Dpicoos_quick_exp=picoos_quick_nope)
    fi
    xcrun clang -isysroot "$sdk" -std=gnu11 -O2 -Wno-parentheses -I "$lab/macos" -I "$pico_lib" ${flags[@]+"${flags[@]}"} -c "$source" -o "$object"
    objects+=("$object")
done

xcrun clang++ -isysroot "$sdk" -isystem "$sdk/usr/include/c++/v1" -std=c++20 -O2 \
    -I "$root/main" -I "$build" -isystem "$tools_src" -isystem "$pico_lib" -I "$lab/macos" \
    "$lab"/{render,pico}.cpp "$root"/main/audio/{experiment_tools,experiment_diphone,phoneme_sequence,duration_profile,rhythm_scheduler}.cpp \
    "$root/main/text/procedural.cpp" "${objects[@]}" -o "$build/render"

source "$lab/build_dsp.sh"

if [[ ${1:-} == --build-only ]]; then
    exit 0
fi
exec python3 -B "$lab/server.py" "$build/render" "$pico/pico/lang" "$@"
