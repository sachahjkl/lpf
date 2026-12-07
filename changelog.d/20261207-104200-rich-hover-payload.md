type: Changed

**Rich clickable hover payload and multi-line doc parsing**: `Hover_Result` now carries symbol kind, symbol name, cleaned signature, full multi-line doc comments, and the declaration location (`def_doc_id`, `def_start`, `def_len`, `def_path`) so editors render interactive VS Code-style hover cards with clickable go-to-definition links.
