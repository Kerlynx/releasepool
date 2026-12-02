/* SPDX-License-Identifier: Apache-2.0 */
/*
 * releasepool.c - a small, single-threaded memory pool.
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
#include "releasepool.h"

#include <stdint.h>
#include <stdlib.h>

#ifdef RELEASEPOOL_DEBUG
#include <stdio.h>
#include <string.h>
#endif

/*
 * A pool is a singly-linked stack of nodes.  The pool handle is itself the
 * sentinel (head) node; allocations are prepended onto it.  Each node carries
 * its user data inline via a flexible array member, so an allocation is a
 * single malloc() and teardown frees every node exactly once (sentinel first).
 */
struct MemoryNode
{
  struct MemoryNode * nxt;
#ifdef RELEASEPOOL_DEBUG
  uint32_t magic;
  size_t size;   /* requested size; 0 for the sentinel */
  char * user;   /* pointer handed back to the caller */
#endif
  char memory[];
};

#ifdef RELEASEPOOL_DEBUG
#define RELEASEPOOL_MAGIC 0x524C5030u /* "RLP0" */
#define RELEASEPOOL_CANARY_BYTES 16
#define RELEASEPOOL_CANARY_FILL 0xCD

static void
debug_fail(const char *msg)
{
  fprintf(stderr, "releasepool: %s\n", msg);
  abort();
}

static void
canary_fill(char *p)
{
  memset(p, RELEASEPOOL_CANARY_FILL, RELEASEPOOL_CANARY_BYTES);
}

static void
canary_check(const char *p)
{
  size_t i;
  for (i = 0; i < RELEASEPOOL_CANARY_BYTES; i++)
    if ((unsigned char)p[i] != RELEASEPOOL_CANARY_FILL)
      debug_fail("buffer overrun detected (canary corrupted)");
}

/* validate a node, then free it; data nodes bump the drain counter */
static void
check_and_free(struct MemoryNode *node, size_t *count)
{
  if (node->magic != RELEASEPOOL_MAGIC)
    debug_fail("pool corruption (bad node magic)");
  if (node->size != 0) {
    canary_check(node->user + node->size);
    (*count)++;
  }
  free(node);
}
#endif

ReleasePool
new_release_pool(void)
{
  ReleasePool pool = (ReleasePool)malloc(sizeof(struct MemoryNode));
  if (pool == NULL)
    return NULL;
  pool->nxt = NULL;
#ifdef RELEASEPOOL_DEBUG
  pool->magic = RELEASEPOOL_MAGIC;
  pool->size = 0;
  pool->user = NULL;
#endif
  return pool;
}

void *
palloc(ReleasePool pool, size_t size)
{
  size_t total;
  struct MemoryNode *node;

  if (pool == NULL)
    return NULL;
  if (size > (size_t)-1 - sizeof(struct MemoryNode))
    return NULL;
  total = sizeof(struct MemoryNode) + size;
#ifdef RELEASEPOOL_DEBUG
  if (total > (size_t)-1 - RELEASEPOOL_CANARY_BYTES)
    return NULL;
  total += RELEASEPOOL_CANARY_BYTES;
#endif

  node = (struct MemoryNode *)malloc(total);
  if (node == NULL)
    return NULL;

  node->nxt = pool->nxt;
  pool->nxt = node;
#ifdef RELEASEPOOL_DEBUG
  node->magic = RELEASEPOOL_MAGIC;
  node->size = size;
  node->user = node->memory;
  canary_fill(node->memory + size);
#endif
  return (void *)node->memory;
}

void *
aligned_palloc(ReleasePool pool, size_t size, size_t alignment)
{
  uintptr_t mask;
  size_t extra, total;
  struct MemoryNode *node;
  char *user;

  if (pool == NULL)
    return NULL;
  if (alignment == 0 || (alignment & (alignment - 1)) != 0)
    return NULL;

  extra = sizeof(struct MemoryNode) + (alignment - 1);
  if (size > (size_t)-1 - extra)
    return NULL;
  total = extra + size;
#ifdef RELEASEPOOL_DEBUG
  if (total > (size_t)-1 - RELEASEPOOL_CANARY_BYTES)
    return NULL;
  total += RELEASEPOOL_CANARY_BYTES;
#endif

  node = (struct MemoryNode *)malloc(total);
  if (node == NULL)
    return NULL;

  node->nxt = pool->nxt;
  pool->nxt = node;

  mask = (uintptr_t)alignment - 1;
  user = (char *)(((uintptr_t)node->memory + mask) & ~mask);

#ifdef RELEASEPOOL_DEBUG
  node->magic = RELEASEPOOL_MAGIC;
  node->size = size;
  node->user = user;
  canary_fill(user + size);
#endif
  return (void *)user;
}

void
reset_release_pool(ReleasePool pool)
{
#ifdef RELEASEPOOL_DEBUG
  size_t count = 0;
#endif
  if (pool == NULL)
    return;

  while (pool->nxt != NULL) {
    struct MemoryNode *tmp = pool->nxt;
    pool->nxt = tmp->nxt;
#ifdef RELEASEPOOL_DEBUG
    check_and_free(tmp, &count);
#else
    free(tmp);
#endif
  }

#ifdef RELEASEPOOL_DEBUG
  fprintf(stderr, "releasepool: reset freed %zu allocation(s)\n", count);
#endif
}

void
delete_release_pool(ReleasePool pool)
{
#ifdef RELEASEPOOL_DEBUG
  size_t count = 0;
#endif
  if (pool == NULL)
    return;

  while (pool->nxt != NULL) {
    struct MemoryNode *tmp = pool;
    pool = pool->nxt;
#ifdef RELEASEPOOL_DEBUG
    check_and_free(tmp, &count);
#else
    free(tmp);
#endif
  }

#ifdef RELEASEPOOL_DEBUG
  check_and_free(pool, &count);
  fprintf(stderr, "releasepool: drained %zu allocation(s)\n", count);
#else
  free(pool);
#endif
}
