# Obsidian

Obsidian is an original native C++20 Minecraft Bedrock client experiment. It does not use a game engine, Rust, Unity, Unreal, Godot, or a web UI.

## Host build and tests

Requirements: a C++20 compiler, POSIX sockets, threads, and `make`.

```sh
make -j2 app test
./build/obsidian --game --screenshot build/world.png
./build/obsidian --benchmark 120
```

The test executable covers packed block storage, negative-coordinate terrain, Bedrock/RakNet wire encoding, bounded JSON and PNG decoding, resource-pack directories, settings round trips, touch edges, application navigation, and a real loopback UDP RakNet ping/MTU exchange.

The host renderer is currently the native software renderer. Vulkan headers alone are not treated as Vulkan support; the Vulkan boundary reports a software fallback until a real swapchain and command-buffer implementation is added.

## Android

The `android/` directory contains a Gradle 8.9 wrapper, Android Gradle Plugin configuration, an arm64 NDK CMake target, a NativeActivity, touch/keyboard input, lifecycle handling, and software-frame presentation to `ANativeWindow`.

Prerequisites: JDK 17, Android SDK platform 35, build tools 35.0.0, CMake 3.22.1, and NDK 28.2.13676358. From this directory:

```sh
cd android
./gradlew :app:assembleRelease --no-daemon
```

The release configuration currently uses the Android debug signing configuration so the development APK is installable. Produce a separately signed release before distribution. The GitHub Actions workflow `.github/workflows/android-release.yml` builds the same target on an Android-enabled runner and uploads `obsidian-release-apk` as an artifact.

## Implemented and verified

- Native C++20 application controller shared by host tests and the Android activity.
- Deterministic terrain generation, packed chunk storage, background chunk streaming, meshing, frustum culling, and software rendering.
- First-person movement/collision, jumping, swimming/flying foundations, block mining/placement, inventory/crafting actions, entities, chat UI, menus, settings, responsive touch controls, and screenshot output.
- Bounded JSON, PNG, directory resource-pack, and stored/deflated ZIP parsing with size, path, and CRC checks.
- Nonblocking UDP discovery and validated RakNet offline ping/open-connection negotiation, with measured loopback tests.
- Procedural native audio synthesis with a platform-output interface.

## Not yet complete

This is not yet a complete playable Bedrock client. Bedrock Microsoft authentication, encryption, connected RakNet framing, game packet synchronization, resource-pack transfer/activation, real Vulkan rendering, textures/models/sounds from packs, particles, advanced lighting/shadows, and full entity/combat synchronization remain unfinished. The Android workflow has produced an uploadable release APK artifact in CI, but the APK still requires installation/launch/gameplay testing on a device or emulator; a successful build alone does not validate those behaviors. No FPS, memory, battery, or mobile-performance claim is made without measurements.

The Cinnabar reference was inspected for architecture and UI behavior. Cinnabar is distributed under PolyForm Noncommercial 1.0.0; Obsidian's native implementation is original and does not copy its Rust client or assets.
