/*
 * O1HEAP_LAYOUT64 check (port/OPTIMIZATIONS.md, Vita build): the CRT guest heap must hand out the same guest
 * addresses on the 32-bit Vita as on a 64-bit PC. Runs a fixed pseudo-random sequence of allocations and frees on an
 * arena and prints every returned offset from the arena base; a 64-bit build and a -m32 -DO1HEAP_LAYOUT64 build must
 * print the same lines (tools/o1heap_layout_test.sh diffs them).
 */
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>

#include "o1heap.c"

int main(void) {
  enum { kArena = 8 << 20, kSlots = 512, kSteps = 200000 };
  static _Alignas(64) unsigned char arena[kArena];
  O1HeapInstance* h = o1heapInit(arena, kArena);
  if (!h) {
    printf("init failed\n");
    return 1;
  }
  void* slots[kSlots] = {0};
  uint32_t x = 12345u;
  for (int i = 0; i < kSteps; ++i) {
    x = x * 1664525u + 1013904223u;
    const int s = (int) ((x >> 8) % kSlots);
    if (slots[s]) {
      o1heapFree(h, slots[s]);
      slots[s] = NULL;
    } else {
      x = x * 1664525u + 1013904223u;
      const size_t size = (x >> 4) % ((x & 0x10u) ? 64u : 20000u) + 1u;
      slots[s] = o1heapAllocate(h, size);
      printf("%d %zu %ld\n", i, size, slots[s] ? (long) ((unsigned char*) slots[s] - arena) : -1L);
    }
  }
  return 0;
}
