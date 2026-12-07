# Plume editor integration

This document records the exact boundary between Plume (`/home/sacha/Projects/plume`) and LPF so the wire format matches Plume's real data structures with zero glue impedance.

## Mapping Plume `text.Version` to UTF-8 byte offsets

Plume stores every open document as an immutable array of ~16 KB line blocks (`plume/src/text/version.fm`):

- Today: `Version` has `blocks: []^Block`, `first_line: []int`, `bytes: int`, and each `Block` has `text: []u8` and `starts: []u32`.
- Addition needed in Plume: one `first_byte: []int` slice on `Version` (8 bytes per 16 KB block, ~50 KB for a 100 MB file).
- Result: `pos_to_byte(v, Pos) -> u32` and `byte_to_pos(v, u32) -> Pos` both run in **O(log blocks)** (~12 binary-search steps for 100 MB) with zero line scanning.

## Zero UI-thread blocking flow

1. **Lazy startup:** Plume starts a language's LPF supervisor on demand only after the first frame (respecting Plume's opening budget in `plume/src/md/features/opening.md`).
2. **On every edit (`doc_apply`):**
   - Plume already constructs `edits: []text.Edit` on the base version before `text.replace_many`.
   - The UI thread retains the new `^text.Version` (atomic increment, O(1)), updates `doc.revision`, and posts a lightweight edit job `(doc_id, base_rev, new_rev, edits)` to a `trame:tasks` worker.
   - The worker converts `text.Pos` ranges to UTF-8 byte offsets using `pos_to_byte`, stores `ctrl.doc_rev[slot] = new_rev`, pushes `Doc_Edit` to `Ring_A`, and returns. The UI thread never touches shared memory or syscalls.
3. **Reader worker -> `ui.post`:**
   - One background reader thread per active provider session drains `Ring_B`.
   - Before posting to the UI thread, it drops any frame whose `rev < doc_rev[slot]`.
   - Surviving results are converted to immutable UI snapshots and delivered via `ui.post`:
     - `Diagnostics` -> `Doc.hints` (using `byte_to_pos` on the retained version; replaces `hints.fm` recipe hints cleanly or merges per source).
     - `Tokens_Result` -> `Doc_View` block span cache (`trame:syntax.Class` mapped directly from `Semantic_Token.kind`, with viewport-first `Query_Tokens` for huge files).
     - `Hover_Result` -> `Hint_Hover` tooltip overlay.
     - `Locations_Result` -> `doc_open_at` / `go_to` jump target.
     - `Completion_Result` -> completion popup list (pre-scored flat array).
4. **Crash recovery transparency:** if the out-of-process provider crashes, the supervisor restarts it off the UI thread, resyncs open documents via `Doc_Open` / `Doc_Sync`, and posts a brief non-blocking status bar indicator (never a modal dialog, never dropping edits).
