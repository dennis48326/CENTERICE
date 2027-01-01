"""Makes the release zip: py -3 package.py <version> [<folder for the zip>]

Takes the program from build/RelWithDebInfo, recomplauncher.json from here, README.txt and Microsoft's runtime DLLs from
../dist/nhl2k5, and writes ../dist/CENTER-ICE-v<version>-Windows-x64.zip. recomplauncher.json is at the top, beside the exe:
RecompLauncher reads it only from there. No settings, saves, logs, keys or game files: only the names below go in.
"""
import json
import os
import sys
import zipfile

HERE = os.path.dirname(os.path.abspath(__file__))
BUILD = os.path.join(HERE, "build", "RelWithDebInfo")
DIST = os.path.join(HERE, "..", "dist", "nhl2k5")
FILES = [
    (BUILD, "CenterIce.exe"), (BUILD, "SDL3.dll"), (BUILD, "nhl2k5_shaders.bin"), (HERE, "recomplauncher.json"),
    (HERE, "LICENSE"), (DIST, "README.txt"), (DIST, "msvcp140.dll"), (DIST, "vcruntime140.dll"), (DIST, "vcruntime140_1.dll"),
]


def main():
    if len(sys.argv) not in (2, 3):
        sys.exit(__doc__)
    out = os.path.join(sys.argv[2] if len(sys.argv) == 3 else os.path.join(HERE, "..", "dist"),
                       "CENTER-ICE-v%s-Windows-x64.zip" % sys.argv[1].lstrip("v"))
    missing = [n for d, n in FILES if not os.path.isfile(os.path.join(d, n))]
    if missing:
        sys.exit("Missing: " + ", ".join(missing))
    with open(os.path.join(HERE, "recomplauncher.json"), encoding="utf-8") as f:
        json.load(f)  # one mistake in it and players get no setup at all
    if os.path.exists(out):
        sys.exit("There already: " + out)
    with zipfile.ZipFile(out + ".tmp", "w", zipfile.ZIP_DEFLATED, compresslevel=9) as z:
        for d, n in FILES:
            z.write(os.path.join(d, n), n)
    os.replace(out + ".tmp", out)
    print(out, os.path.getsize(out), "bytes")


main()
