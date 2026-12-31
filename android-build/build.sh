#!/usr/bin/env bash
# Build the Obsidian arm64-v8a Android APK from source.
#
# Toolchain — real Android NDK r23.1.7779620 (clang 12.0.8) sourced from GitHub:
#   - khadas/android_common_common14-5.15_prebuilts_ndk-r23 (committed repo files).
#     CMake's android.toolchain.cmake cross-compiles libobsidian.so against the
#     real bionic sysroot (liblog/libandroid/libc/libm/libdl). No stubs.
#   - aapt2 (npm aaptjs3) compiles the manifest/resources.
#   - android.jar (Sable/android-platforms) provides framework resources.
#   - openssl signs the APK with v1 (JAR) signing.
#
# Output: ../obsidian-release.apk
set -euo pipefail

ROOT="$(cd "$(dirname "$0")/.." && pwd)"
AB="$ROOT/android-build"
CACHE="$ROOT/.cache"
TOOLS="$CACHE/tools"
BUILD_DIR="$CACHE/android/r23-build"

# Locate (or fetch) the extracted NDK r23 from GitHub.
NDK="$(ls -d "$CACHE"/ndk/android_common_common14-5.15_prebuilts_ndk-r23-*/ 2>/dev/null | head -1 || true)"
if [ -z "$NDK" ]; then
  echo ">> NDK r23 not found locally; downloading from GitHub..."
  mkdir -p "$CACHE/ndk"
  curl -sL "https://codeload.github.com/khadas/android_common_common14-5.15_prebuilts_ndk-r23/tar.gz/refs/heads/khadas-vim4-android14" -o "$CACHE/ndk/ndk-r23.tar.gz"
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
    curl -sL "https://registry.npmjs.org/aaptjs3/-/aaptjs3-2.0.2.tgz" -o "$TOOLS/aaptjs3.tgz"
    tar -xzf "$TOOLS/aaptjs3.tgz" -C "$TOOLS"
    chmod +x "$AAPT2"
  fi
  if [ ! -f "$ANDROID_JAR" ]; then
    echo ">> fetching android.jar (Sable/android-platforms android-34)..."
    mkdir -p "$TOOLS"
    SHA=$(curl -s "https://api.github.com/repos/Sable/android-platforms/contents/android-34/android.jar" | python3 -c "import sys,json;print(json.load(sys.stdin)['sha'])")
    curl -s "https://api.github.com/repos/Sable/android-platforms/git/blobs/$SHA" -o "$TOOLS/androidjar.json"
    python3 -c "import json,base64;d=json.load(open('$TOOLS/androidjar.json'));open('$ANDROID_JAR','wb').write(base64.b64decode(d['content']))"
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

# 3. Compile manifest + link base APK with aapt2.
link_apk() {
  echo ">> aapt2 link (target-sdk 29, v1-installable)..."
  "$AAPT2" link \
    -o "$CACHE/android/obsidian-unsigned.apk" \
    --manifest "$AB/AndroidManifest.xml" \
    -I "$ANDROID_JAR" \
    --min-sdk-version 24 \
    --target-sdk-version 29 \
    --version-code 1 \
    --version-name 1.0
}

# 4. Package + v1-sign.
sign_apk() {
  echo ">> packaging + v1 signing..."
  python3 "$AB/make_apk.py"
}

fetch_tools
build_native
link_apk
sign_apk

echo ""
echo ">> Done: $ROOT/obsidian-release.apk"
ls -la "$ROOT/obsidian-release.apk"
