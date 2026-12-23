/* Modified for Pepp by Matthew McRaven on 2026-12-22, from cpputest/support_umm_malloc.cpp of
   https://github.com/rhempel/umm_malloc at commit 6c78f70b6ee3, under the MIT license in
   data/about/dep/umm-malloc.txt. The first version of this file in Pepp's git history is the unmodified original.

   - Replaced the #include directives. The file now includes memcpy, memmove and memset from core/crt/libc, defines
     UMM_MALLOC_CFGFILE as umm_malloc_cfgport.h, and includes the configuration, the allocator and
     support_umm_malloc.h from umm_malloc/.
   - Shrank test_umm_heap from 0x2000 blocks to 0x200. Moved UMM_MALLOC_CFG_HEAP_SIZE below test_umm_heap and
     initialized the size with sizeof(test_umm_heap). C does not accept the upstream initializer, a member of another
     object, as a constant expression.
   - Removed check_block, its message buffers and check_blocks, which need snprintf and CppUTest.
   - Added failures, the count of failed checks, and umm_corruption, called by the allocator for a corrupted heap.
   - Lowered STRESS_TEST_ENTRIES from 256 to 32, since the array of pointers is on the stack.
   - Removed UMM_TEST_GETTIME, UMM_TEST_DIFFTIME and the timing in stress_test.
   - Replaced the commented-out null assertions, and the commented-out call of check_all_bytes after calloc, with
     increments of failures. Removed the commented-out integrity and poison checks.
   - Replaced the time returned by stress_test with a checksum of the block index of each iteration's allocation.
   - Added main, which calls umm_init, runs stress_test for 1000 iterations through umm_test_functions, checks the
     integrity of the heap, adds the final block list to the checksum and returns the low 15 bits of the sum of the
     checksum and failures.
   - Added a description of the program. */

// Stress-tests umm_malloc's best-fit allocator through a table of function pointers, and walks the block list.

#include "../../../core/crt/libc/memcpy.c"
#include "../../../core/crt/libc/memmove.c"
#include "../../../core/crt/libc/memset.c"

#define UMM_MALLOC_CFGFILE "umm_malloc_cfgport.h"
#include "umm_malloc/umm_malloc_cfg.h"
#include "umm_malloc/umm_malloc.c"

#include "umm_malloc/support_umm_malloc.h"

/* Start addresses and the size of the heap */
char test_umm_heap[0x200][UMM_BLOCK_BODY_SIZE];
uint32_t UMM_MALLOC_CFG_HEAP_SIZE = sizeof(test_umm_heap);
void *UMM_MALLOC_CFG_HEAP_ADDR = &test_umm_heap;

struct umm_heap_config umm_test_heap_config = {
    .pheap = test_umm_heap,
    .heap_size = sizeof(test_umm_heap),
    .numblocks = sizeof(test_umm_heap)/UMM_BLOCK_BODY_SIZE
};

int umm_max_critical_depth;
int umm_critical_depth;

bool check_all_bytes(uint8_t *p, size_t s, uint8_t v) {
    while ((*p == v) && s) {
        ++p;
        --s;
    }

    return s == 0;
}

// Note, the get_xxx() functions depend on knowledge of the internals
// of umm_malloc.c which are not to be exposed to the user of the library
//
// Specifically, the array offsets represent the block indexes
// within the umm_block_t as follows:
//
// 0 - header.used.next (plus free flag)
// 1 - header.used.prev
// 2 - body.free.next
// 3 - body.free.prev

bool get_block_is_free(umm_heap *h, int b) {
    return (((uint16_t *)(((char (*)[UMM_BLOCK_BODY_SIZE])(h->pheap))[b]))[0] & 0x8000) == 0x8000;
}

uint16_t get_block_next(umm_heap *h, int b) {
    return (((uint16_t *)(((char (*)[UMM_BLOCK_BODY_SIZE])(h->pheap))[b]))[0] & 0x7FFF);
}

uint16_t get_block_prev(umm_heap *h, int b) {
    return ((uint16_t *)(((char (*)[UMM_BLOCK_BODY_SIZE])(h->pheap))[b]))[1];
}

uint16_t get_block_next_free(umm_heap *h, int b) {
    return ((uint16_t *)(((char (*)[UMM_BLOCK_BODY_SIZE])(h->pheap))[b]))[2];
}

uint16_t get_block_prev_free(umm_heap *h, int b) {
    return ((uint16_t *)(((char (*)[UMM_BLOCK_BODY_SIZE])(h->pheap))[b]))[3];
}

// The number of failed null, zero-fill and integrity checks.
static uint16_t failures;

void umm_corruption(void) {
    ++failures;
}

size_t normalize_allocation_size(size_t s) {
    size_t first_block;
    size_t full_blocks;
    size_t extra_bytes;

    // This function normalizes the number of bytes to allocate so that all
    // the test cases work the same. The original test cases were designed
    // for the smallest block body size, so we need to calculate:
    //
    // 1. If we need only the initial block
    // 2. Number of additional full blocks
    // 3. Any extra bytes

    if (s <= (UMM_MIN_BLOCK_BODY_SIZE - UMM_BLOCK_HEADER_SIZE)) {
        first_block = 0;
        full_blocks = 0;
        extra_bytes = s;
    } else {
        first_block = 1;
        full_blocks = ((s - (UMM_MIN_BLOCK_BODY_SIZE - UMM_BLOCK_HEADER_SIZE)) / UMM_MIN_BLOCK_BODY_SIZE);
        extra_bytes = (s - (UMM_MIN_BLOCK_BODY_SIZE - UMM_BLOCK_HEADER_SIZE) - (full_blocks * UMM_MIN_BLOCK_BODY_SIZE));
    }

    return first_block * UMM_FIRST_BLOCK_BODY_SIZE + full_blocks * UMM_BLOCK_BODY_SIZE + extra_bytes;
}

static uint64_t seed = 0;

void srand32(uint32_t s) {
    seed = s;
}

uint32_t rand32(void) {
    seed = (uint32_t)(((uint64_t)2862933555777941757 * seed) + 3037000493);

    return seed >> 10;
}

#define STRESS_TEST_ENTRIES (32)

#ifdef UMM_POISON_CHECK
struct umm_test_functions umm_test_functions = {
    umm_poison_malloc,
    umm_poison_calloc,
    umm_poison_realloc,
    umm_poison_free,
    umm_poison_check,
};
#else
bool  umm_check(void) {
    return true;
}

struct umm_test_functions umm_test_functions = {
    umm_malloc,
    umm_calloc,
    umm_realloc,
    umm_free,
    umm_check,
};
#endif

uint64_t stress_test(int iterations, struct umm_test_functions *f) {
    void *p[STRESS_TEST_ENTRIES];
    int i,j,k;
    size_t s;

    uint16_t checksum = 0;

    srand32(0);

    for (j = 0; j < STRESS_TEST_ENTRIES; ++j) {
        p[j] = (void *)NULL;
    }

    for (i = 0; i < iterations; ++i) {
        j = rand32() % STRESS_TEST_ENTRIES;

        switch (rand32() % 16) {

            case  0:
            case  1:
            case  2:
            case  3:
            case  4:
            case  5:
            case  6: {
                p[j] = f->umm_test_realloc(p[j], 0);

                failures += p[j] != NULL;
                break;
            }
            case  7:
            case  8: {
                s = normalize_allocation_size(rand32() % 64);
                p[j] = f->umm_test_realloc(p[j], s);

                if (s) {
                    failures += p[j] == NULL;
                    memset(p[j], 0xfe, s);
                } else {
                    failures += p[j] != NULL;
                }
                break;
            }

            case  9:
            case 10:
            case 11:
            case 12: {
                s = normalize_allocation_size(rand32() % 100);
                p[j] = f->umm_test_realloc(p[j], s);

                if (s) {
                    failures += p[j] == NULL;
                    memset(p[j], 0xfe, s);
                } else {
                    failures += p[j] != NULL;
                }
                break;
            }

            case 13:
            case 14: {
                s = normalize_allocation_size(rand32() % 200);
                f->umm_test_free(p[j]);
                p[j] = f->umm_test_calloc(1, s);

                if (s) {
                    failures += p[j] == NULL;
                    failures += !check_all_bytes(p[j], s, 0x00);
                    memset(p[j], 0xfe, s);
                } else {
                    failures += p[j] != NULL;
                }
                break;
            }

            default: {
                s = normalize_allocation_size(rand32() % 400);
                f->umm_test_free(p[j]);
                p[j] = f->umm_test_malloc(s);

                if (s) {
                    failures += p[j] == NULL;
                    memset(p[j], 0xfe, s);
                } else {
                    failures += p[j] != NULL;
                }
                break;
            }
        }

        size_t block = p[j] ? (size_t)((char *)p[j] - (char *)test_umm_heap) / UMM_BLOCK_BODY_SIZE : 0;
        checksum = checksum * 31 + block;
    }

    return checksum;
}

// Returns the low 15 bits of the failure count plus a checksum of each iteration's block index and the final list.
int main(void) {
    umm_init();
    uint16_t checksum = stress_test(1000, &umm_test_functions);
    umm_integrity_check();

    int b = 0;
    do {
        checksum = checksum * 31 + get_block_next(&umm_test_heap_config, b);
        checksum = checksum * 31 + get_block_prev(&umm_test_heap_config, b);
        checksum = checksum * 31 + get_block_is_free(&umm_test_heap_config, b);
        b = get_block_next(&umm_test_heap_config, b);
    } while (b);

    return (checksum + failures) & 0x7FFF;
}
