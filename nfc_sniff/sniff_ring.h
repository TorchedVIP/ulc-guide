/* SPDX-License-Identifier: GPL-3.0-or-later */
#pragma once
#include <stddef.h>
#include <stdint.h>

#define SNIFF_RING_SIZE     16384U /* compact mode: short captures, lower heap demand */
#define SNIFF_RING_STEP     2048U /* try every size: a launch short of memory loses little */
#define SNIFF_RING_MAX      32768U /* 32 KiB cap to leave room for other Flipper apps */
/* Packed live refuses to run with less. Free memory at launch differs between
 * boots, so this is a hard limit rather than a silent, weaker capture. */
#define SNIFF_LIVE_RING_MIN 16384U
#define SNIFF_GUARD_SIZE    16U
#define SNIFF_HEAP_RESERVE  4096U
#define SNIFF_BLOCK_RESERVE 2048U
#define SNIFF_BLOCK_SLACK   256U /* malloc header, plus small allocations by other threads */

_Static_assert(SNIFF_RING_MAX <= UINT16_MAX, "Ring must fit DMA transfer counter");

static inline uint32_t sniff_ring_backlog_limit(uint32_t size) {
    return size * 3U / 4U;
}

/* The caller consumes no more than one ring per step. */
static inline uint32_t sniff_ring_advance(uint32_t position, uint32_t count, uint32_t size) {
    position += count;
    return position >= size ? position - size : position;
}
