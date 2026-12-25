#!/usr/bin/env python3
"""Check required assets and both native libraries in a built APK."""
import sys
import zipfile

FONTS = (
    "GolosText-500-latin.ttf", "GolosText-500-cyrillic.ttf", "GolosText-500-latin-ext.ttf",
    "GolosText-600-latin.ttf", "GolosText-600-cyrillic.ttf",
)


def main():
    with zipfile.ZipFile(sys.argv[1]) as apk:
        bad = apk.testzip()
        if bad:
            raise SystemExit(f"ZIP CRC mismatch: {bad}")
        required = ["AndroidManifest.xml", "resources.arsc", "assets/img/background.jpg"]
        required += [f"assets/fonts/{font}" for font in FONTS]
        required += [f"lib/{abi}/libgosui.so" for abi in ("arm64-v8a", "armeabi-v7a")]
        for name in required:
            info = apk.getinfo(name)
            if info.file_size == 0:
                raise SystemExit(f"Empty APK entry: {name}")
            print(f"OK {name}: {info.file_size} bytes")
        libraries = {n for n in apk.namelist() if n.startswith("lib/") and n.endswith(".so")}
        expected = {n for n in required if n.endswith(".so")}
        if libraries != expected:
            raise SystemExit(f"Unexpected native libraries: {libraries ^ expected}")
    print("APK contents and ZIP integrity verified")


if __name__ == "__main__":
    main()
