#!/usr/bin/env bash
# Builds a universal (Apple Silicon + Intel) release, runs the tests and packages a distributable zip.
# Usage: scripts/package.sh [version]
set -euo pipefail

ROOT="$(cd "$(dirname "$0")/.." && pwd)"
VERSION="${1:-$(git -C "$ROOT" describe --tags --always 2>/dev/null || echo dev)}"
BUILD="$ROOT/build-release"
DIST="$ROOT/dist"
NAME="KaraokeLyrics-macOS-$VERSION"

cmake -S "$ROOT" -B "$BUILD" -G Xcode \
      -DCMAKE_OSX_ARCHITECTURES="arm64;x86_64" \
      -DKARAOKE_COPY_PLUGIN=OFF
cmake --build "$BUILD" --config Release --target karaoke_tests remote_server_tests KaraokeLyrics_AU KaraokeLyrics_VST3
(cd "$BUILD" && ctest -C Release --output-on-failure)

COMPONENT="$BUILD/KaraokeLyrics_artefacts/Release/AU/Karaoke Lyrics.component"
VST3="$BUILD/KaraokeLyrics_artefacts/Release/VST3/Karaoke Lyrics.vst3"
lipo -info "$COMPONENT/Contents/MacOS/Karaoke Lyrics"
lipo -info "$VST3/Contents/MacOS/Karaoke Lyrics"

# Signing: set KARAOKE_SIGN_IDENTITY="Developer ID Application: Name (TEAMID)" to sign for distribution,
# otherwise an ad-hoc signature is used (fine for local use only).
SIGN_ID="${KARAOKE_SIGN_IDENTITY:-}"
for BUNDLE in "$COMPONENT" "$VST3"; do
  if [[ -n "$SIGN_ID" ]]; then
    codesign --force --deep --options runtime --timestamp --sign "$SIGN_ID" "$BUNDLE"
  else
    echo "KARAOKE_SIGN_IDENTITY not set: using ad-hoc signature for $(basename "$BUNDLE")"
    codesign --force --deep --sign - "$BUNDLE"
  fi
  codesign --verify --deep --strict "$BUNDLE"
done

# Notarization (needs a Developer ID signature). Either:
#   KARAOKE_NOTARY_PROFILE=<keychain profile from `xcrun notarytool store-credentials`>   (local)
#   NOTARY_KEY_PATH + NOTARY_KEY_ID + NOTARY_ISSUER_ID  (App Store Connect API key, CI)
NOTARY_ARGS=()
if [[ -n "${KARAOKE_NOTARY_PROFILE:-}" ]]; then
  NOTARY_ARGS=(--keychain-profile "$KARAOKE_NOTARY_PROFILE")
elif [[ -n "${NOTARY_KEY_PATH:-}" && -n "${NOTARY_KEY_ID:-}" && -n "${NOTARY_ISSUER_ID:-}" ]]; then
  NOTARY_ARGS=(--key "$NOTARY_KEY_PATH" --key-id "$NOTARY_KEY_ID" --issuer "$NOTARY_ISSUER_ID")
fi

if [[ -n "$SIGN_ID" && ${#NOTARY_ARGS[@]} -gt 0 ]]; then
  STAGE="$BUILD/notarize-stage"
  SUBMIT="$BUILD/notarize-submit.zip"
  rm -rf "$STAGE" "$SUBMIT" && mkdir -p "$STAGE"
  cp -R "$COMPONENT" "$VST3" "$STAGE/"
  ditto -c -k --keepParent "$STAGE" "$SUBMIT"
  xcrun notarytool submit "$SUBMIT" "${NOTARY_ARGS[@]}" --wait
  for BUNDLE in "$COMPONENT" "$VST3"; do
    xcrun stapler staple "$BUNDLE"
    xcrun stapler validate "$BUNDLE"
  done
  rm -rf "$STAGE" "$SUBMIT"
else
  echo "Skipping notarization (needs KARAOKE_SIGN_IDENTITY and notary credentials)"
fi

rm -rf "$DIST/$NAME" && mkdir -p "$DIST/$NAME"
cp -R "$COMPONENT" "$DIST/$NAME/"
cp -R "$VST3" "$DIST/$NAME/"
cp "$ROOT/scripts/install.command" "$DIST/$NAME/Install.command"
cp "$ROOT/README.md" "$DIST/$NAME/README.md"
cp "$ROOT/LICENSE" "$DIST/$NAME/LICENSE"
cp -R "$ROOT/samples" "$DIST/$NAME/samples"
chmod +x "$DIST/$NAME/Install.command"

(cd "$DIST" && rm -f "$NAME.zip" && ditto -c -k --keepParent "$NAME" "$NAME.zip")
echo "Created $DIST/$NAME.zip"
