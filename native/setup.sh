#!/bin/sh
# Installs a transcribe.cpp build into native/transcribe/ and writes the linker script that
# package.blood links as -lslugtranscribe.
#
# This is the ONE place that picks the backend: `native/setup.sh vulkan` switches to the
# build-vulkan tree. The library list comes from that build's transcribe-link.json.
set -eu

backend="${1:-cpu}"
source_dir="${TRANSCRIBE_CPP:-$HOME/src/transcribe.cpp}"
build_dir="$source_dir/build-$backend"
prefix="$(cd "$(dirname "$0")" && pwd)/transcribe"

[ -d "$build_dir" ] || { echo "no transcribe.cpp build at $build_dir" >&2; exit 1; }
rm -rf "$prefix"
cmake --install "$build_dir" --prefix "$prefix" >/dev/null

jq -r --arg lib "$prefix/lib" '
    "GROUP ( " + ([
        (.libraries[] | "\"\($lib)/lib\(.).a\""),
        (.library_paths[] | "\"\(.)\""),
        (.system_libs[] | "-l\(.)")
    ] + .link_flags | join(" ")) + " )"
' "$prefix/lib/transcribe-link.json" > "$prefix/lib/libslugtranscribe.a"

echo "transcribe.cpp ($backend) installed in $prefix"
