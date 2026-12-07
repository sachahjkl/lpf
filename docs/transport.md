# LPF v1.0 Transport and Recovery Specification

## 1. Contiguous 32-Byte-Aligned SPSC Rings

Each channel contains two independent single-producer, single-consumer (SPSC) byte rings:

- **`Ring_A` (Editor -> Provider):** Host advances `ed_ring_tail`; provider advances `ed_ring_head`.
- **`Ring_B` (Provider -> Editor):** Provider advances `prov_ring_tail`; host advances `prov_ring_head`.

### Framing and Wrap-Around Rules

1. Every frame stride rounds up to 32 bytes: `stride = (32 + payload_len + 31) & ~31`.
2. Maximum single-frame payload is `ring_max_payload = (capacity / 2) - 32`.
3. Cursors `head` and `tail` are monotonic `u64` byte counters. The byte offset inside the ring buffer is `u32(cursor) & (capacity - 1)`.
4. If `remaining = capacity - write_off` is smaller than `stride`:
   - Because `capacity` is a power of two `>= 4096` and `write_off` is a multiple of `32`, `remaining >= 32` always holds.
   - The producer writes a `Pad` header (`kind = 0x0000`, `payload_len = remaining - 32`) at `write_off`.
   - The producer writes the real frame contiguously at offset `0`.
   - The producer advances `tail` by `remaining + stride` with `.Seq_Cst` ordering.
5. The consumer skips any `Pad` frame (verifying `payload_len == remaining - 32`), reads the real frame contiguously, and advances `head` with `.Release` ordering.
6. Trailing alignment bytes `[payload_end, stride_end)` must be zeroed by the producer.

---

## 2. Lock-Free Superseding and Cancellation

The host publishes state in `Control_Header` before or alongside ring frames so providers drop obsolete work in one atomic load:

| Primitive | Field | Host Write | Provider Check |
| --- | --- | --- | --- |
| Document revision | `doc_rev[doc_id & 0x3FF]` | `store(rev, .Release)` on `Doc_Open`, `Doc_Edit`, `Doc_Sync` | `load(.Acquire) > working_rev` -> abort background analysis |
| Query superseding | `latest_req[Query_Slot]` | `store(req_id, .Release)` before pushing interactive query | `load(.Acquire) > req_id` -> skip or abort stale query |
| Explicit cancel | `cancel_req_id` | `store(req_id, .Release)` (optionally with `Cancel` frame) | `load(.Acquire) == req_id` -> abort request |

Providers also poll `ring_has_data(Ring_A)` during long background scans (such as full-file diagnostics) so interactive queries (`Hover`, `Completion`, `Definition`) preempt background work.

---

## 3. Dekker Zero-Syscall Doorbell Protocol

To avoid kernel syscalls during active edit bursts while guaranteeing zero lost wakeups when idle, producer and consumer synchronize with a Dekker barrier:

### Producer (Push)

```text
1. Write frame bytes into ring.
2. ring.tail.store(new_tail, .Seq_Cst)
3. if peer_wait_flag.load(.Seq_Cst) != 0:
       peer_doorbell.fetch_add(1, .Release)
       doorbell_wake(&peer_doorbell)
```

### Consumer (Wait)

```text
1. if ring_has_data(ring) || peer_terminated(): return
2. seq = my_doorbell.load(.Acquire)
3. my_wait_flag.store(1, .Seq_Cst)
4. if ring_has_data(ring) || peer_terminated():
       my_wait_flag.store(0, .Relaxed)
       return
5. doorbell_wait(&my_doorbell, seq, timeout_ms)
6. my_wait_flag.store(0, .Release)
```

---

## 4. Platform Shared Memory and Process Handoff

### Linux

1. **Creation:** Host calls `memfd_create("lpf_channel", 0)` (without `MFD_CLOEXEC` so the child inherits the descriptor), `ftruncate(fd, total_size)`, and `mmap(NULL, total_size, PROT_READ|PROT_WRITE, MAP_SHARED, fd, 0)`.
2. **Spawn:** Host spawns the provider executable with:
   ```text
   <provider_bin> --lpf-fd <fd> --lpf-size <total_size>
   ```
   Host closes its copy of `<fd>` immediately after `exec`; the `mmap` mapping stays active until `munmap`.
3. **Child attach:** Provider calls `prctl(PR_SET_PDEATHSIG, SIGTERM)` so it exits if the host dies, validates `Control_Header`, publishes `provider_pid` and `provider_state = Ready`, and wakes `host_doorbell`.
4. **Doorbells:** Process-shared `SYS_FUTEX` (`FUTEX_WAIT` / `FUTEX_WAKE`, without `FUTEX_PRIVATE_FLAG`).

### Windows

- Shared memory uses `CreateFileMappingW` / `MapViewOfFile` with an inherited handle or named section.
- Doorbells use `WaitOnAddress` / `WakeByAddressSingle` (in-process) or named `Event` handles (out-of-process).

---

## 5. Lifecycle State Machines

### `Host_State` (`u32`)

| Value | Name | Meaning |
| --- | --- | --- |
| `0` | `Init` | Control block is being formatted. |
| `1` | `Running` | Host is active. |
| `2` | `Closing` | Host initiated shutdown. |
| `3` | `Closed` | Clean teardown complete. |
| `4` | `Dead` | Host terminated abnormally. |

### `Provider_State` (`u32`)

| Value | Name | Meaning |
| --- | --- | --- |
| `0` | `Init` | Provider is starting or attaching. |
| `1` | `Ready` | Provider is attached and serving `Ring_A`. |
| `2` | `Closing` | Provider received `Shutdown`. |
| `3` | `Closed` | Provider exited cleanly. |
| `4` | `Crashed` | Provider died unexpectedly or corrupted the channel. |

### `Session_State` (Host Supervisor)

```text
Stopped -> Starting -> Handshaking -> Ready -> Draining -> Stopped
                           |            |
                           +-----+------+
                                 | (crash / corrupt frame)
                                 v
                              Crashed
                                 |
                     +-----------+-----------+
                     | (< 3 crashes / 10 s)  | (>= 3 crashes / 10 s)
                     v                       v
                 Recovering                Failed
                     |
                     +--> Starting (fresh SHM + Doc_Open resync)
```

### Crash Detection and Recovery Rules

1. **Instant wake on child death:** A dedicated host monitor thread blocks in OS process wait (`waitpid` / `WaitForSingleObject`). On unexpected exit, it stores `provider_state = Crashed` (`.Seq_Cst`), increments `host_doorbell`, and calls `doorbell_wake(&host_doorbell)`. The host worker never hangs on futex wait.
2. **Fresh channel on recovery:** On crash or ring corruption, the supervisor reaps the old child, unmaps and destroys the old shared memory region, and allocates a brand-new shared memory region.
3. **Circuit breaker:** Maximum `3` crashes within a rolling `10000 ms` window (`CRASH_BUDGET_MAX = 3`, `CRASH_WINDOW_MS = 10000`). Exceeding the budget transitions the session to `Failed` until the user explicitly restarts it.
4. **Document resynchronization:** After a restarted provider reaches `Ready` and completes `Hello` / `Hello_Ack`, the host replays `Doc_Open` for all open documents from editor state.
5. **Non-blocking host UI:** All transport waits, spawns, and recovery steps must run off the editor UI thread.
