# Obsidian architecture

## Guiding invariants

1. **Chunks stay palette-native forever.** Blocks live in `PalettedStorage`
   (palette + packed indices) inside sub-chunks; nothing ever expands a
   sub-chunk into a flat 4096-entry array of block objects. The mesher and
   collision read through the palette accessors.
2. **One linear index everywhere:** `(x << 8) | (z << 4) | y` for a cell
   `(x, y, z)` in a 16³ sub-chunk (x-major, then z, then y — the wire order).
3. **No third-party engine.** Rendering is a hand-written Vulkan layer;
   windowing/input hides behind `IPlatform` with an SDL3 backend and a
   headless backend used by the demo and tests.
4. **Deterministic simulation.** The 20 Hz player simulator is a pure
   function of (state, input, collision world) so prediction replay and
   unit tests are exact. Movement constants mirror the reference Bedrock
   client (gravity 0.08, drag 0.98, jump 0.42, air control 0.02, sprint
   air control 0.026, ground-friction curve `speed × (0.54600006/(f·0.91))³`,
   step height 0.5625, sneak factor 0.3, water drag 0.8/0.9, climb 0.2).

## World storage (`src/world`)

- `BlockRegistry` assigns canonical ids. `air = 0` always. Network runtime
  ids resolve through sequential ids by default; hashed bindings can be
  installed per-session ([[gap]] — see README status).
- `PalettedStorage`: uniform (1 entry) or packed widths
  `[1,2,3,4,5,6,8,16]` bits with word counts
  `[0,128,256,410,512,683,820,1024,2048]` (indices never straddle a 32-bit
  word). `set_at` widens on demand.
- `SubChunk` wire decode: version byte; legacy versions skip a 6144-byte
  payload; v8 carries ≤2 layers (v9 adds a signed `y_index` byte). Layer
  header: bit0 = runtime (1) / persistent-NBT (0); `header >> 1` of
  `0` = uniform, `0x7f` = empty, otherwise packed width index. Unknown
  widths read as uniform air (matches reference behavior). Palette values
  are zigzag var-i32 runtime ids resolved to canonical via
  `BlockIdsResolver`.
- Biomes use the same paletted container per column segment, indexed
  X-Z-Y in packed form; segments below the first present segment fall back
  to the dimension default, segments above the last present one extrude
  the top layer.
- Light: 4096 nibbles per sub-chunk, 2048 packed bytes, even linear index
  in the low nibble; stored uniform when homogeneous. The solver runs a
  region BFS per channel (sky seeded from above-region columns attenuated
  by per-block opacity — air opacity 0 — block light seeded from emitters).
- `ChunkStore`: sparse columns (`map<ChunkKey, ChunkColumn>`), each holding
  `map<sub_y, SubChunk>` plus optional biome column and block entities, with
  a revision counter bumped on mutation (drives mesh invalidation and the
  GPU cache). Dimensions default overworld `y ∈ [-64, 320)`, nether/end
  `[0, 256)`; StartGame can override.

## Meshing (`src/meshing`)

`Mesher::mesh_section(sampler, origin)` walks the 4096 cells and emits
quads into three streams (opaque / translucent / liquid). A face is emitted
iff the neighbour does not cull it (opaque full-cube neighbour, same-type
glass/water rules, liquid side rules). Partial shapes use the registry's
box list (slabs, stairs, fence, ladder panel); cross-shaped plants emit
two diagonal quads per side. Faces pressed against opaque neighbours are
culled only for full-cube sources. Liquid tops lower to 0.875 when the cell
above is not liquid. Vertex color = base colour × biome tint × vanilla
face shade; sky/block light nibbles are baked per vertex and combined in
the shader. Sections mesh across chunk borders because the sampler is the
live `ChunkStore` (or any `WorldSampler`). Jobs run on the thread pool;
results are keyed by `SubChunkKey` + column revision in the app's GPU cache.

## Rendering (`src/graphics`)

`TerrainVertex` is 32 bytes: `vec3 pos, vec2 uv, uvec4 colour (ABGR),
u16 sky, u16 block, u32 tile` — offsets are asserted against the Vulkan
vertex-input layout. The Vulkan context scores physical devices
(discrete → integrated → virtual), builds swapchain + depth + render pass,
two terrain pipelines (opaque no-blend, translucent alpha-blend; depth
test less, no culling), a sky pipeline, descriptor sets (binding 0:
vertex uniforms; binding 1: atlas sampler), atlas staging upload, and
two-frames-in-flight synchronization. Shaders apply the vanilla-ish light
curve `smoothstep` per nibble, multiply sky by time-of-day, take
`max(sky, block)`, and apply linear fog against clip-space depth.

## Gameplay (`src/gameplay`)

- `CollisionWorld` enumerates solid boxes intersecting a query region
  (block defs carry explicit boxes; empty box list = full cube; crosses =
  none). Non-solid climbables (ladders) never collide — climbing is a
  velocity rule in the simulator.
- `PlayerSimulator::tick` order: round state to f32 → sample environment
  (liquid/climbable/support friction) → relative-movement acceleration →
  jump impulse (gravity skipped on the impulse tick so the full 0.42 first
  step is travelled) → vertical forces (gravity/water/climb/fly) → axis
  moves Y, X, Z with step assist (lift 0.5625, test, settle) → retention.
  `move_axis` clamps against the swept box using each collider's near face.
- Interaction: DDA raycast (reach 6), mining ticks from hardness/tool
  material speed (hand = 1×, stone pickaxe = 4×; creative = instant;
  bedrock unbreakable), place/break through `ChunkStore` with drops.
- `PredictionHistory` records (state, input) per tick; a server correction
  rewinds to tick T and replays inputs T+1..now through the same simulator.

## UI (`src/ui`)

Immediate-mode-style widget tree retained per screen. Layout supports
9-point anchors, sizes in px / % / fill / auto, stack (sequential) and grid
(row-major) containers; paint order is parents-first, siblings by
accumulated layer then insertion; hit testing returns the deepest topmost
enabled visible widget. The JSON-UI loader resolves
`name@namespace.path` inheritance and `@property` references for geometry,
text and visibility. OreUI colors/radii live in `oreui_tokens.hpp` and are
the single source for client-owned screens; server screens use JSON-UI.
ImGui (when enabled) is strictly for internal debug overlays.

## Networking (`src/networking`, `bridge/`)

The C++ client never speaks RakNet/Bedrock directly in windowed play; it
speaks a small JSON protocol to a local Go core over TCP
(`4-byte BE length + UTF-8 JSON`, 16 MiB bound). The Go core owns RakNet +
Bedrock login/encryption/packets. The C++ `BedrockSession` state machine
consumes core events and drives `ChunkStore`; the same session code is
tested against an in-memory loopback transport. Full event tables and the
Go core's current scope are in [BRIDGE.md](BRIDGE.md).

## Assets (`src/assets`)

Resource packs are directories (with `manifest.json`) or `.zip`/`.mcpack`
archives, ≤256 MiB, loaded dependency-first (DFS, cycles broken
deterministically, missing deps reported). `blocks.json` maps faces to
`terrain_texture.json` entries (string, up/down/side, per-face and
material-instance forms) → atlas tiles sized from PNG IHDR headers →
shelf-packed atlas with padding and bottom-origin UVs. Blocks without pack
entries keep their registry default colour/tile. Audio: WAV (PCM16 RIFF)
decode, sound events with `gain = master × volume × base × attenuation`
(linear falloff to 0 at 4× distance, 0.05 floor); `NullAudioEngine` records
events for tests/headless, OpenAL backend (16 sources) compiles optionally.
