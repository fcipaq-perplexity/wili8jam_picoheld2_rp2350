/*
 * Save states: sparse snapshot of the Lua heap pools + module regions.
 * See savestate.h for the overview.
 *
 * File layout (little endian):
 *   ss_header_t
 *   records: { u32 kind, u32 addr_or_hash, u32 len } + len bytes
 *     SS_REC_MEM0/1 raw memory at an offset inside pool 0 (SRAM) / 1 (PSRAM)
 *     SS_REC_REGION a module region (hash of its name), in the fixed order of
 *                   p8_api_savestate_regions() + p8_sfx_savestate_regions()
 *     SS_REC_END    len 0, last record
 * payload_crc covers all records.
 */
#include "savestate.h"
#include <stdio.h>
#include <string.h>
#include <stdint.h>
#include "fatfs/ff.h"
#include "tlsf/tlsf.h"
#include "lstate.h"
#include "gfx.h"
#include "audio.h"
#ifndef SS_HOST
#include "hardware/sync.h"
#else
static inline uint32_t save_and_disable_interrupts(void) { return 0; }
static inline void restore_interrupts(uint32_t s) { (void)s; }
#endif

#define SS_MAGIC     "W8JSTATE"
#define SS_VERSION   1
#define SS_DIR       "/saves"

#define SS_REC_MEM0   1     // + pool index
#define SS_REC_REGION 3
#define SS_REC_END    4

// TLSF block layout: prev_phys pointer + size, then the payload (P = word)
#define P_SZ  sizeof(size_t)

#define SS_MAX_REGIONS 48

typedef struct {
    char     magic[8];
    uint32_t version;
    uint32_t hdr_size;
    uint32_t fw_crc;
    char     cart[192];
    uint64_t lua_state;     // lua_State address
    uint64_t error_jmp;     // L->errorJmp (C stack address of the active pcall)
    uint32_t n_ccalls;
    uint32_t ci_depth;
    uint64_t pool_mem[2];   // SRAM, PSRAM
    uint64_t pool_size[2];
    uint32_t payload_len;
    uint32_t payload_crc;
} ss_header_t;

typedef struct {
    uint32_t kind;
    uint32_t a;
    uint32_t len;
} ss_rec_t;

static uint8_t *pool_mem[2];
static size_t   pool_size[2];

void savestate_set_pools(void *sram_mem, size_t sram_size, void *psram_mem, size_t psram_size) {
    pool_mem[0] = (uint8_t *)sram_mem;  pool_size[0] = sram_mem ? sram_size : 0;
    pool_mem[1] = (uint8_t *)psram_mem; pool_size[1] = psram_mem ? psram_size : 0;
}

// ------------------------------------------------------------------ CRC32

static uint32_t crc_table[256];

static void crc_init(void) {
    if (crc_table[1]) return;
    for (uint32_t i = 0; i < 256; i++) {
        uint32_t c = i;
        for (int k = 0; k < 8; k++) c = (c & 1) ? 0xEDB88320u ^ (c >> 1) : c >> 1;
        crc_table[i] = c;
    }
}

static uint32_t crc_update(uint32_t crc, const uint8_t *p, size_t n) {
    crc = ~crc;
    while (n--) crc = crc_table[(crc ^ *p++) & 0xff] ^ (crc >> 8);
    return ~crc;
}

static uint32_t firmware_crc(void) {
#ifdef SS_HOST
    return 0x12345678;
#else
    static uint32_t fw_crc = 0;
    if (!fw_crc) {
        extern char __flash_binary_start, __flash_binary_end;
        crc_init();
        fw_crc = crc_update(0, (const uint8_t *)&__flash_binary_start,
                            (size_t)(&__flash_binary_end - &__flash_binary_start));
        if (!fw_crc) fw_crc = 1;
    }
    return fw_crc;
#endif
}

static uint32_t name_hash(const char *s) {
    uint32_t h = 2166136261u;
    while (*s) { h ^= (uint8_t)*s++; h *= 16777619u; }
    return h;
}

// ------------------------------------------------------------------ files

static void state_path(char *out, size_t n, const char *cart_path, int slot, bool tmp) {
    const char *base = strrchr(cart_path, '/');
    base = base ? base + 1 : cart_path;
    snprintf(out, n, SS_DIR "/%s.%d.sta%s", base, slot, tmp ? ".tmp" : "");
}

bool savestate_exists(const char *cart_path, int slot) {
    char path[256];
    FILINFO fno;
    state_path(path, sizeof(path), cart_path, slot, false);
    return f_stat(path, &fno) == FR_OK;
}

// Bounce buffer: PSRAM is never handed to the SD driver directly
static uint8_t *bounce;
static size_t   bounce_len;

static bool get_bounce(void) {
    bounce = gfx_scratch(&bounce_len);
    return bounce && bounce_len >= 1024;
}

static void lua_ctx(lua_State *L, uint64_t *ejmp, uint32_t *ncc, uint32_t *depth) {
    uint32_t d = 0;
    for (CallInfo *ci = L->ci; ci && ci != &L->base_ci; ci = ci->previous) d++;
    *ejmp = (uint64_t)(uintptr_t)L->errorJmp;
    *ncc = (uint32_t)L->nCcalls;
    *depth = d;
}

static void fill_header(ss_header_t *h, lua_State *L, const char *cart_path) {
    memset(h, 0, sizeof(*h));
    memcpy(h->magic, SS_MAGIC, 8);
    h->version = SS_VERSION;
    h->hdr_size = sizeof(*h);
    h->fw_crc = firmware_crc();
    snprintf(h->cart, sizeof(h->cart), "%s", cart_path);
    h->lua_state = (uint64_t)(uintptr_t)L;
    lua_ctx(L, &h->error_jmp, &h->n_ccalls, &h->ci_depth);
    for (int i = 0; i < 2; i++) {
        h->pool_mem[i] = (uint64_t)(uintptr_t)pool_mem[i];
        h->pool_size[i] = (uint64_t)pool_size[i];
    }
}

// ------------------------------------------------------------------ save

typedef struct {
    FIL      fil;
    bool     err;
    uint32_t crc;
    uint32_t len;
    uint8_t *pend_start, *pend_end;   // coalesced memory range not yet written
    uint8_t *last_end;
    int      pool;
} ss_writer_t;

static ss_writer_t W;

static void w_raw(const void *p, size_t n) {
    UINT bw;
    if (W.err) return;
    W.crc = crc_update(W.crc, (const uint8_t *)p, n);
    W.len += (uint32_t)n;
    if (f_write(&W.fil, p, (UINT)n, &bw) != FR_OK || bw != n) W.err = true;
}

// copy through the bounce buffer (source may be PSRAM or touched by an IRQ)
static void w_data(const uint8_t *src, size_t n) {
    while (n && !W.err) {
        size_t c = n < bounce_len ? n : bounce_len;
        uint32_t irq = save_and_disable_interrupts();
        memcpy(bounce, src, c);
        restore_interrupts(irq);
        w_raw(bounce, c);
        src += c; n -= c;
    }
}

static void w_rec(uint32_t kind, uint32_t a, uint32_t len) {
    ss_rec_t r = { kind, a, len };
    w_raw(&r, sizeof(r));
}

static void w_flush_range(void) {
    if (W.pend_start && W.pend_end > W.pend_start) {
        uint32_t n = (uint32_t)(W.pend_end - W.pend_start);
        w_rec(SS_REC_MEM0 + W.pool, (uint32_t)(W.pend_start - pool_mem[W.pool]), n);
        w_data(W.pend_start, n);
    }
    W.pend_start = W.pend_end = NULL;
}

static void w_range(uint8_t *start, uint8_t *end) {
    if (W.pend_start && start <= W.pend_end) {
        if (end > W.pend_end) W.pend_end = end;
        return;
    }
    w_flush_range();
    W.pend_start = start;
    W.pend_end = end;
}

// TLSF block: header (prev_phys, size) is the 2 words before ptr. A used
// block's payload is saved completely; of a free block only its free-list
// links (first 2 words). The next block's header starts at ptr + size - 1 word.
static void w_walker(void *ptr, size_t size, int used, void *user) {
    (void)user;
    uint8_t *p = (uint8_t *)ptr;
    w_range(p - 2 * P_SZ, used ? p + size : p + 2 * P_SZ);
    W.last_end = p + size;
}

static void w_pool(int i) {
    if (!pool_mem[i]) return;
    tlsf_t t = (tlsf_t)pool_mem[i];
    W.pool = i;
    w_range(pool_mem[i], pool_mem[i] + tlsf_size());        // control structure
    W.last_end = NULL;
    tlsf_walk_pool(tlsf_get_pool(t), w_walker, NULL);
    if (W.last_end) w_range(W.last_end - P_SZ, W.last_end + P_SZ);  // sentinel block header
    w_flush_range();
}

static void w_region(void *ud, const char *name, void *ptr, size_t len) {
    (void)ud;
    w_rec(SS_REC_REGION, name_hash(name), (uint32_t)len);
    w_data((const uint8_t *)ptr, len);
}

int savestate_save(lua_State *L, const char *cart_path, int slot, char *msg, size_t msglen) {
    char path[256], tmp[256];
    if (!get_bounce()) { snprintf(msg, msglen, "save: no buffer"); return -1; }
    crc_init();

    lua_gc(L, LUA_GCCOLLECT, 0);      // smaller image

    f_mkdir(SS_DIR);
    state_path(path, sizeof(path), cart_path, slot, false);
    state_path(tmp, sizeof(tmp), cart_path, slot, true);

    memset(&W, 0, sizeof(W));
    if (f_open(&W.fil, tmp, FA_WRITE | FA_CREATE_ALWAYS) != FR_OK) {
        snprintf(msg, msglen, "save: cannot write sd");
        return -1;
    }
    ss_header_t h;
    fill_header(&h, L, cart_path);
    UINT bw;
    if (f_write(&W.fil, &h, sizeof(h), &bw) != FR_OK || bw != sizeof(h)) W.err = true;

    W.crc = 0; W.len = 0;
    w_pool(0);
    w_pool(1);
    p8_api_savestate_regions(w_region, NULL);
    p8_sfx_savestate_regions(w_region, NULL);
    w_rec(SS_REC_END, 0, 0);

    h.payload_len = W.len;
    h.payload_crc = W.crc;
    if (!W.err && (f_lseek(&W.fil, 0) != FR_OK ||
                   f_write(&W.fil, &h, sizeof(h), &bw) != FR_OK || bw != sizeof(h)))
        W.err = true;
    if (f_close(&W.fil) != FR_OK) W.err = true;

    if (W.err) {
        f_unlink(tmp);
        snprintf(msg, msglen, "save failed (sd full?)");
        return -1;
    }
    f_unlink(path);
    if (f_rename(tmp, path) != FR_OK) {
        snprintf(msg, msglen, "save: rename failed");
        return -1;
    }
    printf("savestate: saved %s (%lu kb)\n", path, (unsigned long)((W.len + sizeof(h)) / 1024));
    snprintf(msg, msglen, "state %d saved", slot + 1);
    return 0;
}

// ------------------------------------------------------------------ load

typedef struct { uint32_t hash; void *ptr; uint32_t len; } ss_region_t;
static ss_region_t regions[SS_MAX_REGIONS];
static int region_count;

static void collect_region(void *ud, const char *name, void *ptr, size_t len) {
    (void)ud;
    if (region_count < SS_MAX_REGIONS)
        regions[region_count] = (ss_region_t){ name_hash(name), ptr, (uint32_t)len };
    region_count++;
}

static bool mem_in_pool(int i, uint32_t off, uint32_t len) {
    return pool_mem[i] && (uint64_t)off + len <= pool_size[i];
}

static FIL R;

static bool r_read(void *p, size_t n) {
    UINT br;
    return f_read(&R, p, (UINT)n, &br) == FR_OK && br == n;
}

// apply == false: verify records + CRC only. apply == true: write to memory.
static bool r_payload(const ss_header_t *h, bool apply, char *msg, size_t msglen) {
    uint32_t crc = 0, len = 0;
    int reg = 0;
    while (true) {
        ss_rec_t r;
        if (!r_read(&r, sizeof(r))) { snprintf(msg, msglen, "state file truncated"); return false; }
        crc = crc_update(crc, (const uint8_t *)&r, sizeof(r));
        len += sizeof(r);
        if (r.kind == SS_REC_END) break;
        uint8_t *dst;
        if (r.kind == SS_REC_MEM0 || r.kind == SS_REC_MEM0 + 1) {
            int pi = (int)(r.kind - SS_REC_MEM0);
            if (!mem_in_pool(pi, r.a, r.len)) { snprintf(msg, msglen, "state file corrupt"); return false; }
            dst = pool_mem[pi] + r.a;
        } else if (r.kind == SS_REC_REGION) {
            if (reg >= region_count || reg >= SS_MAX_REGIONS ||
                regions[reg].hash != r.a || regions[reg].len != r.len) {
                snprintf(msg, msglen, "state from other version");
                return false;
            }
            dst = (uint8_t *)regions[reg].ptr;
            reg++;
        } else {
            snprintf(msg, msglen, "state file corrupt");
            return false;
        }
        uint32_t n = r.len;
        while (n) {
            uint32_t c = n < bounce_len ? n : (uint32_t)bounce_len;
            if (!r_read(bounce, c)) { snprintf(msg, msglen, "state file truncated"); return false; }
            if (!apply) {
                crc = crc_update(crc, bounce, c);
            } else {
                uint32_t irq = save_and_disable_interrupts();
                memcpy(dst, bounce, c);
                restore_interrupts(irq);
            }
            dst += c; n -= c; len += c;
        }
    }
    if (!apply && (crc != h->payload_crc || len != h->payload_len || reg != region_count)) {
        snprintf(msg, msglen, "state file corrupt");
        return false;
    }
    return true;
}

int savestate_load(lua_State *L, const char *cart_path, int slot, char *msg, size_t msglen) {
    char path[256];
    if (!get_bounce()) { snprintf(msg, msglen, "load: no buffer"); return -1; }
    crc_init();
    state_path(path, sizeof(path), cart_path, slot, false);
    if (f_open(&R, path, FA_READ) != FR_OK) {
        snprintf(msg, msglen, "no state %d", slot + 1);
        return -1;
    }

    ss_header_t h, cur;
    fill_header(&cur, L, cart_path);
    int rc = -1;
    if (!r_read(&h, sizeof(h)) || memcmp(h.magic, SS_MAGIC, 8) != 0 ||
        h.version != SS_VERSION || h.hdr_size != sizeof(h)) {
        snprintf(msg, msglen, "not a state file");
    } else if (h.fw_crc != cur.fw_crc) {
        snprintf(msg, msglen, "state from other firmware");
    } else if (strcmp(h.cart, cur.cart) != 0) {
        snprintf(msg, msglen, "state from other cart");
    } else if (h.lua_state != cur.lua_state || h.error_jmp != cur.error_jmp ||
               h.n_ccalls != cur.n_ccalls || h.ci_depth != cur.ci_depth ||
               memcmp(h.pool_mem, cur.pool_mem, sizeof(h.pool_mem)) != 0 ||
               memcmp(h.pool_size, cur.pool_size, sizeof(h.pool_size)) != 0) {
        // e.g. cart started from the REPL vs. from the picker
        snprintf(msg, msglen, "state not loadable here");
    } else {
        region_count = 0;
        p8_api_savestate_regions(collect_region, NULL);
        p8_sfx_savestate_regions(collect_region, NULL);
        if (region_count > SS_MAX_REGIONS) {
            snprintf(msg, msglen, "load: too many regions");
        } else if (r_payload(&h, false, msg, msglen)) {
            // verified: now overwrite the heap. Nothing may fail from here on.
            if (f_lseek(&R, sizeof(h)) == FR_OK && r_payload(&h, true, msg, msglen)) {
                rc = 0;
                snprintf(msg, msglen, "state %d loaded", slot + 1);
            } else {
                rc = -2;   // heap partially overwritten
            }
        }
    }
    f_close(&R);
    if (rc == 0) {
        for (int i = 0; i < 2; i++)
            if (pool_mem[i] && tlsf_check((tlsf_t)pool_mem[i]) != 0) {
                printf("savestate: heap check failed after load (pool %d)\n", i);
                rc = -2;
            }
    }
    printf("savestate: load %s: %s\n", path, msg);
    return rc;
}
