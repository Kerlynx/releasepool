/* SPDX-License-Identifier: Apache-2.0 */
/*
 * releasepool.h - a small, single-threaded memory pool.
 *
 * Copyright 2026 Kerlynx Lessig
 *
 * Licensed under the Apache License, Version 2.0 (the "License");
 * you may not use this file except in compliance with the License.
 * You may obtain a copy of the License at
 *
 *     http://www.apache.org/licenses/LICENSE-2.0
 *
 * Unless required by applicable law or agreed to in writing, software
 * distributed under the License is distributed on an "AS IS" BASIS,
 * WITHOUT WARRANTIES OR CONDITIONS OF ANY KIND, either express or implied.
 * See the License for the specific language governing permissions and
 * limitations under the License.
 */
#pragma once
#include <stddef.h>

/*
 * Usage:
 *
 *   POOL_BEGIN
 *     char *buf = PALLOC(128);
 *     long double *d = PALIGNED(sizeof *d, _Alignof(long double));
 *     if (fail) { POOL_ABORT; return NULL; }
 *   POOL_END
 *
 * Contract:
 *   - Single-threaded.  Use one pool per thread; never share a pool across
 *     threads.
 *   - Allocation failures return NULL; check every result.
 *   - palloc()/PALLOC returns memory aligned for any type up to 8 bytes.
 *     Use aligned_palloc()/PALIGNED for over-aligned types (long double,
 *     SIMD vectors).  `alignment` must be a non-zero power of two.
 *   - All memory is owned by the pool.  It is freed by delete_release_pool(),
 *     POOL_END or POOL_ABORT and must not be freed or used afterwards.
 *   - palloc(pool, 0) returns a valid, unique, non-dereferenceable pointer.
 *
 * Debug builds:
 *   - Compile with -DRELEASEPOOL_DEBUG to enable magic/canary checking and a
 *     drain summary; the pool aborts on corruption or buffer overrun.
 */

#define POOL_BEGIN { ReleasePool RELEASE_POOL = new_release_pool();
#define POOL_END delete_release_pool(RELEASE_POOL);}
#define POOL_ABORT do { delete_release_pool(RELEASE_POOL); RELEASE_POOL = NULL; } while (0)
#define PALLOC(SIZE) palloc(RELEASE_POOL, SIZE)
#define PALIGNED(SIZE, ALIGN) aligned_palloc(RELEASE_POOL, SIZE, ALIGN)

#ifdef __cplusplus
extern "C" {
#endif

typedef struct MemoryNode * ReleasePool;

ReleasePool
new_release_pool(void);

void *
palloc(ReleasePool pool, size_t size);

void *
aligned_palloc(ReleasePool pool, size_t size, size_t alignment);

void
delete_release_pool(ReleasePool pool);

#ifdef __cplusplus
}
#endif
