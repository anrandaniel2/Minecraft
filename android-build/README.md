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
- **aapt2** (npm `aaptjs3`) to compile/link the manifest into a base APK.
- **android.jar** (`Sable/android-platforms`, android-34) for framework resources.
- **openssl** for v1 (JAR) signing with a self-signed certificate.

## Files

- `build.sh` — runs the full pipeline end to end (fetch tools → CMake build → aapt2 link → v1 sign).
- `build_native.py` — *legacy* zig-cc build (kept for reference; not used by `build.sh`).
- `make_apk.py` — assembles the APK and applies **v1 (JAR) signing**.
- `AndroidManifest.xml` — app manifest (NativeActivity via `android.app.lib_name`).
- `obsidian.key.pem` / `obsidian.cert.pem` — self-signed signing key/cert.

## Build

```sh
bash android-build/build.sh
```

Output: `obsidian-release.apk` at the repo root.

## Output

`obsidian-release.apk` (~7.5 MB) contains:

- `AndroidManifest.xml` (binary), `resources.arsc`
- `lib/arm64-v8a/libobsidian.so` — the native client (arm64-v8a, built with real NDK clang 12 against real bionic)
- `META-INF/` — v1 signature (MANIFEST.MF, CERT.SF, CERT.RSA)

`targetSdkVersion` is 29 so the v1-signed APK installs on all Android
versions (Android 11+ requires v2+ only for apps targeting API 30+).
