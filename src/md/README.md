# lpf: intent

LPF (Language Plugin Format) replaces JSON-RPC LSP with a binary wire protocol, a lock-free shared-memory ring transport, and a minimal plugin ABI designed first for Plume and Formula, and implementable in any language. This folder follows <https://srcmd.org>: it records why LPF has its shape, which alternatives were refused, and which invariants must hold. For the formal wire, transport, and C-ABI specification, see [docs/README.md](../../docs/README.md).

## Overview

- **One wire format, two execution modes.** Every editor and every provider speaks the exact same 32-byte-aligned binary ring format inside one contiguous memory region (`Control_Header` + `Ring_A` + `Ring_B`).
  - **Out-of-process (default for resilience):** the region lives in OS shared memory (`memfd_create` + `mmap(MAP_SHARED)` on Linux; `CreateFileMappingW` + `MapViewOfFile` on Windows). A provider crash (`SIGSEGV`, abort, OOM) or ring corruption cannot crash the editor.
  - **In-process (minimum latency, trusted or embedded providers):** the exact same region lives in heap memory, attached via a single C-ABI vtable (`Lpf_Plugin_Vtable`).
- **UTF-8 byte offsets everywhere.** Every span is `(start: u32, len: u32)` in UTF-8 bytes. Line and column mapping stays an editor presentation detail.
- **Zero-message cancellation via shared atomics.** The shared control block holds monotonic revision words (`doc_rev[1024]`) and per-query latest request IDs (`latest_req[16]`). Providers check staleness with a single atomic load and drop superseded work without waiting on cancel frames in the ring.
- **Zero-syscall fast path.** Each direction pairs its ring cursor with an atomic wait flag (Dekker protocol). When the consumer is active during an edit burst, the producer makes zero kernel syscalls.
- **Freestanding wire core.** `src/wire` depends on no OS calls so the framing, ring, control block, and codecs compile on Linux, Windows, and Modus.

## Important subtleties

- **Host never trusts shared-memory metadata.** The host keeps ring offsets, capacities, and segment size in private memory. Before decoding any frame from `Ring_B`, the host validates cursors, copies the 32-byte header by value to prevent TOCTOU double-fetch races, and checks every record count and string pool slice against `payload_len`.
- **No wrap-around copies, no OS virtual-mirror hacks.** Every frame stride rounds up to 32 bytes (the exact size of `Msg_Header`), and every ring capacity is a power of two >= 4096. Whenever a frame does not fit before the end of the ring, the remaining tail is always >= 32 bytes, so a single `Pad` header fills the tail and the real frame starts contiguously at offset 0.
- **Large files stream in chunks.** `Doc_Open` and `Doc_Sync` carry `(total_bytes, chunk_offset)` and `FLAG_FINAL`. Files under half the ring capacity transfer in one frame; a 50 MB file streams cleanly without allocating a separate giant shared-memory pool.
- **Crash detection never hangs on futex.** An out-of-process provider that dies with `SIGKILL` or `SIGSEGV` will never wake the host futex. A lightweight process monitor waits on the child handle, marks `provider_state = .Crashed`, and wakes the host doorbell immediately with zero polling.

## File Index

- [architecture.md](architecture.md): irreducible constraints, explicit state machines, and refused designs
- [wire_format.md](wire_format.md): exact binary layout of `Control_Header`, `Msg_Header`, message kinds, and payload records
- [transport.md](transport.md): shared-memory lifecycle, Dekker zero-syscall doorbell, plugin C-ABI, corruption defense, and crash recovery
- [plume_integration.md](plume_integration.md): how Plume connects `text.Version` (`first_byte`), `trame:tasks`, `Hint`, and `Doc_View` to LPF with zero UI-thread blocking
