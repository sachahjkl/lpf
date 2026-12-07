<p align="center">
  <img src="assets/logo.svg" width="128" height="128" alt="LPF logo">
</p>

<h1 align="center">LPF</h1>

<p align="center">
  <strong>Crash-isolated language intelligence for code editors.</strong>
</p>

<p align="center">
  <a href="docs/README.md"><img src="https://img.shields.io/badge/protocol-v1.0-38BDF8" alt="Protocol v1.0"></a>
  <a href="LICENSE"><img src="https://img.shields.io/badge/license-MIT-2563EB" alt="MIT License"></a>
</p>

---

## Contents

- [Features](#features)
- [Memory Layout](#memory-layout)
- [Frame Format](#frame-format)
- [Message Opcodes](#message-opcodes)
- [Execution Modes](#execution-modes)
- [Specification](#specification)
- [Repository Layout](#repository-layout)
- [Build and Test](#build-and-test)

## Features

- **Zero-copy binary frames:** little-endian, 32-byte aligned, UTF-8 byte spans, packed tables, inline string pools.
- **Lock-free SPSC rings:** contiguous frames (`Pad` wrap sentinel), zero heap allocation on the hot path.
- **Atomic superseding:** shared `doc_rev[1024]` and `latest_req[16]` words abort stale work in one atomic load without cancel frames.
- **Zero-syscall burst path:** Dekker wait-flag barrier skips futex wakes while the peer is active.
- **Crash isolation and recovery:** out-of-process `memfd` shared memory, instant crash detection, `3 crashes / 10 s` circuit breaker, automatic document resync.
- **Unified C-ABI:** the same binary ring runs over OS shared memory or in-process heap memory via one 64-byte vtable (`Lpf_Plugin_Vtable`).
- **Untrusted-peer defense:** host-private geometry, copy-by-value headers (TOCTOU-safe), 64-bit bounds validation on every count and `Str_Ref`.
- **Freestanding wire core:** `src/wire` has zero OS dependencies.

## Memory Layout

One contiguous region (`Control_Header` + `Ring_A` + `Ring_B`):

```text
0x0000                       16384 B (16 KiB)      Control_Header
0x4000                       ed_ring_capacity      Ring_A (Editor -> Provider)
0x4000 + ed_ring_capacity    prov_ring_capacity    Ring_B (Provider -> Editor)
```

### `Control_Header` Summary (`16384` bytes)

| Offset | Size | Region | Owner |
| --- | --- | --- | --- |
| `0x0000` | `64` | Geometry (`magic = "LPF1"`, version, ring offsets & capacities, `max_docs = 1024`) | Host (immutable) |
| `0x0040` | `64` | `host_state`, `prov_doorbell`, `ed_ring_tail`, `prov_ring_head`, `host_wait_flag`, `cancel_req_id` | Host (atomic) |
| `0x0080` | `64` | `provider_state`, `host_doorbell`, `prov_ring_tail`, `ed_ring_head`, `prov_wait_flag`, `provider_pid` | Provider (atomic) |
| `0x00C0` | `128` | `latest_req[16]` — latest request ID per `Query_Slot` | Host (atomic) |
| `0x0140` | `3776` | Zero padding to 4 KiB page boundary | — |
| `0x1000` | `8192` | `doc_rev[1024]` — latest monotonic revision per document slot | Host (atomic) |
| `0x3000` | `4096` | Reserved tail (zero) | — |

## Frame Format

```text
[ Msg_Header (32 B) ][ Payload (payload_len B) ][ Zero Pad (0..31 B) ]
|<------------------- stride = align32(32 + payload_len) ------------>|
```

### `Msg_Header` (`32` bytes)

| Offset | Size | Type | Field | Notes |
| --- | --- | --- | --- | --- |
| `0x00` | `4` | `u32` | `magic` | `0x4D46504C` (`"LPFM"`) |
| `0x04` | `2` | `u16` | `kind` | `Msg_Kind` opcode |
| `0x06` | `2` | `u16` | `flags` | `FLAG_FINAL`, `FLAG_TRUNCATED`, `FLAG_PARTIAL` |
| `0x08` | `4` | `u32` | `payload_len` | Unpadded payload size in bytes |
| `0x0C` | `4` | `u32` | `doc_id` | `(gen << 16) \| (slot & 0x3FF)` |
| `0x10` | `8` | `u64` | `req_id` | Request ID (`0` for notifications) |
| `0x18` | `8` | `u64` | `rev` | Document revision |

## Message Opcodes

| Range | Direction | Opcodes |
| --- | --- | --- |
| `0x0000` | Both | `Pad` |
| `0x0100..0x0107` | Editor -> Provider | `Hello`, `Shutdown`, `Doc_Open`, `Doc_Edit`, `Doc_Sync`, `Doc_Save`, `Doc_Close`, `Cancel` |
| `0x0110..0x0116` | Editor -> Provider | `Query_Tokens`, `Query_Hover`, `Query_Definition`, `Query_Completion`, `Query_Signature`, `Query_Symbols`, `Query_References` |
| `0x0200..0x0202` | Provider -> Editor | `Hello_Ack`, `Shutdown_Ack`, `Error_Response` |
| `0x0210..0x0216` | Provider -> Editor | `Diagnostics`, `Tokens_Result`, `Hover_Result`, `Locations_Result`, `Completion_Result`, `Symbols_Result`, `Progress` |

## Execution Modes

| Mode | Backing Memory | Doorbell | Crash Isolation | Attachment |
| --- | --- | --- | --- | --- |
| Out-of-process (default) | Linux `memfd` + `mmap` (`MAP_SHARED`) | Process-shared `futex` | Full process boundary + supervisor recovery | `--lpf-fd <fd> --lpf-size <bytes>` |
| In-process | Heap slice | `futex` / `Lpf_Wake_Fn` | Shared address space | `lpf_plugin_entry()` -> `Lpf_Plugin_Vtable` |

## Specification

| Document | Contents |
| --- | --- |
| [docs/README.md](docs/README.md) | Protocol v1.0 index and core constants |
| [docs/wire-format.md](docs/wire-format.md) | Full byte-offset tables for `Control_Header`, `Msg_Header`, every payload struct, enums, and validation rules |
| [docs/transport.md](docs/transport.md) | SPSC ring framing, atomic superseding, Dekker doorbells, OS handoff, state machines, and crash recovery |
| [docs/plugin-abi.md](docs/plugin-abi.md) | C-ABI `Lpf_Plugin_Vtable` layout and threading contract |
| [src/md/README.md](src/md/README.md) | Architecture intent, design decisions, and refused alternatives |

## Repository Layout

| Path | Role |
| --- | --- |
| `docs/` | Formal LPF v1.0 protocol specification |
| `src/wire/` | Freestanding types, control block, SPSC ring, and bounds-checked codecs |
| `src/transport/` | Shared memory, futex doorbells, C-ABI plugin interface, and child supervisor |
| `src/doc_store/` | Chunked UTF-8 byte-diff document store |
| `src/provider/` | Reference native language provider library |
| `src/provider_bin/` | Out-of-process reference provider executable |
| `src/tests/` | Unit, wire-corruption, and mid-session `SIGKILL` recovery tests |
| `src/bench/` | 100k-line 120 Hz stress benchmark |

## Build and Test

Enter the development shell with `nix develop`:

```sh
# Unit, corruption, and crash-recovery tests
formula test src/tests

# Out-of-process reference provider binary
formula build src/provider_bin -o build/lpf_provider

# Release 100k-line stress benchmark
formula --release build src/bench -o build/lpf_bench && ./build/lpf_bench
```
