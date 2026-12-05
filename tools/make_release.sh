#!/usr/bin/env bash
# Build the portable release zip of P2Launcher (local, MSYS2 UCRT64 shell).
#
#   tools/make_release.sh            -> dist/P2Launcher-v<version>-win64.zip (+ .sha256)
#
# The zip holds: P2Launcher.exe (static, single file), recomplauncher.json, README.md, CHANGELOG.md, LICENSE and
# licenses/ (third-party notices and licence texts). No game data, no translation patch: the
# patches are downloaded by the launcher from their own repositories.
# Nothing is tagged, pushed or published here: see RELEASE_CHECKLIST.md.
set -euo pipefail

ROOT="$(cd "$(dirname "$0")/.." && pwd)"
BUILD="$ROOT/build-release"
VERSION="$(sed -n 's/^project(Persona2Launcher VERSION \([0-9.]*\).*/\1/p' "$ROOT/CMakeLists.txt")"
NAME="P2Launcher-v$VERSION-Windows-x64"  # system + CPU in the name: RecompLauncher picks the asset from it
STAGE="$ROOT/dist/$NAME"
LIC=/ucrt64/share/licenses

echo "== P2Launcher $VERSION"
grep -q "^## \[$VERSION\]" "$ROOT/CHANGELOG.md" || { echo "CHANGELOG.md has no section [$VERSION]"; exit 1; }

cmake -S "$ROOT" -B "$BUILD" -G Ninja -DCMAKE_BUILD_TYPE=Release -DP2L_STATIC=ON > /dev/null
cmake --build "$BUILD" 2>&1 | grep -E "error|FAILED" && exit 1
EXE="$BUILD/bin/P2Launcher.exe"
"$EXE" --version
# single exe: only Windows system DLLs
if objdump -p "$EXE" | grep "DLL Name" | grep -viE "kernel32|user32|gdi32|shell32|ole32|oleaut32|advapi32|comdlg32|shlwapi|imm32|setupapi|version|winmm|cfgmgr32|hid|dinput8|dxgi|d3d|uxtheme|dwmapi|msvcrt|api-ms-win|ucrtbase|ws2_32|rpcrt4|bcrypt|crypt32|winhttp|usp10|dwrite"; then
  echo "unexpected DLL dependency"; exit 1
fi

rm -rf "$STAGE" "$ROOT/dist/$NAME.zip"
mkdir -p "$STAGE/licenses"
cp "$EXE" "$STAGE/"
cp "$ROOT/README.md" "$ROOT/CHANGELOG.md" "$ROOT/LICENSE" "$ROOT/recomplauncher.json" "$STAGE/"
cp "$ROOT/THIRD-PARTY.md" "$STAGE/licenses/"
cp "$ROOT"/launcher/assets/fonts/OFL-*.txt "$STAGE/licenses/"
cp "$ROOT/ep-fr/README.md" "$STAGE/licenses/ep-fr-README.md"
cp "$ROOT/ep-fr/text/LICENSE" "$STAGE/licenses/ep-fr-text-LICENSE.txt"
cp "$ROOT/upstream/fixes/LICENSE-Persona2-PSP-Recomp.txt" "$STAGE/licenses/Persona2-PSP-Recomp-LICENSE.txt"
cp "$BUILD/_deps/libchdr-src/LICENSE.txt" "$STAGE/licenses/libchdr-LICENSE.txt"
# libraries linked statically into the exe (MSYS2 packages)
for p in SDL3 SDL3_ttf freetype harfbuzz brotli bzip2 libpng zlib zstd graphite2; do
  [ -d "$LIC/$p" ] || continue
  for f in "$LIC/$p"/*; do cp "$f" "$STAGE/licenses/$p-$(basename "$f")"; done
done

cd "$ROOT/dist"
python -I -B - "$NAME" <<'EOF'
import os, sys, zipfile, hashlib
name = sys.argv[1]
with zipfile.ZipFile(name + ".zip", "w", zipfile.ZIP_DEFLATED, compresslevel=9) as z:
    for d, _, fs in os.walk(name):
        for f in sorted(fs):
            p = os.path.join(d, f)
            z.write(p, os.path.relpath(p, name).replace(os.sep, "/"))  # flat: recomplauncher.json at the top of the zip
h = hashlib.sha256(open(name + ".zip", "rb").read()).hexdigest()
open(name + ".zip.sha256", "w").write(f"{h}  {name}.zip\n")
print(f"{name}.zip  {os.path.getsize(name + '.zip')} bytes  sha256 {h}")
EOF
