#!/usr/bin/env bash
# Downloads what the build needs and is not kept in the repository as source:
# Dear ImGui (pinned tag), stb_image.h (pinned commit), the Golos Text font and the background picture of the demo.
# Every downloaded file is checked against a SHA-256, so a changed or broken download stops the build.
set -euo pipefail

ROOT="$(cd "$(dirname "$0")/.." && pwd)"
CPP="$ROOT/app/src/main/cpp"
ASSETS="$ROOT/app/src/main/assets"
UA="Mozilla/5.0 (X11; Linux x86_64) AppleWebKit/537.36 (KHTML, like Gecko) Chrome/126.0 Safari/537.36"

# fetch <file> <sha256> <url>
fetch() {
    local file="$1" sum="$2" url="$3"
    if [ ! -s "$file" ]; then
        mkdir -p "$(dirname "$file")"
        curl -fL --retry 3 --retry-delay 2 -A "$UA" -o "$file" "$url"
    fi
    if ! echo "$sum  $file" | sha256sum -c --status; then
        echo "Unexpected content in $file (downloaded from $url)" >&2
        rm -f "$file"
        exit 1
    fi
    echo "ok: ${file#"$ROOT"/} ($(wc -c < "$file") bytes)"
}

# --- Dear ImGui
IMGUI_TAG="v1.91.9b"
IMGUI_DIR="$CPP/third_party/imgui"
if [ ! -f "$IMGUI_DIR/imgui.h" ]; then
    rm -rf "$IMGUI_DIR"
    mkdir -p "$(dirname "$IMGUI_DIR")"
    git clone --depth 1 --branch "$IMGUI_TAG" https://github.com/ocornut/imgui.git "$IMGUI_DIR"
    rm -rf "$IMGUI_DIR/.git"
fi
echo "ok: Dear ImGui $IMGUI_TAG"

# --- stb_image.h v2.34 (JPEG / PNG decoder, only used for the background picture)
fetch "$CPP/third_party/stb/stb_image.h" \
    dfc2aadda6295f67f677587773f25e5bf8c8ad427ed0db7c518525c91e72e020 \
    "https://raw.githubusercontent.com/nothings/stb/1da9ade1e66195252114f5da497f244704a6c58d/stb_image.h"

# --- font: Golos Text, Medium for text and SemiBold for titles. The CDN serves it split by script.
GOLOS="https://cdn.jsdelivr.net/fontsource/fonts/golos-text@5.2.8"
fetch "$ASSETS/fonts/GolosText-500-latin.ttf" \
    ea700cdb3c6db1f88daa71cd8c230c1c1b131eebbeb59c1a451e5b8f161b3613 "$GOLOS/latin-500-normal.ttf"
fetch "$ASSETS/fonts/GolosText-500-cyrillic.ttf" \
    76c78496c2f4d33eb65b58b11b02728f76a7cee2a9df70ae2d6302f334818098 "$GOLOS/cyrillic-500-normal.ttf"
fetch "$ASSETS/fonts/GolosText-500-latin-ext.ttf" \
    73ad15422fe521370f8fb4a0d613e07e81cb297b1ff099bfd09b6369e7e4b915 "$GOLOS/latin-ext-500-normal.ttf"
fetch "$ASSETS/fonts/GolosText-600-latin.ttf" \
    02b7f0562daa7e2bcd25ff6733d56a9ccbbba30456d79d1c8d8a66bfb25f0b5b "$GOLOS/latin-600-normal.ttf"
fetch "$ASSETS/fonts/GolosText-600-cyrillic.ttf" \
    464b512c111f6974b8940d13b228e048ec34058b69b95fe811dabe7f39c5d8be "$GOLOS/cyrillic-600-normal.ttf"

# --- background of the demo: night city by ArseniXC, 1920x1080
# (the build workflow commits it to the repository after the first download)
fetch "$ASSETS/img/background.jpg" \
    eb6f15940ed4a9fd041e1301bd4a613d8cfd636645392d5aea70c022fd5adcc9 \
    "https://w.wallhaven.cc/full/49/wallhaven-498m61.jpg"
