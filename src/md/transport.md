# Transport, plugin ABI, and resilience

## Unified Channel

`transport.Channel` wraps one contiguous memory slice (`[]u8`) formatted as `Control_Header + Ring_A + Ring_B` plus host-private immutable geometry (`ed_off, ed_cap, prov_off, prov_cap, total_size`).

- **In-process mode (`Channel_Kind.Heap`):** allocated via `os.heap_allocator()` (page-aligned). Used by in-process plugins (`.so`/`.dll`/`.module`), statically linked providers, and unit tests.
- **Out-of-process mode (`Channel_Kind.Shm`):**
  - **Linux (`shm_linux.fm`):** created with `memfd_create("lpf_channel", {})` (inheritable across `execve`), sized with `ftruncate`, mapped with `mmap(PROT_READ|PROT_WRITE, MAP_SHARED)`. Passed to the child process via `--lpf-fd <fd> --lpf-size <bytes>`. After `process_start`, the parent closes its `memfd` descriptor while keeping its `mmap` active so no unrelated child inherits the descriptor.
  - **Windows (`shm_windows.fm`, planned next):** `CreateFileMappingW` + `MapViewOfFile` + inherited Win32 event handles + Job Object (`JOB_OBJECT_LIMIT_KILL_ON_JOB_CLOSE`).

## Dekker zero-syscall doorbell

Wakeup uses a wait-flag + sequence-counter pair (`prov_wait_flag`/`prov_doorbell` and `host_wait_flag`/`host_doorbell`):

- **Producer after pushing a frame:**
  1. `tail.store(new_tail, .Seq_Cst)`
  2. If `peer_wait_flag.load(.Seq_Cst) != 0`:
     - `peer_doorbell.add(1, .Release)`
     - `futex_wake(&peer_doorbell, 1)` (process-shared `FUTEX_WAKE` on Linux)
- **Consumer before sleeping:**
  1. `seq := my_doorbell.load(.Acquire)`
  2. `my_wait_flag.store(1, .Seq_Cst)`
  3. Re-check `tail.load(.Seq_Cst) != head` and peer liveness; if work is ready or peer is dead, store `0` and return without sleeping.
  4. `futex_wait_timeout(&my_doorbell, seq, timeout)`
  5. `my_wait_flag.store(0, .Release)`

The `.Seq_Cst` pair establishes a total order between publishing `tail` and setting `wait_flag`, preventing lost wakeups while eliminating kernel syscalls whenever the consumer is already awake.

## Minimal C-ABI plugin vtable (`Lpf_Plugin_Vtable`)

A loadable plugin (`.so`, `.dll`, `.module`) or statically linked in-process provider exports one symbol `lpf_plugin_entry() -> ^Lpf_Plugin_Vtable`:

- `abi_version: u32` (`1`)
- `flags: u32` (`PLUGIN_HOST_DRIVEN`, `PLUGIN_OWNS_THREAD`)
- `name_ptr: [^]u8`, `name_len: u32`
- `create: proc "c" (config_ptr: [^]u8, config_len: u32) -> rawptr`
- `attach: proc "c" (handle: rawptr, shm_ptr: rawptr, shm_len: u64, wake_host: Lpf_Wake_Fn, wake_ctx: rawptr) -> i32`
- `notify: proc "c" (handle: rawptr)`
- `pump: proc "c" (handle: rawptr) -> i32` (runs one batch of pending messages; returns `>0` if more work, `0` if idle, `<0` on fatal error)
- `destroy: proc "c" (handle: rawptr)`

Having `pump` makes in-process providers testable deterministically on a single thread and runnable on host worker pools without forcing extra threads.

## Crash isolation and adversarial corruption defense

Out-of-process providers are treated as untrusted fault domains:

1. **Instant child-death wakeup:** when the supervisor spawns a provider child, a dedicated waiter thread blocks in `os.process_wait(&child)`. The instant the child exits or dies (`SIGSEGV`, `SIGKILL`, `SIGABRT`), the waiter stores `Provider_State.Crashed` and wakes `host_doorbell`. The host reader never stalls on a dead child.
2. **Orphan prevention:** on Linux, the child calls `prctl(PR_SET_PDEATHSIG, SIGTERM)` immediately after starting so an editor crash cannot leave zombie language servers behind.
3. **Host-private geometry:** the host never reads `ed_ring_offset`, `ed_ring_capacity`, `prov_ring_offset`, `prov_ring_capacity`, or `total_size` back from shared memory after initialization.
4. **TOCTOU-safe decoding:** `ring_pop_copy` validates `prov_ring_tail` against host-private `prov_cap` (monotonic, `<= cap`, 32-byte aligned), copies the 32-byte `Msg_Header` into private memory, checks `magic` and `stride`, copies the payload into a private scratch buffer, and only then advances `prov_ring_head`. A corrupt or racing provider cannot mutate a frame between bounds check and use.
5. **Fault escalation:** any `Corrupt_Cursor` or `Corrupt_Frame` error from `Ring_B` immediately kills the child process (`os.process_kill`), marks the session `Crashed`, and hands control to the supervisor's bounded recovery state machine.
