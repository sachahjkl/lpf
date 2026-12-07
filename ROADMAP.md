# Roadmap

## Now

- **Wire format and lock-free SPSC ring.** Define the binary framing, 32-byte aligned contiguous ring buffer, atomic revision superseding table, and bounds-checked decoders in freestanding Formula ([src/md/wire_format.md](src/md/wire_format.md)).
- **Unified in-process and out-of-process transport.** Implement shared-memory channels (`memfd` + process-shared futex on Linux), the minimal C-ABI plugin vtable, and crash-isolated child process supervision with automatic recovery ([src/md/transport.md](src/md/transport.md)).
- **Reference provider and day-one stress test.** Ship a working native provider that emits diagnostics, semantic tokens, hover, definitions, and completions, verified against a 100,000-line 120 Hz edit benchmark and mid-edit crash injection.

## Next

- **Plume editor integration.** Add `first_byte` per block to Plume's `text.Version`, connect Plume's background worker to LPF channels, and render live diagnostics, semantic tokens, hover, go-to-definition, and completions ([src/md/plume_integration.md](src/md/plume_integration.md)).
- **Windows shared-memory transport.** Implement `CreateFileMappingW`, `MapViewOfFile`, inherited Win32 event doorbells, and Job Object lifetime binding in `src/transport/shm_windows.fm`.
- **Native Formula compiler provider.** Wrap Formula's parallel `src/checker/` directly behind an LPF provider for sub-millisecond Formula diagnostics, types, definitions, and completions.
- **Project automation tool.** Add `tools/lpftool` to check `CHANGELOG.md`, `changelog.d/`, and `ROADMAP.md`, assemble releases, and run tests and benchmarks.

## Later

- **Legacy LSP bridge process.** Translate standard JSON-RPC LSP servers (`clangd`, `rust-analyzer`, `ols`, `pyright`) into LPF binary rings inside an isolated bridge process so editors speak only LPF.
- **Workspace-wide queries and edits.** Add rename, code actions, formatting, workspace symbols, and cross-file references.
- **Cross-language reference bindings.** Generate and verify C header (`lpf.h`) and Rust crate definitions from the canonical wire specification.

## Maybe

- **Modus `.module` loader transport.** Load LPF providers directly as Modus native modules once Plume or an editor runs on Modus; open on whether Modus uses in-process shared address spaces or isolated capability segments.
