/* SPDX-License-Identifier: Apache-2.0 */
/*
 * Smoke test for releasepool.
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
 *
 * Build & run:
 *   cc -std=c11 -Wall -Wextra -Wpedantic -Iinclude releasepool.c test.c -o test
 *   ./test
 *
 * Expected output: a line of "ok" per check, then "ALL TESTS PASSED".
 */
#include "releasepool.h"
#include "autoreleasepool.h"
#include <stdint.h>
#include <stdio.h>

static int failures = 0;

#define CHECK(cond, msg) do { \
  if (!(cond)) { \
    fprintf(stderr, "FAIL: %s (line %d)\n", msg, __LINE__); \
    failures++; \
  } else { \
    printf("  ok: %s\n", msg); \
  } \
} while (0)

static int
is_aligned(const void *p, size_t alignment)
{
  return ((uintptr_t)p % alignment) == 0;
}

/* scratch work in a scope; early exit drains via POOL_ABORT */
static int
process(int fail)
{
  POOL_BEGIN
    char *buf = PALLOC(256);
    for (int i = 0; i < 256; i++)
      buf[i] = (char)i;

    if (fail) {
      POOL_ABORT;       /* drain, then leave scope; POOL_END never runs */
      return -1;
    }
    /* normal path: POOL_END frees buf here */
  POOL_END
  return 0;
}

/* direct (non-macro) usage, including drain-and-reuse via reset_release_pool */
static void
direct_usage(void)
{
  ReleasePool pool = new_release_pool();
  void *a = palloc(pool, 100);
  unsigned char *z = pcalloc(pool, 32, sizeof *z);
  void *b = aligned_palloc(pool, 100, 64);
  int zeroed = z != NULL;

  if (z != NULL)
    for (size_t i = 0; i < 32; i++)
      zeroed = zeroed && z[i] == 0;

  CHECK(a != NULL, "direct palloc succeeds");
  CHECK(zeroed, "pcalloc zero-initializes memory");
  CHECK(b != NULL && is_aligned(b, 64), "direct aligned_palloc is 64-byte aligned");
  CHECK(aligned_palloc(pool, 10, 3) == NULL, "non-power-of-two alignment rejected");
  CHECK(pcalloc(pool, (size_t)-1, 2) == NULL, "pcalloc rejects overflow");

  reset_release_pool(pool);                                  /* drain, keep pool */
  CHECK(palloc(pool, 50) != NULL, "palloc after reset succeeds");
  reset_release_pool(pool);                                  /* empty reset is a no-op */

  delete_release_pool(pool);
}

/* automatic scope cleanup */
static void
auto_usage(void)
{
  AUTO_POOL_BEGIN
    void *p = PALLOC(16);
    CHECK(p != NULL, "AUTO_POOL PALLOC succeeds");
  AUTO_POOL_END
}

int
main(void)
{
  /* macro scoped pool */
  POOL_BEGIN
    char *s = PALLOC(128);
    long double *d = PALIGNED(sizeof *d, _Alignof(long double));

    CHECK(s != NULL, "PALLOC succeeds");
    CHECK(d != NULL, "PALIGNED succeeds");
    CHECK(is_aligned(d, _Alignof(long double)), "PALIGNED is long-double aligned");

    POOL_RESET;                                      /* drain, keep using */
    CHECK(PALLOC(32) != NULL, "PALLOC after POOL_RESET succeeds");
  POOL_END

  /* normal completion and early abort both clean up */
  CHECK(process(0) == 0, "process() normal path");
  CHECK(process(1) == -1, "process() early abort");

  /* defensive tolerance */
  CHECK(palloc(NULL, 10) == NULL, "palloc(NULL) returns NULL");
  CHECK(pcalloc(NULL, 10, 1) == NULL, "pcalloc(NULL) returns NULL");
  CHECK(aligned_palloc(NULL, 10, 16) == NULL, "aligned_palloc(NULL) returns NULL");

  direct_usage();
  auto_usage();

  if (failures == 0) {
    printf("ALL TESTS PASSED\n");
    return 0;
  }
  printf("%d FAILURE(S)\n", failures);
  return 1;
}
