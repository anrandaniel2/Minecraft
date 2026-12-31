# Obsidian

Obsidian is a native C++20 Minecraft Bedrock Edition client, with a custom engine and a planned
Vulkan renderer and Android NDK integration. It is a client for real Bedrock servers, not a
standalone game. See `docs/ROADMAP.md` for current status and `docs/PROTOCOL.md` for the protocol
notes it is built on.

Cinnabar (https://github.com/cinnabar-mc/cinnabar, PolyForm Noncommercial 1.0.0) is the primary
reference. No Cinnabar source is copied into this repository. Protocol behavior was studied from
Cinnabar and the MIT-licensed gophertunnel and go-raknet libraries. Obsidian ships no Minecraft
assets.

## Build and test
```sh
cmake -S . -B build -G Ninja -DCMAKE_BUILD_TYPE=Release
cmake --build build
./build/tests/obsidian_tests
```
