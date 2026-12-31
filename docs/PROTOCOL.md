# Obsidian protocol notes

Target: Minecraft Bedrock, wire protocol **2259** (game 1.26.70), matching Cinnabar's
`assets/bedrock-target.json`. These notes were derived from reading the reference implementations
(Cinnabar, gophertunnel v1.62.0, go-raknet); no code was copied. Implementation status is in ROADMAP.md.

## Transport
- RakNet (go-raknet): unconnected ping/pong, OpenConnectionRequest1/2, reliable ordered datagrams,
  fragmentation via split flag. Game packets ride RakNet frames.
- Packet ids: Login=1, PlayStatus=2, ServerToClientHandshake=3, ClientToServerHandshake=4,
  Disconnect=5, Text=9, StartGame=11, AddActor=13, MovePlayer=19, UpdateBlock=21, Interact=33,
  PlayerAction=36, Respawn=45, LevelChunk=58, ChangeDimension=61, SetPlayerGameType=62,
  RequestChunkRadius=69, CommandRequest=77, NetworkSettings=143, PlayerAuthInput=144, Chat=361.

## Batch framing (implemented: `src/protocol/src/batch.cpp`)
- Each transport payload starts with `0xfe`, then a compression byte once NetworkSettings is
  negotiated (0x00 Flate, 0x01 Snappy, 0xff none), then `[varuint32 len][packet]...`.
- Packet header: varuint32 = id | sender_subclient<<10 | recipient_subclient<<12.
- Max 812 packets per batch.

## Encryption (planned, not implemented yet)
- Server sends ServerToClientHandshake JWT (ES384, `x5u` = server public key, claim `salt`).
- Shared secret = ECDH(P-384 private, peer public); key = SHA-256(salt || shared_secret) (32 bytes).
- Cipher: AES-256-CTR, IV = key[0..12) || 00 00 00 02.
- Per batch: append an 8-byte checksum = first 8 bytes of
  SHA-256(LE64(send_counter) || bytes[1..] || key), then CTR-encrypt bytes[1..] (everything after 0xfe).
  The receiver verifies the same checksum with its own counter.

## Compression (planned)
- Flate is raw DEFLATE (Go flate level 6 on the sender); Snappy is an alternative selected by
  NetworkSettings. Decompressed size must be limited.

## SubChunk (implemented: `src/world/src/subchunk.cpp`)
- Version 8 or 9: `[version][layer_count]` (v9 adds `[y_index]`), then per layer:
  `flags` (bit0 = network runtime IDs, bits 1..7 = index width), packed `uint32` little-endian
  words (32/bits indices per word, no spanning), `varint32` palette size, `varint32` runtime IDs.
- Index order: `x << 8 | z << 4 | y`.
- Non-network (NBT) palettes are rejected until the block registry is implemented.

## Still to implement
- LevelChunk trailing data: biome palettes, border blocks, block entities (NBT).
- Login JWT chain verification and Xbox auth; NetworkSettings / ResourcePack exchange; StartGame.
