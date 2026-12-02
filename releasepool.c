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

/*
 * Debug instrumentation is confined to three places so the core below stays
 * plain release code:
 *   1. the RP_DBG_* hooks (no-ops unless RELEASEPOOL_DEBUG is defined),
 *   2. the RP_DBG_FIELDS added to struct MemoryNode,
 *   3. the implementation section at the bottom of this file.
 * No core function mentions the debug build directly.
 */
#ifdef RELEASEPOOL_DEBUG
#include <stdio.h>
#include <string.h>

#define RP_DBG_EXTRA         16
#define RP_DBG_FIELDS        uint32_t magic; size_t size; char *user;
#define RP_DBG_SETUP(p)      rp_dbg_sentinel (p)
#define RP_DBG_INIT(n, s, u) rp_dbg_init ((n), (s), (u))
#define RP_DBG_FREE(n)       rp_dbg_free (n)

static void rp_dbg_sentinel (struct MemoryNode *pool);
static void rp_dbg_init     (struct MemoryNode *node, size_t size, char *user);
static void rp_dbg_free     (struct MemoryNode *node);
#else
#define RP_DBG_EXTRA         0
#define RP_DBG_FIELDS
#define RP_DBG_SETUP(p)      ((void) (p))
#define RP_DBG_INIT(n, s, u) ((void) (n), (void) (s), (void) (u))
#define RP_DBG_FREE(n)       free (n)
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
  RP_DBG_FIELDS
  char memory[];
};

ReleasePool
new_release_pool(void)
{
  ReleasePool pool = (ReleasePool)malloc(sizeof(struct MemoryNode));
  if (pool == NULL)
    return NULL;
  pool->nxt = NULL;
  RP_DBG_SETUP(pool);
  return pool;
}

void *
palloc(ReleasePool pool, size_t size)
{
  size_t total;
  struct MemoryNode *node;

  if (pool == NULL)
    return NULL;
  if (size > (size_t)-1 - sizeof(struct MemoryNode) - RP_DBG_EXTRA)
    return NULL;
  total = sizeof(struct MemoryNode) + RP_DBG_EXTRA + size;

  node = (struct MemoryNode *)malloc(total);
  if (node == NULL)
    return NULL;

  node->nxt = pool->nxt;
  pool->nxt = node;
  RP_DBG_INIT(node, size, node->memory);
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

  extra = sizeof(struct MemoryNode) + RP_DBG_EXTRA + (alignment - 1);
  if (size > (size_t)-1 - extra)
    return NULL;
  total = extra + size;

  node = (struct MemoryNode *)malloc(total);
  if (node == NULL)
    return NULL;

  node->nxt = pool->nxt;
  pool->nxt = node;

  mask = (uintptr_t)alignment - 1;
  user = (char *)(((uintptr_t)node->memory + mask) & ~mask);
  RP_DBG_INIT(node, size, user);
  return (void *)user;
}

void
reset_release_pool(ReleasePool pool)
{
  if (pool == NULL)
    return;
  while (pool->nxt != NULL) {
    struct MemoryNode *tmp = pool->nxt;
    pool->nxt = tmp->nxt;
    RP_DBG_FREE(tmp);
  }
}

void
delete_release_pool(ReleasePool pool)
{
  if (pool == NULL)
    return;
  while (pool->nxt != NULL) {
    struct MemoryNode *tmp = pool;
    pool = pool->nxt;
    RP_DBG_FREE(tmp);
  }
  RP_DBG_FREE(pool);
}

/* ------------------------------------------------------------------------ */
/* Debug implementation - only compiled with -DRELEASEPOOL_DEBUG.           */
/* Nothing above depends on this; nothing here leaks into release builds.   */
/* ------------------------------------------------------------------------ */
#ifdef RELEASEPOOL_DEBUG
#define RP_MAGIC         0x524C5030u  /* "RLP0" */
#define RP_CANARY_BYTES  16
#define RP_CANARY_FILL   0xCD

static void
rp_dbg_fail(const char *msg)
{
  fprintf(stderr, "releasepool: %s\n", msg);
  abort();
}

static void
rp_dbg_sentinel(struct MemoryNode *pool)
{
  pool->magic = RP_MAGIC;
  pool->size = 0;
  pool->user = NULL;
}

static void
rp_dbg_init(struct MemoryNode *node, size_t size, char *user)
{
  memset(user + size, RP_CANARY_FILL, RP_CANARY_BYTES);
  node->magic = RP_MAGIC;
  node->size = size;
  node->user = user;
}

static void
rp_dbg_free(struct MemoryNode *node)
{
  size_t i;

  if (node->magic != RP_MAGIC)
    rp_dbg_fail("pool corruption (bad node magic)");

  if (node->size != 0) {
    for (i = 0; i < RP_CANARY_BYTES; i++)
      if ((unsigned char)node->user[node->size + i] != RP_CANARY_FILL)
        rp_dbg_fail("buffer overrun detected (canary corrupted)");
  }

  free(node);
}
#endif
