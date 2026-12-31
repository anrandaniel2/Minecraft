# OBSIDIAN — Development Roadmap

Obsidian is a native C++20 Minecraft: Bedrock Edition client with a custom Vulkan
renderer and Android NDK application. It is **not** a separate voxel game: it
communicates with real Bedrock servers using the Bedrock wire protocol (2259 /
1.26.70), decodes server-provided chunk and block-state data, and renders and
plays in that world.

Reference architecture and behavior: Cinnabar (`cinnabar-mc/cinnabar`,
PolyForm Noncommercial 1.0.0 — consulted as a behavioral/architectural reference;
no Cinnabar source code is redistributed). Wire-format reference:
`HashimTheArab/gophertunnel` (`lunar` branch, MIT) and `Sandertv/go-raknet`
(MIT). No Mojang/Microsoft assets are bundled.

## Status legend
- `[x]` implemented and covered by host-side build/unit tests
- `[~]` implemented, awaiting live-server / Android hardware verification
- `[ ]` not yet implemented

## Phase 0 — Native foundation
- [x] C++20 CMake build (desktop Linux + Android arm64-v8a cross compile)
- [x] Binary IO (LE/BE, varint, strings), math, JSON, zlib, crypto (AES-256-CTR,
      SHA-256/384, ECDH P-256, ECDSA P-256/P-384, Base64)
- [x] Thread pool, bounded prioritized work queues, logging, frame profiler

## Phase 1 — Real Bedrock networking
- [x] RakNet UDP transport (offline ping/pong, Open Connection Request 1/2,
      reliable-ordered datagrams, ACK/NACK, split packets, MTU)
- [x] Batch codec: `0xfe` header, compression algorithm byte, varint packet
      lengths, AES-256-CTR + SHA-256 counter checksum
- [x] Login: RequestNetworkSettings, Login (JWT chain / offline identity +
      client data), ServerToClientHandshake ECDH key derivation,
      ClientToServerHandshake, encryption enable
- [~] Resource pack info/stack negotiation, chunked pack downloads, ZIP decode
- [~] Core gameplay packets: StartGame, LevelChunk, SubChunk,
      UpdateBlock/UpdateSubChunkBlocks, PlayerAuthInput, MovePlayer,
      AddPlayer/AddActor/RemoveActor, SetActorData, inventory, chat,
      disconnect, radius request, adventure settings
- [ ] Microsoft/Xbox Live OAuth device-code authentication (offline/self-signed
      identity implemented; online Realms/auth flow pending)
- [~] LAN / server discovery (unconnected ping)

## Phase 2 — World data & streaming
- [x] SubChunk palette decoding (v1, v8, v9) into packed runtime block IDs
- [x] Chunk column storage with 16x16x16 subchunks and biome storage
- [x] Block state registry from StartGame (NBT block palette + runtime IDs)
- [x] Incremental block updates and dirty-subchunk tracking
- [x] Sky/block light propagation and heightmap
- [x] Multithreaded prioritized decode + background meshing queues

## Phase 3 — Vulkan rendering
- [x] Vulkan 1.1 device/instance/swapchain abstraction (X11 desktop,
      ANativeWindow Android), GPU buffer allocation and staging
- [x] Chunk meshing: face culling, vertex AO, light, greedy merging of coplanar
      same-tile faces, opaque + alpha-tested + translucent passes
- [x] Texture atlas from resource-pack PNG tiles, mipmaps, sampler
- [x] Frustum culling, distance priority, batched per-chunk draws
- [ ] Entity/player box rendering, held-block viewmodel, block highlight outline
- [~] Integrated UI/HUD overlay pass, sky/fog (pipeline wired; live render
      unverified on host — no Vulkan runtime)
- [ ] GPU-driven indirect draw batching (architecture预留; direct batched
      draws active) and occlusion culling
- [ ] Shader pack support

## Phase 4 — Gameplay
- [x] AABB collision physics (gravity, jump, sprint, sneak, step-up, swim)
- [x] DDA block raycast, break/place actions,creative/survival interaction
- [~] Inventory/hotbar sync, container/open, item selection (packet types
      decoded/encoded; client-side inventory state not yet synced)
- [~] Chat, player list, entity motion interpolation, damage/health (packets
      handled; entity interpolation/damage not implemented)
- [ ] Full survival crafting, enchanting, vehicles, combat mechanics

## Phase 5 — Cinnabar-inspired UI
- [x] Screen router, immediate-mode widget system, animation/easing
- [x] Main menu (Play, Servers, Settings), multiplayer browser, Add Server,
      Direct Connect, loading screen, pause menu, settings, in-game HUD,
      hotbar, crosshair, chat, touch controls, disconnect dialog
- [ ] Full OreUI/JSON-UI server-rendered screens and resource-pack UI

## Phase 6 — Android APK
- [x] Native activity bridge (ANativeActivity lifecycle, ANativeWindow Vulkan
      surface, touch/keyboard input), compiled to arm64-v8a `libobsidian.so`
      via zig clang + musl (no NDK available — dl.google.com and GitHub
      release assets are blocked in this sandbox; Android API symbols are
      stubbed and resolved at runtime from bionic)
- [x] Installable arm64-v8a APK: `obsidian-release.apk` (~27 MB), built with
      aapt2 (npm aaptjs3) + android.jar (Sable/android-platforms) + v1
      (JAR) signing (openssl). targetSdk 29 so v1 installs on all Android
      versions. Build tooling in `android-build/` (`build.sh` runs the
      full pipeline; no Gradle/NDK needed).
- [ ] Android device acceptance run (requires physical device / emulator)

## Phase 7 — Performance evidence
- [x] Benchmarks: NBT, batch codec, packet roundtrip, atlas, Mat4 (host-side)
- [ ] On-device GPU/frame-pacing captures (no FPS numbers are claimed without
      measurement)
