/*
 * LPF v1.0 — Language Plugin Format C11 ABI & Wire Header
 *
 * Authoritative C11 layout for the 32-byte-aligned lock-free shared-memory
 * wire protocol and in-process plugin vtable (see docs/README.md and
 * src/md/wire_format.md).
 *
 * All integers are little-endian. All document spans are UTF-8 byte offsets.
 */

#ifndef LPF_H
#define LPF_H

#include <stddef.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

#define LPF_CONTROL_MAGIC       0x3146504Cu /* "LPF1" */
#define LPF_MSG_MAGIC           0x4D46504Cu /* "LPFM" */
#define LPF_PROTO_MAJOR         1u
#define LPF_PROTO_MINOR         0u
#define LPF_PLUGIN_ABI_VERSION  1u
#define LPF_FRAME_ALIGN         32u
#define LPF_CONTROL_HEADER_SIZE 16384u
#define LPF_MAX_DOCS            1024u
#define LPF_MAX_QUERY_SLOTS     16u
#define LPF_MIN_RING_CAPACITY   4096u
#define LPF_DEFAULT_RING_CAP    (2u * 1024u * 1024u)

/* Frame flags */
#define LPF_FLAG_FINAL          (1u << 0)
#define LPF_FLAG_TRUNCATED      (1u << 1)
#define LPF_FLAG_PARTIAL        (1u << 2)

/* Capability bits */
#define LPF_CAP_DIAGNOSTICS     (1u << 0)
#define LPF_CAP_TOKENS          (1u << 1)
#define LPF_CAP_HOVER           (1u << 2)
#define LPF_CAP_DEFINITION      (1u << 3)
#define LPF_CAP_COMPLETION      (1u << 4)
#define LPF_CAP_SIGNATURE       (1u << 5)
#define LPF_CAP_SYMBOLS         (1u << 6)
#define LPF_CAP_REFERENCES      (1u << 7)

/* Message kinds */
typedef enum lpf_msg_kind {
	LPF_MSG_PAD               = 0x0000,
	LPF_MSG_HELLO             = 0x0100,
	LPF_MSG_SHUTDOWN          = 0x0101,
	LPF_MSG_DOC_OPEN          = 0x0102,
	LPF_MSG_DOC_EDIT          = 0x0103,
	LPF_MSG_DOC_SYNC          = 0x0104,
	LPF_MSG_DOC_SAVE          = 0x0105,
	LPF_MSG_DOC_CLOSE         = 0x0106,
	LPF_MSG_CANCEL            = 0x0107,
	LPF_MSG_QUERY_TOKENS      = 0x0110,
	LPF_MSG_QUERY_HOVER       = 0x0111,
	LPF_MSG_QUERY_DEFINITION  = 0x0112,
	LPF_MSG_QUERY_COMPLETION  = 0x0113,
	LPF_MSG_QUERY_SIGNATURE   = 0x0114,
	LPF_MSG_QUERY_SYMBOLS     = 0x0115,
	LPF_MSG_QUERY_REFERENCES  = 0x0116,
	LPF_MSG_HELLO_ACK         = 0x0200,
	LPF_MSG_SHUTDOWN_ACK      = 0x0201,
	LPF_MSG_ERROR_RESPONSE    = 0x0202,
	LPF_MSG_DIAGNOSTICS       = 0x0210,
	LPF_MSG_TOKENS_RESULT     = 0x0211,
	LPF_MSG_HOVER_RESULT      = 0x0212,
	LPF_MSG_LOCATIONS_RESULT  = 0x0213,
	LPF_MSG_COMPLETION_RESULT = 0x0214,
	LPF_MSG_SYMBOLS_RESULT    = 0x0215,
	LPF_MSG_PROGRESS          = 0x0216,
	LPF_MSG_SIGNATURE_RESULT  = 0x0217
} lpf_msg_kind_t;

typedef struct lpf_str_ref {
	uint32_t off;
	uint32_t len;
} lpf_str_ref_t;

typedef struct lpf_msg_header {
	uint32_t magic;
	uint16_t kind;
	uint16_t flags;
	uint32_t payload_len;
	uint32_t doc_id;
	uint64_t req_id;
	uint64_t rev;
} lpf_msg_header_t;

typedef struct lpf_control_header {
	/* Cache line 0 (0..64): immutable geometry */
	uint32_t magic;
	uint16_t version_major;
	uint16_t version_minor;
	uint64_t total_size;
	uint32_t ed_ring_offset;
	uint32_t ed_ring_capacity;
	uint32_t prov_ring_offset;
	uint32_t prov_ring_capacity;
	uint32_t max_docs;
	uint32_t flags;
	uint8_t  pad_cl0[24];

	/* Cache line 1 (64..128): host-written atomics */
	uint32_t host_state;
	uint32_t prov_doorbell;
	uint64_t ed_ring_tail;
	uint64_t prov_ring_head;
	uint32_t host_wait_flag;
	uint32_t pad_cl1_a;
	uint64_t cancel_req_id;
	uint8_t  pad_cl1_b[24];

	/* Cache line 2 (128..192): provider-written atomics */
	uint32_t provider_state;
	uint32_t host_doorbell;
	uint64_t prov_ring_tail;
	uint64_t ed_ring_head;
	uint32_t prov_wait_flag;
	uint32_t provider_pid;
	uint8_t  pad_cl2[32];

	/* 192..320: per-query-slot latest request IDs */
	uint64_t latest_req[LPF_MAX_QUERY_SLOTS];

	/* 320..4096: page padding */
	uint8_t  pad_to_docs[4096 - 320];

	/* 4096..12288: latest monotonic revision per document slot */
	uint64_t doc_rev[LPF_MAX_DOCS];

	/* 12288..16384: reserved */
	uint8_t  reserved_tail[4096];
} lpf_control_header_t;

typedef struct lpf_list_header {
	uint32_t count;
	uint32_t pool_len;
} lpf_list_header_t;

typedef struct lpf_diagnostic_record {
	uint32_t      start;
	uint32_t      len;
	uint8_t       severity;
	uint8_t       flags;
	uint16_t      reserved;
	lpf_str_ref_t code;
	lpf_str_ref_t message;
	lpf_str_ref_t detail;
} lpf_diagnostic_record_t;

typedef struct lpf_semantic_token {
	uint32_t delta_start;
	uint32_t len;
	uint16_t kind;
	uint16_t mods;
} lpf_semantic_token_t;

typedef struct lpf_hover_payload {
	uint32_t      start;
	uint32_t      len;
	uint8_t       has_hover;
	uint8_t       symbol_kind;
	uint8_t       has_def;
	uint8_t       reserved;
	uint32_t      def_doc_id;
	uint32_t      def_start;
	uint32_t      def_len;
	lpf_str_ref_t name;
	lpf_str_ref_t signature;
	lpf_str_ref_t doc;
	lpf_str_ref_t def_path;
} lpf_hover_payload_t;

typedef struct lpf_signature_payload {
	uint8_t       has_sig;
	uint8_t       param_count;
	uint16_t      active_param;
	lpf_str_ref_t label;
	lpf_str_ref_t doc;
} lpf_signature_payload_t;

typedef struct lpf_location_record {
	uint32_t      doc_id;
	uint32_t      start;
	uint32_t      len;
	lpf_str_ref_t path;
} lpf_location_record_t;

typedef struct lpf_completion_item {
	uint8_t       kind;
	uint8_t       flags;
	uint16_t      score;
	lpf_str_ref_t label;
	lpf_str_ref_t detail;
	lpf_str_ref_t insert_text;
} lpf_completion_item_t;

typedef struct lpf_symbol_record {
	uint32_t      start;
	uint32_t      len;
	uint32_t      sel_start;
	uint32_t      sel_len;
	uint8_t       kind;
	uint8_t       reserved[3];
	int32_t       parent_idx;
	lpf_str_ref_t name;
	lpf_str_ref_t detail;
} lpf_symbol_record_t;

/* In-process plugin C-ABI vtable */
typedef void (*lpf_wake_fn)(void *ctx);

typedef struct lpf_plugin_vtable {
	uint32_t       abi_version;
	uint32_t       flags;
	const uint8_t *name_ptr;
	uint32_t       name_len;
	uint32_t       reserved;
	void        *(*create)(const uint8_t *config_ptr, uint32_t config_len);
	int32_t      (*attach)(void *handle, void *shm_ptr, uint64_t shm_len, lpf_wake_fn wake_host, void *wake_ctx);
	void         (*notify)(void *handle);
	int32_t      (*pump)(void *handle);
	void         (*destroy)(void *handle);
} lpf_plugin_vtable_t;

#if defined(__STDC_VERSION__) && __STDC_VERSION__ >= 201112L
_Static_assert(sizeof(lpf_msg_header_t) == 32, "lpf_msg_header_t must be 32 bytes");
_Static_assert(sizeof(lpf_control_header_t) == 16384, "lpf_control_header_t must be 16384 bytes");
_Static_assert(sizeof(lpf_diagnostic_record_t) == 36, "lpf_diagnostic_record_t must be 36 bytes");
_Static_assert(sizeof(lpf_semantic_token_t) == 12, "lpf_semantic_token_t must be 12 bytes");
_Static_assert(sizeof(lpf_signature_payload_t) == 20, "lpf_signature_payload_t must be 20 bytes");
_Static_assert(sizeof(lpf_location_record_t) == 20, "lpf_location_record_t must be 20 bytes");
_Static_assert(sizeof(lpf_completion_item_t) == 28, "lpf_completion_item_t must be 28 bytes");
_Static_assert(sizeof(lpf_symbol_record_t) == 40, "lpf_symbol_record_t must be 40 bytes");
#endif

#ifdef __cplusplus
}
#endif

#endif /* LPF_H */
