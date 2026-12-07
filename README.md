# LPF — Language Plugin Format

Fast, crash-isolated language intelligence for code editors: live diagnostics, semantic highlighting, hover documentation, go-to-definition, and completions without JSON parsing or UI stalls.

## What it provides

- **Zero-copy binary wire format (`src/wire`):** little-endian, 32-byte aligned frames, UTF-8 byte spans, packed result tables, and inline string pools with strict bounds validation.
- **Lock-free SPSC rings with atomic superseding:** editors write monotonic document revisions and query sequence numbers to a shared control block so providers abort stale work in one atomic read, with zero cancel messages per keystroke.
- **Crash-isolated transport and unified plugin ABI (`src/transport`):** the exact same binary ring runs over heap memory (in-process `.so`/`.dll`/`.module` plugins) or OS shared memory (`memfd` + process-shared futex on Linux) with instant child-crash detection, bounded restart, and document resynchronization.
- **Reference document store and provider (`src/doc_store`, `src/provider`, `src/provider_bin`):** working UTF-8 byte-diff buffer and native provider runnable both in-process and out-of-process.

## Architecture and intent

Read [src/md/README.md](src/md/README.md) for the design decisions, refused alternatives, wire specification, state machines, and Plume editor integration plan.
