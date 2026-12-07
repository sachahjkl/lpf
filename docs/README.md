# LPF v1.0 Specification

Normative protocol specification for **LPF (Language Plugin Format) v1.0**.

## Documents

| Document | Scope |
| --- | --- |
| [wire-format.md](wire-format.md) | Binary framing, shared memory layout, `Control_Header`, `Msg_Header`, opcodes, payload structs, enums, and bounds validation. |
| [transport.md](transport.md) | Contiguous SPSC rings, lock-free superseding, Dekker doorbells, OS shared memory handoff, state machines, and crash recovery. |
| [plugin-abi.md](plugin-abi.md) | C-ABI entry point, `Lpf_Plugin_Vtable` layout, threading modes, and plugin lifecycle. |

## Core Constants

| Constant | Value | Meaning |
| --- | --- | --- |
| `CONTROL_MAGIC` | `0x3146504C` (`"LPF1"`) | Control block magic (little-endian). |
| `MSG_MAGIC` | `0x4D46504C` (`"LPFM"`) | Ring frame header magic (little-endian). |
| `PROTO_MAJOR` / `PROTO_MINOR` | `1` / `0` | Wire protocol version. |
| `CONTROL_HEADER_SIZE` | `16384` (`0x4000`) | Fixed control block size in bytes. |
| `FRAME_ALIGN` | `32` | Frame alignment and `Msg_Header` size in bytes. |
| `MIN_RING_CAPACITY` | `4096` | Minimum power-of-two ring capacity in bytes. |
| `DEFAULT_RING_CAP` | `2097152` (`2 MiB`) | Default per-direction ring capacity. |
| `MAX_DOCS` | `1024` | Document revision table slots. |
| `MAX_QUERY_SLOTS` | `16` | Per-query-kind superseding slots. |
| `LPF_PLUGIN_ABI_VERSION` | `1` | C-ABI vtable version. |

## Design Rationale

See [src/md/README.md](../src/md/README.md) for design decisions, refused alternatives, and editor integration notes.
