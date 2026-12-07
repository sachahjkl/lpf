<p align="center">
  <img src="assets/logo.svg" width="128" height="128" alt="LPF logo">
</p>

<h1 align="center">LPF — Language Plugin Format</h1>

<p align="center">
  <strong>Live diagnostics, syntax highlighting, hover details, go-to-definition, and completions for code editors, isolated against plugin crashes.</strong>
</p>

<p align="center">
  <a href="LICENSE"><img src="https://img.shields.io/badge/license-MIT-blue" alt="MIT License"></a>
</p>

---

## What it provides

- **Zero-copy binary wire format (`src/wire`):** little-endian, 32-byte aligned frames, UTF-8 byte spans, packed result tables, and inline string pools with strict bounds checks.
- **Lock-free rings with atomic superseding:** the editor writes monotonic document revisions and query sequence numbers to a shared control block. A provider aborts stale work in one atomic read without cancel messages per keystroke.
- **Crash-isolated transport and unified plugin ABI (`src/transport`):** the same binary ring runs over heap memory for in-process plugins or OS shared memory (`memfd` and process-shared futex on Linux) for out-of-process providers, with crash detection, bounded restarts, and document resynchronization.
- **Reference document store and provider (`src/doc_store`, `src/provider`, `src/provider_bin`):** a chunked UTF-8 byte-diff buffer and a native provider that runs in-process or as a child process.

## Build and test

Enter the development shell with `nix develop`, then run:

```sh
# Run unit and integration tests (including mid-session crash recovery)
formula test src/tests

# Build the out-of-process reference provider binary
formula build src/provider_bin -o build/lpf_provider

# Run the release 100k-line benchmark
formula --release build src/bench -o build/lpf_bench && ./build/lpf_bench
```

## Architecture and intent

Read [src/md/README.md](src/md/README.md) for design decisions, refused alternatives, wire layout, state machines, and editor integration details.
