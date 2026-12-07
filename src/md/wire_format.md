# Wire format specification (v1.0)

All integers are little-endian. All offsets and lengths in source documents are UTF-8 byte counts (`u32`). All ring frames are aligned to 32 bytes (`FRAME_ALIGN = 32`).

## Shared region layout

```
Offset          Size           Contents
0               16,384         Control_Header (16 KiB)
16,384          ed_cap         Ring_A (Editor -> Provider, power of 2 >= 4096)
16,384+ed_cap   prov_cap       Ring_B (Provider -> Editor, power of 2 >= 4096)
```

Default capacities: `ed_cap = 2 MiB`, `prov_cap = 2 MiB` (total region = `4 MiB + 16 KiB`). Tests may configure smaller power-of-two rings down to `4 KiB`.

## Control_Header (16 KiB)

Cache lines separate immutable geometry, host-written atomics, and provider-written atomics to prevent false sharing.

- **Bytes 0..64 (immutable geometry, written by host before start):**
  - `magic: u32` = `0x3146_504C` (`"LPF1"`)
  - `version_major: u16` = `1`
  - `version_minor: u16` = `0`
  - `total_size: u64`
  - `ed_ring_offset: u32` (`16384`)
  - `ed_ring_capacity: u32` (power of 2)
  - `prov_ring_offset: u32` (`16384 + ed_ring_capacity`)
  - `prov_ring_capacity: u32` (power of 2)
  - `max_docs: u32` (`1024`)
  - `flags: u32`
  - `reserved: [24]u8`
- **Bytes 64..128 (host-written cache line):**
  - `host_state: Atomic(u32)` (`0=Init, 1=Running, 2=Closing, 3=Closed, 4=Dead`)
  - `ed_ring_tail: Atomic(u64)`
  - `prov_ring_head: Atomic(u64)`
  - `prov_doorbell: Atomic(u32)` (host increments and wakes provider)
  - `host_wait_flag: Atomic(u32)` (`1` while host reader sleeps)
  - `cancel_req_id: Atomic(u64)` (immediate explicit cancel slot)
- **Bytes 128..192 (provider-written cache line):**
  - `provider_state: Atomic(u32)` (`0=Init, 1=Ready, 2=Closing, 3=Closed, 4=Crashed`)
  - `prov_ring_tail: Atomic(u64)`
  - `ed_ring_head: Atomic(u64)`
  - `host_doorbell: Atomic(u32)` (provider increments and wakes host)
  - `prov_wait_flag: Atomic(u32)` (`1` while provider worker sleeps)
  - `provider_pid: Atomic(u32)`
- **Bytes 192..320:** `latest_req: [16]Atomic(u64)` indexed by `Query_Slot` (`Tokens=0, Hover=1, Definition=2, Completion=3, Signature=4, Symbols=5, References=6`).
- **Bytes 4096..12288:** `doc_rev: [1024]Atomic(u64)` indexed by `doc_id & 0x3FF`.
- **Bytes 12288..16384:** reserved zeroed.

## Frame header (`Msg_Header`, 32 bytes)

```
Offset  Type  Field
0       u32   magic        // 0x4D46_504C ("LPFM")
4       u16   kind         // Msg_Kind
6       u16   flags        // Msg_Flags bitmask
8       u32   payload_len  // exact byte count after this 32-byte header
12      u32   doc_id       // (gen << 16) | slot; 0 if session-level
16      u64   req_id       // monotonic request ID; 0 for pushes/notifications
24      u64   rev          // document revision; 0 if N/A
```

Frame stride in the ring is `align32(32 + payload_len)`. Padding bytes between `32 + payload_len` and `stride` are zeroed or ignored by readers.

### Frame flags (`Msg_Flags: u16`)

- `bit 0 (0x0001)` `FLAG_FINAL`: last chunk of a multi-chunk `Doc_Open` or `Doc_Sync` (always set for single-frame transfers).
- `bit 1 (0x0002)` `FLAG_TRUNCATED`: result list hit a provider cap.
- `bit 2 (0x0004)` `FLAG_PARTIAL`: incremental/viewport result rather than full document.

## Message kinds and payload layouts

Every variable-length payload stores fixed headers first, then packed record arrays, then a trailing byte/string pool. A `Str_Ref` is `{off: u32, len: u32}` relative to the start of that message's string pool. Every decoder verifies `off + len <= pool_len` using `u64` arithmetic.

### Framing

- `0x0000 Pad`: no decoded payload; advances ring cursor to offset 0 (`payload_len = remaining_to_end - 32`).

### Editor -> Provider (`0x0100..0x01FF`)

- `0x0100 Hello`: `Hello_Payload{proto_major: u16, proto_minor: u16, caps: u32, client_name: Str_Ref, root_path: Str_Ref}` + pool.
- `0x0101 Shutdown`: empty payload.
- `0x0102 Doc_Open` / `0x0104 Doc_Sync`: `Doc_Transfer_Header{total_bytes: u32, chunk_offset: u32, lang: Str_Ref, path: Str_Ref, chunk: Str_Ref}` + pool. (`lang` and `path` are populated on `chunk_offset == 0`.)
- `0x0103 Doc_Edit`: `Doc_Edit_Header{base_rev: u64, edit_count: u32, pool_len: u32}` + `[edit_count]Text_Edit{start: u32, old_len: u32, new_off: u32, new_len: u32}` + pool. Edits are sorted ascending by `start` in `base_rev` coordinates and do not overlap.
- `0x0105 Doc_Save`: empty payload.
- `0x0106 Doc_Close`: empty payload.
- `0x0107 Cancel`: `Cancel_Payload{target_req_id: u64}`.
- `0x0110 Query_Tokens`: `Query_Range_Payload{start: u32, len: u32}` (`len == 0` requests full document; non-zero requests viewport `[start, start+len)`).
- `0x0111 Query_Hover`: `Query_Pos_Payload{byte_offset: u32, aux: u32}`.
- `0x0112 Query_Definition`: `Query_Pos_Payload{byte_offset: u32, aux: u32}`.
- `0x0113 Query_Completion`: `Query_Completion_Payload{byte_offset: u32, trigger_kind: u8, trigger_char: u8, reserved: u16}`.
- `0x0114 Query_Signature`: `Query_Pos_Payload{byte_offset: u32, aux: u32}`.
- `0x0115 Query_Symbols`: `Query_Symbols_Payload{query: Str_Ref}` + pool (empty query = document symbols).
- `0x0116 Query_References`: `Query_Pos_Payload{byte_offset: u32, aux: u32}` (`aux & 1` = include declaration).

### Provider -> Editor (`0x0200..0x02FF`)

- `0x0200 Hello_Ack`: `Hello_Ack_Payload{proto_major: u16, proto_minor: u16, caps: u32, provider_name: Str_Ref}` + pool.
- `0x0201 Shutdown_Ack`: empty payload.
- `0x0202 Error_Response`: `Error_Payload{status: u32, reserved: u32, message: Str_Ref}` + pool.
- `0x0210 Diagnostics`: `List_Header{count: u32, pool_len: u32}` + `[count]Diagnostic_Record{start: u32, len: u32, severity: u8, flags: u8, reserved: u16, code: Str_Ref, message: Str_Ref, detail: Str_Ref}` + pool.
- `0x0211 Tokens_Result`: `Tokens_Header{base_byte: u32, count: u32}` + `[count]Semantic_Token{delta_start: u32, len: u32, kind: u16, mods: u16}`. (`delta_start` is relative to previous token's `start`, starting from `base_byte`.)
- `0x0212 Hover_Result`: `Hover_Payload{start: u32, len: u32, has_hover: u8, symbol_kind: u8, has_def: u8, reserved: u8, def_doc_id: u32, def_start: u32, def_len: u32, name: Str_Ref, signature: Str_Ref, doc: Str_Ref, def_path: Str_Ref}` + pool.
- `0x0213 Locations_Result`: `List_Header{count: u32, pool_len: u32}` + `[count]Location_Record{doc_id: u32, start: u32, len: u32, path: Str_Ref}` + pool.
- `0x0214 Completion_Result`: `Completion_Header{replace_start: u32, replace_len: u32, count: u32, pool_len: u32}` + `[count]Completion_Item{kind: u8, flags: u8, score: u16, label: Str_Ref, detail: Str_Ref, insert_text: Str_Ref}` + pool.
- `0x0215 Symbols_Result`: `List_Header{count: u32, pool_len: u32}` + `[count]Symbol_Record{start: u32, len: u32, sel_start: u32, sel_len: u32, kind: u8, reserved: [3]u8, parent_idx: i32, name: Str_Ref, detail: Str_Ref}` + pool.
- `0x0216 Progress`: `Progress_Payload{token_id: u32, phase: u8, percent: u8, reserved: u16, message: Str_Ref}` + pool.
- `0x0217 Signature_Result`: `Signature_Payload{has_sig: u8, param_count: u8, active_param: u16, label: Str_Ref, doc: Str_Ref}` + pool.
