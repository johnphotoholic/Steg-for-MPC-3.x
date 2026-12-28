#!/usr/bin/env bash
# Builds both plugins and packs the release zips.
#   bash build.sh <folder of Akai's MPC Plugin SDK 1.2>
# The sources are copied into <SDK>/plugins/, everything is built there, and the zips end up in dist/ here.
# Needs Python 3.9+ with Pillow, a C++17 compiler and zip. See the SDK's GETTING_STARTED.md.
set -euo pipefail
HERE=$(cd "$(dirname "$0")" && pwd)
[ $# -eq 1 ] && [ -f "$1/tools/build.py" ] || { sed -n '2,5p' "$0"; exit 1; }
SDK=$(cd "$1" && pwd)
VERSION=$(python3 -c "import json,sys; print(json.load(open(sys.argv[1]))['version'])" "$HERE/Steg/plugin.json")
SEND_VERSION=$(python3 -c "import json,sys; print(json.load(open(sys.argv[1]))['version'])" "$HERE/Steg Send/plugin.json")

for p in "Steg" "Steg Send"; do
  mkdir -p "$SDK/plugins/$p"
  cp -R "$HERE/$p/." "$SDK/plugins/$p/"
  rm -rf "$SDK/plugins/$p/skins" "$SDK/plugins/$p/build"
done
cd "$SDK"
# The pictures and pages are drawn by scripts. make_skin.py changes the pages that the first build writes.
python3 plugins/Steg/make_ui.py tools/fonts
for p in "Steg" "Steg Send"; do
  python3 tools/build.py "plugins/$p"
  python3 "plugins/$p/make_skin.py"
  python3 tools/build.py "plugins/$p"
  python3 tools/validate.py "plugins/$p"
done

# One zip for each plugin, and one with both to copy to the MPC by hand.
STAGE=$(mktemp -d)
trap 'rm -rf "$STAGE"' EXIT
A="yourmind music - VST - Steg"
S="$A Send"
cp -R "plugins/Steg/build/$A" "plugins/Steg Send/build/$S" "$STAGE/"
for f in "$A" "$S"; do cp "$HERE/LICENSE" "$HERE/NOTICE.txt" "$STAGE/$f/"; done
cp "$HERE/docs/INSTALL.txt" "$HERE/docs/MANUAL.md" "$HERE/LICENSE" "$HERE/NOTICE.txt" "$STAGE/"
mkdir -p "$HERE/dist"
cd "$STAGE"
rm -f "$HERE"/dist/*.zip
zip -qr "$HERE/dist/Steg-$VERSION-mpc-sdk.zip" "$A"
zip -qr "$HERE/dist/Steg-Send-$SEND_VERSION-mpc-sdk.zip" "$S"
zip -qr "$HERE/dist/Steg-and-Steg-Send-$VERSION.zip" .
ls "$HERE/dist"
