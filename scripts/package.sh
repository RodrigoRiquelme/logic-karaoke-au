#!/usr/bin/env bash
# Builds a universal (Apple Silicon + Intel) release, runs the tests and packages a distributable zip.
# Usage: scripts/package.sh [version]
set -euo pipefail

ROOT="$(cd "$(dirname "$0")/.." && pwd)"
VERSION="${1:-$(git -C "$ROOT" describe --tags --always 2>/dev/null || echo dev)}"
BUILD="$ROOT/build-release"
DIST="$ROOT/dist"
NAME="KaraokeLyrics-AU-macOS-$VERSION"

cmake -S "$ROOT" -B "$BUILD" -G Xcode \
      -DCMAKE_OSX_ARCHITECTURES="arm64;x86_64" \
      -DKARAOKE_COPY_PLUGIN=OFF
cmake --build "$BUILD" --config Release --target karaoke_tests remote_server_tests KaraokeLyrics_AU
(cd "$BUILD" && ctest -C Release --output-on-failure)

COMPONENT="$BUILD/KaraokeLyrics_artefacts/Release/AU/Karaoke Lyrics.component"
lipo -info "$COMPONENT/Contents/MacOS/Karaoke Lyrics"

# Ad-hoc signature so Apple Silicon will load it (not notarized).
codesign --force --deep --sign - "$COMPONENT"

rm -rf "$DIST/$NAME" && mkdir -p "$DIST/$NAME"
cp -R "$COMPONENT" "$DIST/$NAME/"
cp "$ROOT/scripts/install.command" "$DIST/$NAME/Install.command"
cp "$ROOT/README.md" "$DIST/$NAME/README.md"
cp -R "$ROOT/samples" "$DIST/$NAME/samples"
chmod +x "$DIST/$NAME/Install.command"

(cd "$DIST" && rm -f "$NAME.zip" && ditto -c -k --keepParent "$NAME" "$NAME.zip")
echo "Created $DIST/$NAME.zip"
