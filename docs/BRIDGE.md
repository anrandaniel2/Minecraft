# C++ ↔ Go bridge protocol

The C++ client (`src/networking/bridge_client.*`, `session.*`) talks to a
separate Go networking core (`bridge/`) over a local TCP socket. The Go core
owns everything network-facing and ecosystem-shaped: RakNet transport,
Bedrock login (auth chain, encryption handshake), packet encode/decode,
compression, Realms/friends/NetherNet. The C++ side owns simulation,
rendering, world storage and UI. This mirrors the reference architecture
(Cinnabar's `bedrock-core` service) without sharing code.

## Framing

Each message is `uint32be length` + that many bytes of UTF-8 JSON
(`{"kind": "...", ...}`), length ≤ 16 MiB. The C++ client is the TCP
client; the Go core listens (default `127.0.0.1:19133`, override with
`-listen`).

Run the core:

```sh
cd bridge && go build -o obsidian-core . && ./obsidian-core -listen 127.0.0.1:19133
```

Run the game against it:

```sh
./build/obsidian --bridge --host mc.example.net --port 19132 --username Tester
# --host/--port/--username are forwarded to the core in the connect event;
# --server optionally overrides the bridge endpoint (host:port).
```

## Events

C++ → core:

| kind | fields | meaning |
|---|---|---|
| `connect` | `host`, `port`, `username` | begin RakNet + Bedrock login |
| `disconnect` | — | tear down the Bedrock connection |
| `move_player` | `x,y,z,yaw,pitch,on_ground,tick` | local player movement (20 Hz) |
| `text` | `message` | chat/system text to send |
| `resource_pack_response` | `status` | answer to ResourcePacksInfo/Stack |

core → C++ (consumed by `BedrockSession`):

| kind | fields | meaning |
|---|---|---|
| `raknet_connected` | — | RakNet session established |
| `play_status` | `status` (0 = login success) | advances to resource-pack phase |
| `resource_packs_info` | `required`, `packs[]` | pack download negotiation |
| `resource_pack_stack` | `packs[]` | stack order to apply |
| `start_game` | `entity_id`, `dimension`, `spawn_x/y/z`, optional `dimension_min_y`, `dimension_height` | enter world; installs dimension range |
| `level_chunk` | `chunk_x`, `chunk_z`, `base_sub_chunk_y`, `data_hex`, optional `biome_hex` | concatenated sub-chunk wire sections |
| `sub_chunk` | `chunk_x`, `chunk_z`, `sub_chunk_y`, `data_hex` (*or* `entries[]` of block updates) | single-section update |
| `block_updates` | `updates[{x,y,z,layer,runtime_id}]` | batch block changes (canonical ids after core-side resolution) |
| `move_player_correction` | `x,y,z,yaw,pitch,on_ground,tick` | server authoritative position |
| `inventory_contents` | `items[]` | full inventory sync |
| `text` | `message` | chat/system text received |
| `disconnect` / `error` | `message` | connection ended / fatal core error |

Runtime ids in `block_updates`/`level_chunk` are resolved by the C++
session through its `BlockIdsResolver`. [[gap]] Installing hashed-network-id
bindings from `resource_packs_info` into that resolver is not done yet
(sequential resolution used); the core should keep sending raw packet ids
and the mapping belongs to the session once bindings land.

## Session state machine (C++ side)

`Disconnected → RakNetConnecting → Authenticating → InResourcePacks →
Playing` (see `SessionState`). `connect` starts RakNet; `raknet_connected`
advances to Authenticating; `play_status` status 0 advances to
InResourcePacks; `start_game` enters Playing; `disconnect`/`error` return
to Disconnected. Chunk events install into `ChunkStore` and bump column
revisions, which invalidates affected section meshes (and their 3×3×3
neighbourhood for light/biome dependents in the mesher).

## Go core: current scope and roadmap

Implemented today (stdlib-only Go, no external modules):

- TCP bridge server with the framing above; one C++ client at a time.
- RakNet offline handshake against the target server
  (unconnected ping/pong → OpenConnectionRequest1/Reply1 at MTU 1400 →
  OpenConnectionRequest2/Reply2), emitting `raknet_connected` to the
  C++ client. Server name/motd from the pong is logged.
- `connect` / `disconnect` lifecycle; pre-login `move_player`/`text`
  events are accepted and dropped with a log line (there is no session yet).

[[gap]] **Not yet implemented:** the Bedrock packet session on top of the
RakNet connection — login chain, encryption handshake, batch
compression, and packet translation (LevelChunk/SubChunk chunks,
UpdateBlock, StartGame, inventory, text) into the events above. The
intended implementation is a thin translation layer over
`github.com/sandertv/gophertunnel` (the de-facto Go Bedrock stack):
`minecraft.Dialer` + `ReadPacket`/`WritePacket` pump, mapping
`packet.PlayStatus` → `play_status`, `packet.StartGame` → `start_game`,
`packet.LevelChunk`/`packet.SubChunk` payloads → hex section data,
`packet.UpdateBlock` → `block_updates`, `packet.Text` → `text`,
`packet.MovePlayer` → `move_player_correction`. It was not landed in this
change because the development sandbox had no Go toolchain and no access
to the Go module proxy, so the code could not be compiled or tested there;
dropping in unverified translation code was judged worse than an honest,
buildable transport core. The C++ side of the contract is complete and
unit-tested over a loopback transport, so the remaining work is confined
to `bridge/` (plus `go.mod` requires). Realms/friends/NetherNet belong to
the same Go service and are likewise future work behind the same events.
