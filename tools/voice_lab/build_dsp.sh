# Sourced by start.sh after checkout() and the SDK path are set.
for dependency in ffmpeg espeak-ng; do
    command -v "$dependency" >/dev/null || {
        echo "Install desktop audio dependencies: brew install espeak-ng ffmpeg" >&2
        exit 1
    }
done
dsp_cmake=$(command -v cmake || true)
if [[ -z "$dsp_cmake" ]]; then
    dsp_cmake="$build/dsp-venv/bin/cmake"
    if [[ ! -x "$dsp_cmake" ]]; then
        python3 -m venv "$build/dsp-venv"
        "$build/dsp-venv/bin/python" -m pip install cmake==3.31.10
    fi
fi
codec="$build/codec2"
codec_build="$build/codec2-build"
checkout "$codec" https://github.com/drowe67/codec2.git 06d4c11e699b0351765f10398abb4f663a984f36
"$dsp_cmake" -S "$codec" -B "$codec_build" -DCMAKE_BUILD_TYPE=Release -DCMAKE_OSX_SYSROOT="$sdk"
"$dsp_cmake" --build "$codec_build" --target codec2 --parallel 4

voclib="$build/voclib"
soundpipe="$build/Soundpipe"
checkout "$voclib" https://github.com/blastbay/voclib.git ffccd73b84e2a41b1f06d85ea703fd481ae8c9bb
checkout "$soundpipe" https://github.com/PaulBatchelor/Soundpipe.git 3efb43bdabd0ed23b17c694292b5a79f1692a3ea
openlpc="$soundpipe/lib/openlpc"
cat "$soundpipe"/h/{base,ftbl,lpc}.h > "$build/soundpipe.h"
cp "$openlpc/COPYRIGHT.txt" "$build/openlpc-COPYRIGHT.txt"
dsp_objects=()
for dsp_source in "$soundpipe"/modules/{base,lpc}.c "$openlpc/openlpc.c"; do
    dsp_object="$build/soundpipe-$(basename "${dsp_source%.c}").o"
    xcrun clang -isysroot "$sdk" -std=gnu11 -O2 -DNO_LIBSNDFILE -I "$build" -I "$openlpc" \
        -c "$dsp_source" -o "$dsp_object"
    dsp_objects+=("$dsp_object")
done
xcrun clang++ -isysroot "$sdk" -isystem "$sdk/usr/include/c++/v1" -std=c++20 -O2 \
    -I "$build" -I "$voclib" -I "$codec/src" -I "$codec_build" "$lab/dsp.cpp" "${dsp_objects[@]}" \
    -L "$codec_build/src" -Wl,-rpath,"$codec_build/src" -lcodec2 -o "$build/dsp"
