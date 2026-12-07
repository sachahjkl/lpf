# lpf

LPF (Language Plugin Format) is a binary protocol, shared-memory ring transport, and loadable plugin ABI for fast, crash-isolated language intelligence in code editors.

Read first: [README.md](README.md), [src/md/README.md](src/md/README.md) (the intent), and [ROADMAP.md](ROADMAP.md).

## Build and test

Enter the development shell with `nix develop` (provides the pinned `formula` compiler and `prek` hooks).

- Run all unit and integration tests: `formula test src/tests`
- Build the out-of-process reference provider binary: `formula build src/provider_bin -o build/lpf_provider`
- Run the release stress benchmark: `formula --release build src/bench -o build/lpf_bench && ./build/lpf_bench`
- Check Nix flake and hooks: `nix flake check "path:$PWD" --no-write-lock-file`

## Rules

- Keep `src/wire` freestanding with zero OS dependencies so it builds on Linux, Windows, and Modus.
- Put platform code in files with a system suffix: `*_linux.fm`, `*_windows.fm`, `*_other.fm`.
- Never trust bytes written by a provider into shared memory: keep ring geometry local to the host, copy headers by value before checking, and validate every cursor, count, offset, and length before reading.
- Never block an editor UI thread: all transport waits, spawns, and recovery run on worker threads.
- Comments and commit messages are in English. Comments explain why, not what.
- Commits use author and committer `sachahjkl <sacha@sacha.house>` with no attribution trailer and no session link.

## Changelog

- `CHANGELOG.md` follows Keep a Changelog and semantic versioning. Do not edit it by hand.
- Record each user-visible change as one fragment in `changelog.d/` (`changelog.d/README.md` specifies the format) in the same commit as the change.
- Omit fragments for changes with no user-visible effect.

## Roadmap

- `ROADMAP.md`, beside `CHANGELOG.md`, holds planned work: `# Roadmap`, then `## Now`, `## Next`, and `## Later`, each a list, with an optional `## Maybe` last.
- Start each entry with a short bold summary and one or two sentences on what it gives the user. Give no dates and no front matter.
- Remove a completed entry in the same commit as its changelog fragment.

## Intent

This project follows <https://srcmd.org>, with Markdown in `src/md`. Read `src/md/README.md` first.

- Update the intent file first, then derive the code and tests. A design change updates its intent file in the same commit.
- Record what the code cannot show: purpose, design decisions, refused alternatives, and subtle invariants.
- List and link every file in `src/md/README.md` under `## File Index`.

## Key prompts

Apply these before writing code:

- "Exercise abstract thinking when considering this task."
- "Reduce this problem to its irreducible constraints and rebuild it from zero."
- "What would a principal architect immediately rewrite before even starting this?"
- "Design the single test that breaks this design on day one."
- "What higher-level abstraction would make this entire problem disappear?"
- "Find all of the implicit state machines in my app."
