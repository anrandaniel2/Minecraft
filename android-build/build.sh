#!/usr/bin/env bash
# Build the Obsidian arm64-v8a Android APK from source.
#
# Toolchain — real Android NDK r23.1.7779620 (clang 12.0.8) sourced from GitHub:
#   - khadas/android_common_common14-5.15_prebuilts_ndk-r23 (committed repo files).
#     CMake's android.toolchain.cmake cross-compiles libobsidian.so against the
#     real bionic sysroot (liblog/libandroid/libc/libm/libdl). No stubs.
#   - aapt2 (npm aaptjs3) compiles the manifest/resources/icon.
#   - android.jar (Sable/android-platforms) provides framework resources.
#   - Google apksigner (build-tools 33.0.2, vendored jar) signs v1+v2+v3.
#
# Output: ../obsidian-release.apk
set -euo pipefail

ROOT="$(cd "$(dirname "$0")/.." && pwd)"
AB="$ROOT/android-build"
CACHE="$ROOT/.cache"
TOOLS="$CACHE/tools"
BUILD_DIR="$CACHE/android/r23-build"

# GitHub token for API calls (avoids rate limits on CI).
GH_AUTH=()
if [ -n "${GITHUB_TOKEN:-}" ]; then
  GH_AUTH=(-H "Authorization: token ${GITHUB_TOKEN}")
fi

# curl that fails loudly on HTTP errors.
curl_fail() { curl --fail --silent --show-error "$@"; }

# Locate (or fetch) the extracted NDK r23 from GitHub.
NDK="$(ls -d "$CACHE"/ndk/android_common_common14-5.15_prebuilts_ndk-r23-*/ 2>/dev/null | head -1 || true)"
if [ -z "$NDK" ]; then
  echo ">> NDK r23 not found locally; downloading from GitHub..."
  mkdir -p "$CACHE/ndk"
  curl_fail -L "https://codeload.github.com/khadas/android_common_common14-5.15_prebuilts_ndk-r23/tar.gz/refs/heads/khadas-vim4-android14" -o "$CACHE/ndk/ndk-r23.tar.gz"
  tar -xzf "$CACHE/ndk/ndk-r23.tar.gz" -C "$CACHE/ndk"
  NDK="$(ls -d "$CACHE"/ndk/android_common_common14-5.15_prebuilts_ndk-r23-*/ | head -1)"
fi
TCFILE="${NDK}build/cmake/android.toolchain.cmake"

AAPT2="$TOOLS/package/bin/x64/linux/aapt2"
ANDROID_JAR="$TOOLS/android.jar"

# 1. Fetch aapt2 + android.jar if missing (these do not persist in .cache).
fetch_tools() {
  if [ ! -x "$AAPT2" ]; then
    echo ">> fetching aapt2 (npm aaptjs3)..."
    mkdir -p "$TOOLS"
    curl_fail -L "https://registry.npmjs.org/aaptjs3/-/aaptjs3-2.0.2.tgz" -o "$TOOLS/aaptjs3.tgz"
    tar -xzf "$TOOLS/aaptjs3.tgz" -C "$TOOLS"
    chmod +x "$AAPT2"
  fi
  if [ ! -f "$ANDROID_JAR" ]; then
    echo ">> fetching android.jar (Sable/android-platforms android-34)..."
    mkdir -p "$TOOLS"
    # Get the blob SHA via the contents API (with auth to avoid rate limits).
    SHA="$(curl_fail "${GH_AUTH[@]}" "https://api.github.com/repos/Sable/android-platforms/contents/android-34/android.jar" \
      | python3 -c "import sys,json; d=json.load(sys.stdin); print(d.get('sha','') or sys.exit('ERROR: no sha in API response: '+str(d)[:200]))")"
    if [ -z "$SHA" ]; then
      echo "ERROR: could not resolve android.jar SHA" >&2
      exit 1
    fi
    # Fetch the blob content (base64-encoded) and decode.
    curl_fail "${GH_AUTH[@]}" "https://api.github.com/repos/Sable/android-platforms/git/blobs/$SHA" -o "$TOOLS/androidjar.json"
    python3 -c "
import json, base64, sys
with open('$TOOLS/androidjar.json') as f:
    d = json.load(f)
if 'content' not in d:
    sys.exit('ERROR: no content in blob response: ' + str(d)[:200])
with open('$ANDROID_JAR', 'wb') as out:
    out.write(base64.b64decode(d['content']))
print('  android.jar: %d bytes' % len(open('$ANDROID_JAR','rb').read()))
"
  fi
}

# 2. Cross-compile libobsidian.so (arm64-v8a) with the real NDK clang.
build_native() {
  echo ">> configuring CMake with NDK r23 (arm64-v8a, android-29)..."
  mkdir -p "$BUILD_DIR"
  cmake "$ROOT" \
    -DCMAKE_TOOLCHAIN_FILE="$TCFILE" \
    -DANDROID_ABI=arm64-v8a \
    -DANDROID_PLATFORM=android-29 \
    -DANDROID_NATIVE_API_LEVEL=29 \
    -DOBSIDIAN_ANDROID=ON \
    -DOBSIDIAN_BUILD_TESTS=OFF -DOBSIDIAN_BUILD_BENCH=OFF \
    -DCMAKE_BUILD_TYPE=Release \
    -B "$BUILD_DIR"
  echo ">> building libobsidian.so..."
  cmake --build "$BUILD_DIR" --target obsidian -- -j"$(nproc)"
  # make_apk.py expects the .so at $CACHE/android/libobsidian.so
  mkdir -p "$CACHE/android"
  cp "$BUILD_DIR/libobsidian.so" "$CACHE/android/libobsidian.so"
  echo ">> libobsidian.so: $("$NDK/toolchains/llvm/prebuilt/linux-x86_64/bin/llvm-readelf" -d "$CACHE/android/libobsidian.so" | grep -o 'lib[a-z_]*\.so' | sort -u | tr '\n' ' ')"
}

# 3. Compile resources (launcher icon) and link the base APK with aapt2.
link_apk() {
  echo ">> aapt2 compile (launcher icon)..."
  mkdir -p "$CACHE/android"
  "$AAPT2" compile --dir "$AB/res" -o "$CACHE/android/res.zip"
  echo ">> aapt2 link (target-sdk 29)..."
  "$AAPT2" link \
    -o "$CACHE/android/obsidian-unsigned.apk" \
    --manifest "$AB/AndroidManifest.xml" \
    -I "$ANDROID_JAR" \
    -A "$ROOT/assets" \
    "$CACHE/android/res.zip" \
    --min-sdk-version 24 \
    --target-sdk-version 29 \
    --version-code 1 \
    --version-name 1.0
}

# 4. Package + sign (v1+v2+v3) with the real apksigner.
sign_apk() {
  echo ">> packaging + apksigner signing (v1+v2+v3)..."
  python3 "$AB/make_apk.py"
}

fetch_tools
build_native
link_apk
sign_apk

echo ""
echo ">> Done: $ROOT/obsidian-release.apk"
ls -la "$ROOT/obsidian-release.apk"
