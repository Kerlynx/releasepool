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
 * Two ways to use it:
 *
 *   Scoped, @autoreleasepool-like macros:
 *
 *     POOL_BEGIN
 *       char *buf = PALLOC(128);
 *       long double *d = PALIGNED(sizeof *d, _Alignof(long double));
 *       if (fail) { POOL_ABORT; return NULL; }   // drain + invalidate
 *       POOL_RESET;                              // drain + keep using
 *     POOL_END
 *
 *   Manual, region-style control:
 *
 *     ReleasePool pool = new_release_pool();
 *     while (...) {
 *       reset_release_pool(pool);
 *       void *p = palloc(pool, 64);
 *       ...
 *     }
 *     delete_release_pool(pool);
 *
 * Contract:
 *   - Single-threaded.  Use one pool per thread; never share a pool across
 *     threads.
 *   - Allocation failures return NULL; check every result.
 *   - palloc()/PALLOC returns memory aligned to sizeof(void *).  pcalloc()
 *     returns zero-initialized memory.  Use aligned_palloc()/PALIGNED for
 *     over-aligned types (long double, SIMD vectors).  `alignment` must be a
 *     non-zero power of two.
 *   - All memory is owned by the pool.  It is freed by delete_release_pool(),
 *     reset_release_pool(), POOL_END or POOL_ABORT and must not be freed or
 *     used afterwards.
 *   - POOL_ABORT destroys the pool (it is not usable afterwards); call it
 *     before returning / goto / break out of a POOL_BEGIN block, which would
 *     otherwise skip POOL_END.  POOL_RESET and reset_release_pool() drain but
 *     keep the pool usable.
 *   - palloc(pool, 0) returns a valid, unique, non-dereferenceable pointer.
 *
 * Debugging:
 *   - Build with -fsanitize=address (host) to catch overruns, use-after-free
 *     and leaks around pooled memory.
 */

#define POOL_BEGIN { ReleasePool RELEASE_POOL = new_release_pool();
#define POOL_END delete_release_pool(RELEASE_POOL);}
#define POOL_ABORT do { delete_release_pool(RELEASE_POOL); RELEASE_POOL = NULL; } while (0)
#define POOL_RESET reset_release_pool(RELEASE_POOL)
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

void *
pcalloc(ReleasePool pool, size_t num, size_t size);

void
reset_release_pool(ReleasePool pool);

void
delete_release_pool(ReleasePool pool);

#ifdef __cplusplus
}
#endif
