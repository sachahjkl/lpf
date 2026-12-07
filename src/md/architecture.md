# Architecture and state machines

LPF reduces editor-to-language-server communication to four irreducible constraints:

1. **Zero UI-thread blocking.** The editor pushes edits and drains responses on background workers. Frame rendering reads cached snapshots only.
2. **Crash and corruption isolation.** A buggy or adversarial provider crashing or scribbling garbage over shared memory must never kill, stall, or corrupt the editor process.
3. **Sub-millisecond hot path.** Keystrokes carry UTF-8 byte diffs (~48 bytes), coalesce automatically, make zero syscalls under burst load, and incur zero JSON parsing or UTF-16 conversion.
4. **One format across all languages and runtimes.** Plain little-endian POD records and a single SPSC byte ring work identically in-process, out-of-process, in Formula, C, Rust, Zig, or behind a legacy LSP bridge.

## Refused designs

- **Virtually mirrored circular buffers (`mmap(MAP_FIXED)` / `VirtualAlloc2`).** Virtual mirroring fails on plain heap buffers (in-process plugins, unit tests, freestanding Modus) and adds OS-specific placeholder races on Windows. Aligning frames to 32 bytes with a `Pad` sentinel gives zero-copy contiguous frames on every memory backing with 10 lines of portable code.
- **Separate 64-byte descriptor ring + shared payload slab.** Two circular buffers per direction create two full conditions, two cursor pairs, and head-of-line mismatch bugs. One contiguous byte ring per direction keeps one `head` and one `tail` atomic.
- **Double-buffered full-document snapshots in shared memory.** Plume stores documents as immutable 16 KB line blocks (`plume_text.Version`). Maintaining a flat SHM mirror on every keystroke would copy 100 MB per edit. Byte-range `Doc_Edit` batches copy only changed bytes, and `Doc_Sync` handles full resets or crash recovery.
- **Synchronous in-process fast-path calls.** Exposing direct blocking calls on plugins creates two divergent code paths and tempts callers to block the UI thread. Both in-process and out-of-process providers attach to the exact same ring channel.
- **Session-global path/symbol string intern tables.** Stateful cross-process intern tables complicate eviction, ordering, and crash recovery. Open documents use compact `Doc_Id` (`u32`) handles; unopened paths and response strings live in per-message inline string pools validated in O(1).

## Explicit state machines

### 1. Session supervisor (host side)

```
Stopped -> Starting -> Handshaking -> Ready -> Draining -> Stopped
  Starting | Handshaking | Ready --(crash or protocol fault)--> Crashed
  Crashed --(within crash budget)--> Recovering -> Starting
  Crashed --(crash budget exhausted)--> Failed
```

- **Crash budget:** at most 3 crashes within a 10-second window trigger automatic recovery with bounded backoff (50 ms, 200 ms, 500 ms). A fourth crash transitions the session to `Failed` so a broken binary cannot fork-bomb the system.
- **Recovery resync:** on re-entering `Ready`, the supervisor replays `Doc_Open` (chunked if large) for every tracked open document at its current revision before dispatching new queries.

### 2. Document sync (per session, per `Doc_Id`)

```
Closed -> Opening_Chunked -> Synced -> Closing -> Closed
Synced -> Resyncing_Chunked -> Synced
```

- `Doc_Id` packs `(generation: u16 << 16) | (slot: u16)` for `slot < MAX_DOCS` (1024).
- Closing a document frees its slot; reopening increments `generation`.
- `Control_Header.doc_rev[slot]` holds a strictly monotonic `u64` revision across the session so stale checks never suffer from ABA on slot reuse.

### 3. SPSC ring (per direction)

- Producer owns `tail` (`u64` monotonic byte cursor, multiple of 32); reads `head` with `.Acquire`.
- Consumer owns `head` (`u64` monotonic byte cursor, multiple of 32); reads `tail` with `.Acquire`.
- Invariants: `0 <= tail - head <= capacity`, `head % 32 == 0`, `tail % 32 == 0`.
- Producer writes payload and header before `tail.store(new_tail, .Seq_Cst)`.
- Consumer copies header by value, validates `magic`, `payload_len`, and stride, consumes or snapshots payload, then calls `head.store(new_head, .Release)`.

### 4. In-flight query (per `req_id`)

```
Queued -> Running -> Completed | Superseded | Cancelled | Failed
```

- A query is **Superseded** as soon as `ctrl.doc_rev[slot] > req.rev` or `ctrl.latest_req[query_slot] > req.req_id`. Providers poll this condition before and during heavy passes and drop superseded queries without waiting for a `Cancel` frame.
- Background passes (full-file diagnostics) also check `wire.ring_has_data(ed_ring)` periodically and **yield** immediately when an interactive query (`Query_Tokens`, `Query_Hover`, `Query_Definition`, `Query_Completion`) arrives on the same revision, keeping interactive p99 latency under 1 ms on 100,000-line files.
