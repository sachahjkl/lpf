# LPF v1.0 Plugin C-ABI Specification

In-process plugins (`.so`, `.dll`, `.module`, or statically linked modules) use the exact same `Control_Header` and SPSC rings as out-of-process providers, backed by heap memory instead of OS shared memory.

## 1. Exported Entry Symbol

A dynamically loaded plugin must export one C-ABI function:

```c
#define LPF_PLUGIN_ABI_VERSION 1u

#define LPF_PLUGIN_FLAG_HOST_DRIVEN (1u << 0) // Host calls pump() on a worker thread
#define LPF_PLUGIN_FLAG_OWNS_THREAD (1u << 1) // Plugin runs its own worker thread

typedef void (*Lpf_Wake_Fn)(void *ctx);

typedef struct Lpf_Plugin_Vtable {
    uint32_t    abi_version;
    uint32_t    flags;
    const char *name_ptr;
    uint32_t    name_len;
    uint32_t    reserved;
    void       *(*create)(const uint8_t *config_ptr, uint32_t config_len);
    int32_t     (*attach)(void *handle, void *shm_ptr, uint64_t shm_len,
                          Lpf_Wake_Fn wake_host, void *wake_ctx);
    void        (*notify)(void *handle);
    int32_t     (*pump)(void *handle);
    void        (*destroy)(void *handle);
} Lpf_Plugin_Vtable;

const Lpf_Plugin_Vtable *lpf_plugin_entry(void);
```

## 2. `Lpf_Plugin_Vtable` Layout (64 bytes on 64-bit)

| Offset | Size | Type | Field | Description |
| --- | --- | --- | --- | --- |
| `0x00` | `4` | `u32` | `abi_version` | Must equal `1`. |
| `0x04` | `4` | `u32` | `flags` | Bitmask of `PLUGIN_FLAG_*`. |
| `0x08` | `8` | `const u8*` | `name_ptr` | UTF-8 plugin name pointer (not NUL-required). |
| `0x10` | `4` | `u32` | `name_len` | Byte length of plugin name. |
| `0x14` | `4` | `u32` | `reserved` | Must be `0`. |
| `0x18` | `8` | `fn` | `create` | Allocates plugin instance; returns opaque handle or `NULL`. |
| `0x20` | `8` | `fn` | `attach` | Validates and attaches to the LPF memory region; returns `0` on success, non-zero on error. |
| `0x28` | `8` | `fn` | `notify` | Optional wake signal when host pushes frames into `Ring_A`. |
| `0x30` | `8` | `fn` | `pump` | Processes pending `Ring_A` frames (`HOST_DRIVEN` mode); returns processed frame count `>= 0`, or `< 0` on fatal error. |
| `0x38` | `8` | `fn` | `destroy` | Stops any internal thread and frees the handle. |

## 3. Lifecycle and Threading Contract

1. **Load & version check:** Host calls `lpf_plugin_entry()` and verifies `abi_version == 1`.
2. **Create:** Host calls `create(config_ptr, config_len)` on a worker thread.
3. **Attach:** Host allocates and initializes the LPF region (`Control_Header` + `Ring_A` + `Ring_B`), then calls `attach(handle, ptr, len, wake_host, wake_ctx)`.
   - The plugin validates `Control_Header` via `control_attach`.
   - On success, the plugin sets `provider_state = Ready` (`.Release`) and returns `0`.
4. **Execution modes:**
   - **`PLUGIN_FLAG_HOST_DRIVEN`:** Host calls `pump(handle)` on a background worker thread whenever it pushes frames or wakes from idle. `notify` can be `NULL`.
   - **`PLUGIN_FLAG_OWNS_THREAD`:** Plugin spawns its own worker thread inside `attach` and waits on `prov_doorbell`. Host calls `notify(handle)` (or wakes `prov_doorbell`) after pushing frames.
5. **Host wakeup:** When the plugin pushes results into `Ring_B` and observes `host_wait_flag != 0`, it calls `wake_host(wake_ctx)` (if non-NULL) and wakes `host_doorbell`.
6. **Teardown:** Host sends `Shutdown`, sets `host_state = Closing`, wakes the plugin, calls `destroy(handle)`, and then frees the heap region.
