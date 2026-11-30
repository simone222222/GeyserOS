#ifndef GEYSEROS_MEMORY_H
#define GEYSEROS_MEMORY_H

#include <stddef.h>
#include <stdint.h>
#include <multiboot.h>

typedef struct mem_stats {
    uint32_t total_ram_kb;
    uint32_t heap_base;
    uint32_t heap_total_bytes;
    uint32_t heap_used_bytes;
    uint32_t heap_free_bytes;
    uint32_t alloc_blocks;
    uint32_t free_blocks;
} mem_stats_t;

void  memory_init(multiboot_info_t *mbi);
void *kmalloc(size_t size);
void *kzalloc(size_t size);
void *kmalloc_aligned(size_t size, size_t align);
void  kfree(void *ptr);
void  memory_get_stats(mem_stats_t *out);

#endif /* GEYSEROS_MEMORY_H */
