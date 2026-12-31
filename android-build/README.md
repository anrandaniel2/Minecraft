# Obsidian Android APK build

This directory contains everything needed to produce an installable
arm64-v8a Android `.apk` for the Obsidian client, using a **real Android NDK**
sourced from GitHub.

## How it works

The native library is cross-compiled with the **Android NDK r23.1.7779620**
(clang 12.0.8) committed to the GitHub repo
[`khadas/android_common_common14-5.15_prebuilts_ndk-r23`](https://github.com/khadas/android_common_common14-5.15_prebuilts_ndk-r23).
GitHub release-asset CDNs are blocked in this environment, so the NDK is
fetched as a repo tarball from `codeload.github.com`:

```sh
curl -sL https://codeload.github.com/khadas/android_common_common14-5.15_prebuilts_ndk-r23/tar.gz/refs/heads/khadas-vim4-android14 -o .cache/ndk/ndk-r23.tar.gz
tar -xzf .cache/ndk/ndk-r23.tar.gz -C .cache/ndk
```

CMake drives the build via the NDK's own `android.toolchain.cmake`,
cross-compiling `libobsidian.so` against the **real bionic sysroot**
(`liblog.so`, `libandroid.so`, `libc.so`, `libm.so`, `libdl.so`) — no header
stubs, no `cxa_stubs.c`, no musl. The `.so` declares `NEEDED` entries for the
real bionic shared libraries and resolves all Android API symbols
(`ANativeActivity_onCreate`, `ANativeWindow_release`, `__android_log_print`,
`AChoreographer_*`) at runtime from the device's bionic.

Packaging uses:
- **aapt2** (npm `aaptjs3`) to compile/link the manifest + launcher icon
  into a base APK.
- **android.jar** (`Sable/android-platforms`, android-34) for framework resources.
- **Google apksigner** (build-tools 33.0.2, vendored at `tools/apksigner.jar`)
  for **v1+v2+v3** signing. v2/v3 are required: Android 9+ (API 28+) rejects
  v1-only APKs that target API 28+, so a v1-only signature fails to install.
  apksigner is a Java tool; a JRE is located via `$JAVA_BIN`, `jdk4py`, or
  `PATH` (`openjdk-17-jre-headless` on CI).

## Files

- `build.sh` — runs the full pipeline end to end (fetch tools → CMake build → aapt2 compile+link → apksigner sign).
- `build_native.py` — *legacy* zig-cc build (kept for reference; not used by `build.sh`).
- `make_apk.py` — assembles the APK and signs it with **apksigner (v1+v2+v3)**.
- `AndroidManifest.xml` — app manifest (NativeActivity via `android.app.lib_name`, `@mipmap/ic_launcher` icon).
- `res/mipmap-*/ic_launcher.png` — launcher icon at all density buckets.
- `tools/apksigner.jar` — vendored Google apksigner (build-tools 33.0.2).
- `obsidian.key.pem` / `obsidian.cert.pem` — self-signed signing key/cert.

## Build

```sh
bash android-build/build.sh
```

Output: `obsidian-release.apk` at the repo root.

## Output

`obsidian-release.apk` (~7.5 MB) contains:

- `AndroidManifest.xml` (binary), `resources.arsc`
- `res/mipmap-*/ic_launcher.png` — launcher icon (mdpi → xxxhdpi)
- `lib/arm64-v8a/libobsidian.so` — the native client (arm64-v8a, built with real NDK clang 12 against real bionic)
- `META-INF/` — v1 signature (MANIFEST.MF, OBSIDIAN.SF, OBSIDIAN.RSA) plus the
  v2/v3 APK Signing Block

The APK is signed with v1+v2+v3 and verified with `apksigner verify`, so it
installs on all Android versions from API 24 up.
