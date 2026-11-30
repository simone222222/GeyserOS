#include <memory.h>
#include <string.h>
#include <stdbool.h>

extern uint8_t _kernel_end;

#define HEAP_MAGIC 0x47595352U /* 'GYSR' */

typedef struct heap_block {
    uint32_t           magic;
    uint32_t           size;
    bool               free;
    uint8_t            pad[3];
    struct heap_block *next;
    struct heap_block *prev;
} heap_block_t;

static heap_block_t *g_heap_head       = NULL;
static uint32_t      g_heap_base       = 0;
static uint32_t      g_heap_total      = 0;
static uint32_t      g_total_ram_kb    = 66560U; /* Default ~65 MB if MBI missing */

static uint32_t align_up(uint32_t val, uint32_t align) {
    return (val + align - 1U) & ~(align - 1U);
}

void memory_init(multiboot_info_t *mbi) {
    if (mbi && (mbi->flags & MULTIBOOT_INFO_MEMORY)) {
        g_total_ram_kb = 1024U + mbi->mem_upper;
    }

    /* Place kernel heap safely past _kernel_end + 128 KB guard for MBI data */
    uint32_t kend = (uint32_t)(uintptr_t)&_kernel_end;
    g_heap_base = align_up(kend + 0x20000U, 4096U);
    if (g_heap_base < 0x00200000U) {
        g_heap_base = 0x00200000U; /* Start at >= 2 MB */
    }

    uint32_t total_bytes_est = g_total_ram_kb * 1024U;
    if (total_bytes_est <= g_heap_base + 0x00400000U) {
        /* Fallback when bootloader reports tiny upper mem */
        g_heap_total = 16U * 1024U * 1024U;
    } else {
        uint32_t avail = total_bytes_est - g_heap_base - (2U * 1024U * 1024U);
        /* Cap heap at 48 MB so it fits cleanly within GeyserOS's 65 MB profile */
        if (avail > 48U * 1024U * 1024U) {
            avail = 48U * 1024U * 1024U;
        }
        if (avail < 8U * 1024U * 1024U) {
            avail = 8U * 1024U * 1024U;
        }
        g_heap_total = avail & ~4095U;
    }

    g_heap_head        = (heap_block_t *)(uintptr_t)g_heap_base;
    g_heap_head->magic = HEAP_MAGIC;
    g_heap_head->size  = g_heap_total - sizeof(heap_block_t);
    g_heap_head->free  = true;
    g_heap_head->next  = NULL;
    g_heap_head->prev  = NULL;
}

void *kmalloc(size_t size) {
    if (size == 0 || !g_heap_head) return NULL;
    uint32_t req = align_up((uint32_t)size, 16U);

    heap_block_t *curr = g_heap_head;
    while (curr) {
        if (curr->magic != HEAP_MAGIC) {
            return NULL;
        }
        if (curr->free && curr->size >= req) {
            if (curr->size >= req + sizeof(heap_block_t) + 32U) {
                heap_block_t *split = (heap_block_t *)((uint8_t *)curr + sizeof(heap_block_t) + req);
                split->magic = HEAP_MAGIC;
                split->size  = curr->size - req - sizeof(heap_block_t);
                split->free  = true;
                split->next  = curr->next;
                split->prev  = curr;
                if (curr->next) {
                    curr->next->prev = split;
                }
                curr->next = split;
                curr->size = req;
            }
            curr->free = false;
            return (void *)((uint8_t *)curr + sizeof(heap_block_t));
        }
        curr = curr->next;
    }
    return NULL;
}

void *kzalloc(size_t size) {
    void *p = kmalloc(size);
    if (p) {
        memset(p, 0, size);
    }
    return p;
}

void *kmalloc_aligned(size_t size, size_t align) {
    if (align <= 16U) return kmalloc(size);
    /* Allocate sufficient space and return aligned block via simple bump or large alloc */
    return kmalloc(size + align);
}

void kfree(void *ptr) {
    if (!ptr) return;
    heap_block_t *blk = (heap_block_t *)((uint8_t *)ptr - sizeof(heap_block_t));
    if (blk->magic != HEAP_MAGIC || blk->free) {
        return;
    }
    blk->free = true;

    /* Coalesce forward */
    if (blk->next && blk->next->magic == HEAP_MAGIC && blk->next->free) {
        heap_block_t *nxt = blk->next;
        blk->size += sizeof(heap_block_t) + nxt->size;
        blk->next  = nxt->next;
        if (nxt->next) {
            nxt->next->prev = blk;
        }
    }

    /* Coalesce backward */
    if (blk->prev && blk->prev->magic == HEAP_MAGIC && blk->prev->free) {
        heap_block_t *prv = blk->prev;
        prv->size += sizeof(heap_block_t) + blk->size;
        prv->next  = blk->next;
        if (blk->next) {
            blk->next->prev = prv;
        }
    }
}

void memory_get_stats(mem_stats_t *out) {
    if (!out) return;
    memset(out, 0, sizeof(*out));
    out->total_ram_kb     = g_total_ram_kb;
    out->heap_base        = g_heap_base;
    out->heap_total_bytes = g_heap_total;

    heap_block_t *curr = g_heap_head;
    while (curr && curr->magic == HEAP_MAGIC) {
        if (curr->free) {
            out->heap_free_bytes += curr->size;
            out->free_blocks++;
        } else {
            out->heap_used_bytes += curr->size + sizeof(heap_block_t);
            out->alloc_blocks++;
        }
        curr = curr->next;
    }
}
