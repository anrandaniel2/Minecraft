# Obsidian roadmap

Status legend: [x] done and tested, [~] partial, [ ] not started. Nothing here is claimed as a
working Minecraft feature until it passes against a real Bedrock server.

## Phase 0 — Foundation
- [x] CMake C++20 project (no third-party game engine), unit test harness
- [x] Bounds-checked reader: LE/BE ints, Bedrock varints, length-prefixed strings
- [x] Batch framing (0xfe, packet header, packet limit)
- [ ] Vendored Flate (raw DEFLATE) and Snappy decompression
- [ ] Vendored or system OpenSSL-equivalent for AES-256-CTR, SHA-256, ECDH P-384, ES384 JWT
- [ ] Android NDK toolchain build (no SDK/NDK is installed in this sandbox yet)

## Phase 1 — Networking and login
- [ ] RakNet client (ping, open connection, reliable ordered, fragmentation)
- [ ] NetworkSettings, encrypted login handshake, PlayStatus
- [ ] Xbox/Minecraft services auth (requires user-supplied account login flow)
- [ ] ResourcePack negotiation, StartGame, spawn sequence
- [ ] Disconnect / reconnect

## Phase 2 — World data
- [x] SubChunk v8/v9 network palette decoding with bounds checks and tests
- [ ] LevelChunk container: subchunk iteration, biome palettes, block entities
- [ ] Block registry (runtime ID -> block state, block physics/collision)
- [ ] Block updates, lighting data, dimensions
- [ ] Chunk store with bounded, prioritized decode/mesh worker pools

## Phase 3 — Rendering
- [ ] Vulkan device/swapchain, batched/indirect chunk drawing, frustum culling
- [ ] Texture atlas from server resource packs
- [ ] Entities, players, particles
- [ ] Benchmarks (chunk decode, meshing, frame pacing) with recorded hardware

## Phase 4 — UI and gameplay
- [ ] Cinnabar-matched menus, multiplayer screen, HUD, inventory, chat, pause
- [ ] Movement prediction, block breaking/placing, inventory transactions

## Phase 5 — Android
- [ ] NDK build, Activity/lifecycle, touch controls, audio
- [ ] Signed release APK, installable and launchable on device
