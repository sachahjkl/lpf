# LPF v1.0 Wire Format Specification

## 1. Encoding Conventions

- **Byte order:** Little-endian for all multi-byte integers.
- **Text encoding:** UTF-8 without NUL terminators.
- **Document positions:** All spans use `(start: u32, len: u32)` in UTF-8 byte offsets. Line and column numbers do not appear on the wire.
- **Alignment:** Every ring frame starts on a 32-byte boundary. Every struct uses natural C alignment with explicit padding fields.
- **String pools:** Variable-length strings and byte slices live in a trailing byte pool at the end of a payload and are referenced by `Str_Ref`.

### Primitive Types

#### `Str_Ref` (8 bytes)

| Offset | Size | Type | Field | Description |
| --- | --- | --- | --- | --- |
| `0x00` | `4` | `u32` | `off` | Byte offset from the start of the payload's trailing byte pool. |
| `0x04` | `4` | `u32` | `len` | Length in bytes. |

#### `Span` (8 bytes)

| Offset | Size | Type | Field | Description |
| --- | --- | --- | --- | --- |
| `0x00` | `4` | `u32` | `start` | UTF-8 byte offset from start of document. |
| `0x04` | `4` | `u32` | `len` | Span length in UTF-8 bytes. |

#### `Doc_Id` Bit Layout (`u32`)

| Bits | Width | Field | Description |
| --- | --- | --- | --- |
| `0..9` | `10` | `slot` | Index into `Control_Header.doc_rev[0..1023]`. |
| `10..15` | `6` | `reserved` | Must be `0`. |
| `16..31` | `16` | `gen` | Generation counter incremented when a slot is reused. |

---

## 2. Shared Memory Region Layout

Both in-process and out-of-process transports map one contiguous byte region:

```text
Offset                       Size
0x0000                       16384 B (16 KiB)      Control_Header
ed_ring_offset (0x4000)      ed_ring_capacity      Ring_A (Editor -> Provider)
prov_ring_offset             prov_ring_capacity    Ring_B (Provider -> Editor)
```

Invariants:

- `ed_ring_capacity` and `prov_ring_capacity` must be powers of two `>= 4096`.
- `ed_ring_offset` must equal `16384`.
- `prov_ring_offset` must equal `16384 + ed_ring_capacity`.
- `total_size` must equal `16384 + ed_ring_capacity + prov_ring_capacity`.

---

## 3. `Control_Header` (16384 bytes)

Placed at region offset `0x0000`. Cache lines isolate host-written and provider-written atomics to prevent false sharing.

### Cache Line 0 (`0x0000..0x0040`) — Immutable Geometry (Host-initialized)

| Offset | Size | Type | Field | Value / Notes |
| --- | --- | --- | --- | --- |
| `0x0000` | `4` | `u32` | `magic` | `0x3146504C` (`"LPF1"`). |
| `0x0004` | `2` | `u16` | `version_major` | `1`. |
| `0x0006` | `2` | `u16` | `version_minor` | `0`. |
| `0x0008` | `8` | `u64` | `total_size` | Total region size in bytes. |
| `0x0010` | `4` | `u32` | `ed_ring_offset` | `0x4000` (`16384`). |
| `0x0014` | `4` | `u32` | `ed_ring_capacity` | Power of two `>= 4096`. |
| `0x0018` | `4` | `u32` | `prov_ring_offset` | `0x4000 + ed_ring_capacity`. |
| `0x001C` | `4` | `u32` | `prov_ring_capacity` | Power of two `>= 4096`. |
| `0x0020` | `4` | `u32` | `max_docs` | `1024`. |
| `0x0024` | `4` | `u32` | `flags` | Reserved; must be `0`. |
| `0x0028` | `24` | `[24]u8` | `pad_cl0` | Zero padding to 64-byte boundary. |

### Cache Line 1 (`0x0040..0x0080`) — Host-Written Atomics

| Offset | Size | Type | Field | Description |
| --- | --- | --- | --- | --- |
| `0x0040` | `4` | `Atomic(u32)` | `host_state` | `Host_State` enum. |
| `0x0044` | `4` | `Atomic(u32)` | `prov_doorbell` | Futex / wake counter incremented by host to wake provider. |
| `0x0048` | `8` | `Atomic(u64)` | `ed_ring_tail` | Monotonic byte write cursor for `Ring_A` (multiple of 32). |
| `0x0050` | `8` | `Atomic(u64)` | `prov_ring_head` | Monotonic byte read cursor for `Ring_B` (multiple of 32). |
| `0x0058` | `4` | `Atomic(u32)` | `host_wait_flag` | `1` when host is entering sleep; `0` otherwise. |
| `0x005C` | `4` | `u32` | `pad_cl1_a` | Alignment padding (`0`). |
| `0x0060` | `8` | `Atomic(u64)` | `cancel_req_id` | Last explicitly cancelled request ID (`0` = none). |
| `0x0068` | `24` | `[24]u8` | `pad_cl1_b` | Zero padding to 64-byte boundary. |

### Cache Line 2 (`0x0080..0x00C0`) — Provider-Written Atomics

| Offset | Size | Type | Field | Description |
| --- | --- | --- | --- | --- |
| `0x0080` | `4` | `Atomic(u32)` | `provider_state` | `Provider_State` enum (host monitor also writes `Crashed`/`Closed` on child exit). |
| `0x0084` | `4` | `Atomic(u32)` | `host_doorbell` | Futex / wake counter incremented by provider (or monitor) to wake host. |
| `0x0088` | `8` | `Atomic(u64)` | `prov_ring_tail` | Monotonic byte write cursor for `Ring_B` (multiple of 32). |
| `0x0090` | `8` | `Atomic(u64)` | `ed_ring_head` | Monotonic byte read cursor for `Ring_A` (multiple of 32). |
| `0x0098` | `4` | `Atomic(u32)` | `prov_wait_flag` | `1` when provider is entering sleep; `0` otherwise. |
| `0x009C` | `4` | `Atomic(u32)` | `provider_pid` | OS PID published by out-of-process provider on startup. |
| `0x00A0` | `32` | `[32]u8` | `pad_cl2` | Zero padding to 64-byte boundary. |

### Superseding Tables & Reserved Space (`0x00C0..0x4000`)

| Offset | Size | Type | Field | Description |
| --- | --- | --- | --- | --- |
| `0x00C0` | `128` | `[16]Atomic(u64)` | `latest_req` | Latest `req_id` per `Query_Slot` written by host. |
| `0x0140` | `3776` | `[3776]u8` | `pad_to_docs` | Zero padding to 4 KiB page boundary. |
| `0x1000` | `8192` | `[1024]Atomic(u64)` | `doc_rev` | Latest monotonic document revision per slot written by host. |
| `0x3000` | `4096` | `[4096]u8` | `reserved_tail` | Reserved for future versions; must be `0`. |

---

## 4. Frame Header (`Msg_Header`, 32 bytes)

Every frame in `Ring_A` and `Ring_B` consists of:

```text
[ Msg_Header (32 B) ][ Payload (payload_len B) ][ Zero Pad (0..31 B) ]
|<-------------------- stride = align32(32 + payload_len) ------------>|
```

| Offset | Size | Type | Field | Description |
| --- | --- | --- | --- | --- |
| `0x00` | `4` | `u32` | `magic` | `0x4D46504C` (`"LPFM"`). |
| `0x04` | `2` | `u16` | `kind` | `Msg_Kind` opcode. |
| `0x06` | `2` | `u16` | `flags` | Bitmask of `FLAG_*` values. |
| `0x08` | `4` | `u32` | `payload_len` | Unpadded payload length in bytes. |
| `0x0C` | `4` | `u32` | `doc_id` | Target `Doc_Id`, or `0` for session-level messages. |
| `0x10` | `8` | `u64` | `req_id` | Request identifier, or `0` for notifications. |
| `0x18` | `8` | `u64` | `rev` | Document revision associated with this frame. |

### Frame Flags (`flags: u16`)

| Bit | Name | Meaning |
| --- | --- | --- |
| `1 << 0` | `FLAG_FINAL` | Final chunk of a multi-frame transfer (`Doc_Open`, `Doc_Sync`). |
| `1 << 1` | `FLAG_TRUNCATED` | Result list was truncated at a limit. |
| `1 << 2` | `FLAG_PARTIAL` | Incremental or partial response; more frames follow. |

---

## 5. Message Kind Registry (`Msg_Kind: u16`)

### Framing

| Code | Name | Direction | Payload Struct |
| --- | --- | --- | --- |
| `0x0000` | `Pad` | Both | `payload_len` zero bytes spanning to end of ring. |

### Editor to Provider (`Ring_A`)

| Code | Name | Payload Struct |
| --- | --- | --- |
| `0x0100` | `Hello` | `Hello_Payload` + string pool |
| `0x0101` | `Shutdown` | Empty (`0` bytes) |
| `0x0102` | `Doc_Open` | `Doc_Transfer_Header` + byte pool (chunked until `FLAG_FINAL`) |
| `0x0103` | `Doc_Edit` | `Doc_Edit_Header` + `Text_Edit[edit_count]` + byte pool |
| `0x0104` | `Doc_Sync` | `Doc_Transfer_Header` + byte pool (chunked until `FLAG_FINAL`) |
| `0x0105` | `Doc_Save` | Empty (`0` bytes) |
| `0x0106` | `Doc_Close` | Empty (`0` bytes) |
| `0x0107` | `Cancel` | `Cancel_Payload` |
| `0x0110` | `Query_Tokens` | `Query_Range_Payload` |
| `0x0111` | `Query_Hover` | `Query_Pos_Payload` |
| `0x0112` | `Query_Definition` | `Query_Pos_Payload` |
| `0x0113` | `Query_Completion` | `Query_Completion_Payload` |
| `0x0114` | `Query_Signature` | `Query_Pos_Payload` |
| `0x0115` | `Query_Symbols` | `Query_Symbols_Payload` + string pool |
| `0x0116` | `Query_References` | `Query_Pos_Payload` |

### Provider to Editor (`Ring_B`)

| Code | Name | Payload Struct |
| --- | --- | --- |
| `0x0200` | `Hello_Ack` | `Hello_Ack_Payload` + string pool |
| `0x0201` | `Shutdown_Ack` | Empty (`0` bytes) |
| `0x0202` | `Error_Response` | `Error_Payload` + string pool |
| `0x0210` | `Diagnostics` | `List_Header` + `Diagnostic_Record[count]` + string pool |
| `0x0211` | `Tokens_Result` | `Tokens_Header` + `Semantic_Token[count]` |
| `0x0212` | `Hover_Result` | `Hover_Payload` + string pool |
| `0x0213` | `Locations_Result` | `List_Header` + `Location_Record[count]` + string pool |
| `0x0214` | `Completion_Result` | `Completion_Header` + `Completion_Item[count]` + string pool |
| `0x0215` | `Symbols_Result` | `List_Header` + `Symbol_Record[count]` + string pool |
| `0x0216` | `Progress` | `Progress_Payload` + string pool |

---

## 6. Enumerations and Bitmasks

### Capabilities (`caps: u32`)

| Bit | Name |
| --- | --- |
| `1 << 0` | `CAP_DIAGNOSTICS` |
| `1 << 1` | `CAP_TOKENS` |
| `1 << 2` | `CAP_HOVER` |
| `1 << 3` | `CAP_DEFINITION` |
| `1 << 4` | `CAP_COMPLETION` |
| `1 << 5` | `CAP_SIGNATURE` |
| `1 << 6` | `CAP_SYMBOLS` |
| `1 << 7` | `CAP_REFERENCES` |

### `Query_Slot` (`u32`, index into `Control_Header.latest_req`)

| Value | Name |
| --- | --- |
| `0` | `Tokens` |
| `1` | `Hover` |
| `2` | `Definition` |
| `3` | `Completion` |
| `4` | `Signature` |
| `5` | `Symbols` |
| `6` | `References` |

### `Severity` (`u8`)

| Value | Name |
| --- | --- |
| `1` | `Error` |
| `2` | `Warning` |
| `3` | `Info` |
| `4` | `Hint` |

### `Token_Kind` (`u16`) and `TOKEN_MOD_*` (`u16`)

| Value | `Token_Kind` | Value | `Token_Kind` | Bit | Modifier |
| --- | --- | --- | --- | --- | --- |
| `0` | `Plain` | `8` | `Parameter` | `1 << 0` | `TOKEN_MOD_DECLARATION` |
| `1` | `Keyword` | `9` | `Field` | `1 << 1` | `TOKEN_MOD_DEFINITION` |
| `2` | `Str` | `10` | `Constant` | `1 << 2` | `TOKEN_MOD_READONLY` |
| `3` | `Comment` | `11` | `Directive` | `1 << 3` | `TOKEN_MOD_DEPRECATED` |
| `4` | `Func` | `12` | `Operator` | | |
| `5` | `Type` | `13` | `Namespace` | | |
| `6` | `Number` | `14` | `Enum_Member` | | |
| `7` | `Variable` | | | | |

### `Completion_Kind` (`u8`), `Symbol_Kind` (`u8`), `Status_Code` (`u32`)

| Value | `Completion_Kind` | `Symbol_Kind` | `Status_Code` |
| --- | --- | --- | --- |
| `0` | `Text` | `File` | `Ok` |
| `1` | `Function` | `Module` | `Cancelled` |
| `2` | `Variable` | `Struct` | `Stale` |
| `3` | `Field` | `Enum` | `Unsupported` |
| `4` | `Type` | `Function` | `Bad_Request` |
| `5` | `Keyword` | `Variable` | `Not_Found` |
| `6` | `Constant` | `Constant` | `Internal` |
| `7` | `Module` | `Field` | |
| `8` | `Snippet` | | |

---

## 7. Payload Record Layouts

### `Hello_Payload` (24 bytes + pool)

| Offset | Size | Type | Field |
| --- | --- | --- | --- |
| `0x00` | `2` | `u16` | `proto_major` |
| `0x02` | `2` | `u16` | `proto_minor` |
| `0x04` | `4` | `u32` | `caps` |
| `0x08` | `8` | `Str_Ref` | `client_name` |
| `0x10` | `8` | `Str_Ref` | `root_path` |

### `Hello_Ack_Payload` (16 bytes + pool)

| Offset | Size | Type | Field |
| --- | --- | --- | --- |
| `0x00` | `2` | `u16` | `proto_major` |
| `0x02` | `2` | `u16` | `proto_minor` |
| `0x04` | `4` | `u32` | `caps` |
| `0x08` | `8` | `Str_Ref` | `provider_name` |

### `Doc_Transfer_Header` (32 bytes + pool)

Used by `Doc_Open` and `Doc_Sync`. Files larger than one frame stream as sequential chunks with ascending `chunk_offset` until a frame sets `FLAG_FINAL`. `lang` and `path` appear in the first chunk (`chunk_offset == 0`) and can be empty in subsequent chunks.

| Offset | Size | Type | Field |
| --- | --- | --- | --- |
| `0x00` | `4` | `u32` | `total_bytes` |
| `0x04` | `4` | `u32` | `chunk_offset` |
| `0x08` | `8` | `Str_Ref` | `lang` |
| `0x10` | `8` | `Str_Ref` | `path` |
| `0x18` | `8` | `Str_Ref` | `chunk` |

Validation rule: `u64(chunk_offset) + u64(chunk.len) <= u64(total_bytes)`.

### `Doc_Edit_Header` (16 bytes) + `Text_Edit` (16 bytes each) + pool

`Doc_Edit_Header`:

| Offset | Size | Type | Field |
| --- | --- | --- | --- |
| `0x00` | `8` | `u64` | `base_rev` |
| `0x08` | `4` | `u32` | `edit_count` |
| `0x0C` | `4` | `u32` | `pool_len` |

`Text_Edit`:

| Offset | Size | Type | Field |
| --- | --- | --- | --- |
| `0x00` | `4` | `u32` | `start` (UTF-8 byte offset in `base_rev`) |
| `0x04` | `4` | `u32` | `old_len` (deleted UTF-8 byte count) |
| `0x08` | `4` | `u32` | `new_off` (offset in trailing pool) |
| `0x0C` | `4` | `u32` | `new_len` (inserted UTF-8 byte count) |

Validation rules:
- `16 + u64(edit_count) * 16 + u64(pool_len) == u64(payload_len)`.
- Edits must be sorted in ascending non-overlapping order: for every `i > 0`, `edits[i].start >= edits[i-1].start + edits[i-1].old_len`.
- If `base_rev` does not match the provider's stored revision, the provider must reject the edit and wait for `Doc_Sync`.

### Fixed-Size Request Payloads (8 bytes each)

| Struct | Offset `0x00` | Offset `0x04` |
| --- | --- | --- |
| `Cancel_Payload` | `target_req_id: u64` (8 B) | — |
| `Query_Range_Payload` | `start: u32` (4 B) | `len: u32` (4 B) |
| `Query_Pos_Payload` | `byte_offset: u32` (4 B) | `aux: u32` (4 B) |
| `Query_Completion_Payload` | `byte_offset: u32` (4 B) | `trigger_kind: u8`, `trigger_char: u8`, `reserved: u16` |
| `Query_Symbols_Payload` | `query: Str_Ref` (8 B) + pool | — |

### `Error_Payload` (16 bytes + pool)

| Offset | Size | Type | Field |
| --- | --- | --- | --- |
| `0x00` | `4` | `u32` | `status` (`Status_Code`) |
| `0x04` | `4` | `u32` | `reserved` (`0`) |
| `0x08` | `8` | `Str_Ref` | `message` |

### `List_Header` (8 bytes)

Shared header for `Diagnostics`, `Locations_Result`, and `Symbols_Result`.

| Offset | Size | Type | Field |
| --- | --- | --- | --- |
| `0x00` | `4` | `u32` | `count` |
| `0x04` | `4` | `u32` | `pool_len` |

### `Diagnostic_Record` (36 bytes)

| Offset | Size | Type | Field |
| --- | --- | --- | --- |
| `0x00` | `4` | `u32` | `start` |
| `0x04` | `4` | `u32` | `len` |
| `0x08` | `1` | `u8` | `severity` (`Severity`) |
| `0x09` | `1` | `u8` | `flags` |
| `0x0A` | `2` | `u16` | `reserved` (`0`) |
| `0x0C` | `8` | `Str_Ref` | `code` |
| `0x14` | `8` | `Str_Ref` | `message` |
| `0x1C` | `8` | `Str_Ref` | `detail` |

### `Tokens_Header` (8 bytes) + `Semantic_Token` (12 bytes each)

`Tokens_Header`:

| Offset | Size | Type | Field |
| --- | --- | --- | --- |
| `0x00` | `4` | `u32` | `base_byte` (starting UTF-8 byte offset) |
| `0x04` | `4` | `u32` | `count` |

`Semantic_Token`:

| Offset | Size | Type | Field |
| --- | --- | --- | --- |
| `0x00` | `4` | `u32` | `delta_start` (byte delta from previous token's start, or from `base_byte` for token 0) |
| `0x04` | `4` | `u32` | `len` (token length in UTF-8 bytes) |
| `0x08` | `2` | `u16` | `kind` (`Token_Kind`) |
| `0x0A` | `2` | `u16` | `mods` (`TOKEN_MOD_*` bitmask) |

### `Hover_Payload` (56 bytes + pool)

| Offset | Size | Type | Field |
| --- | --- | --- | --- |
| `0x00` | `4` | `u32` | `start` (hovered symbol span start) |
| `0x04` | `4` | `u32` | `len` (hovered symbol span length) |
| `0x08` | `1` | `u8` | `has_hover` (`0` = no symbol at offset, `1` = valid) |
| `0x09` | `1` | `u8` | `symbol_kind` (`Symbol_Kind`) |
| `0x0A` | `1` | `u8` | `has_def` (`0` = no definition target, `1` = valid) |
| `0x0B` | `1` | `u8` | `reserved` (`0`) |
| `0x0C` | `4` | `u32` | `def_doc_id` |
| `0x10` | `4` | `u32` | `def_start` |
| `0x14` | `4` | `u32` | `def_len` |
| `0x18` | `8` | `Str_Ref` | `name` |
| `0x20` | `8` | `Str_Ref` | `signature` |
| `0x28` | `8` | `Str_Ref` | `doc` |
| `0x30` | `8` | `Str_Ref` | `def_path` |

### `Location_Record` (20 bytes)

| Offset | Size | Type | Field |
| --- | --- | --- | --- |
| `0x00` | `4` | `u32` | `doc_id` |
| `0x04` | `4` | `u32` | `start` |
| `0x08` | `4` | `u32` | `len` |
| `0x0C` | `8` | `Str_Ref` | `path` |

### `Completion_Header` (16 bytes) + `Completion_Item` (28 bytes each) + pool

`Completion_Header`:

| Offset | Size | Type | Field |
| --- | --- | --- | --- |
| `0x00` | `4` | `u32` | `replace_start` |
| `0x04` | `4` | `u32` | `replace_len` |
| `0x08` | `4` | `u32` | `count` |
| `0x0C` | `4` | `u32` | `pool_len` |

`Completion_Item`:

| Offset | Size | Type | Field |
| --- | --- | --- | --- |
| `0x00` | `1` | `u8` | `kind` (`Completion_Kind`) |
| `0x01` | `1` | `u8` | `flags` |
| `0x02` | `2` | `u16` | `score` |
| `0x04` | `8` | `Str_Ref` | `label` |
| `0x0C` | `8` | `Str_Ref` | `detail` |
| `0x14` | `8` | `Str_Ref` | `insert_text` |

### `Symbol_Record` (40 bytes)

| Offset | Size | Type | Field |
| --- | --- | --- | --- |
| `0x00` | `4` | `u32` | `start` |
| `0x04` | `4` | `u32` | `len` |
| `0x08` | `4` | `u32` | `sel_start` |
| `0x0C` | `4` | `u32` | `sel_len` |
| `0x10` | `1` | `u8` | `kind` (`Symbol_Kind`) |
| `0x11` | `3` | `[3]u8` | `reserved` (`0`) |
| `0x14` | `4` | `i32` | `parent_idx` (`-1` for top-level symbols) |
| `0x18` | `8` | `Str_Ref` | `name` |
| `0x20` | `8` | `Str_Ref` | `detail` |

### `Progress_Payload` (16 bytes + pool)

| Offset | Size | Type | Field |
| --- | --- | --- | --- |
| `0x00` | `4` | `u32` | `token_id` |
| `0x04` | `1` | `u8` | `phase` (`0` = begin, `1` = report, `2` = end) |
| `0x05` | `1` | `u8` | `percent` (`0..100`) |
| `0x06` | `2` | `u16` | `reserved` (`0`) |
| `0x08` | `8` | `Str_Ref` | `message` |

---

## 8. Untrusted-Peer Validation Rules

Shared memory is writable by an out-of-process provider. A conforming host must enforce all rules below before trusting any received byte:

1. **Private geometry:** Cache `total_size`, `ed_ring_offset`, `ed_ring_capacity`, `prov_ring_offset`, and `prov_ring_capacity` in host-private memory at initialization. Never re-read geometry fields from shared memory.
2. **Cursor bounds:** Reject the ring as `Corrupt_Cursor` if `tail < head`, `(tail - head) > capacity`, `(head & 31) != 0`, or `(tail & 31) != 0`.
3. **TOCTOU defense:** Copy `Msg_Header` by value once from shared memory into local memory, validate `magic`, `kind`, and `payload_len`, and copy the payload into caller-owned scratch memory before decoding.
4. **Overflow-safe size checks:** Compute `u64(header_size) + u64(count) * u64(record_size) + u64(pool_len)` in 64-bit arithmetic and require exact equality with `u64(payload_len)`.
5. **String slice bounds:** For every `Str_Ref`, require `u64(off) + u64(len) <= u64(pool_len)`.
6. **Fault containment:** Any `Corrupt_Cursor` or `Corrupt_Frame` triggers immediate child termination, channel teardown, and recovery through the supervisor.
