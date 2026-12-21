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
#include <string.h>

/*
 * A pool is a singly-linked stack of nodes.  The pool handle is itself the
 * sentinel (head) node; allocations are prepended onto it.  Each node carries
 * its user data inline via a flexible array member, so an allocation is a
 * single malloc() and teardown frees every node exactly once (sentinel first).
 */
struct MemoryNode
{
  struct MemoryNode * nxt;
  char memory[];
};

ReleasePool
new_release_pool(void)
{
  ReleasePool pool = (ReleasePool)malloc(sizeof(struct MemoryNode));
  if (pool == NULL)
    return NULL;
  pool->nxt = NULL;
  return pool;
}

void *
palloc(ReleasePool pool, size_t size)
{
  if (pool == NULL)
    return NULL;
  if (size > (size_t)-1 - sizeof(struct MemoryNode))
    return NULL;

  struct MemoryNode *
  node = (struct MemoryNode *)malloc(sizeof(struct MemoryNode) + size);
  if (node == NULL)
    return NULL;

  node->nxt = pool->nxt;
  pool->nxt = node;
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

  node = (struct MemoryNode *)malloc(total);
  if (node == NULL)
    return NULL;

  node->nxt = pool->nxt;
  pool->nxt = node;

  mask = (uintptr_t)alignment - 1;
  user = (char *)(((uintptr_t)node->memory + mask) & ~mask);
  return (void *)user;
}

void *
pcalloc(ReleasePool pool, size_t num, size_t size)
{
  size_t total;

  if (pool == NULL)
    return NULL;
  if (num != 0 && size > ((size_t)-1 - sizeof(struct MemoryNode)) / num)
    return NULL;

  total = num * size;

  struct MemoryNode *
  node = (struct MemoryNode *)malloc(sizeof(struct MemoryNode) + total);
  if (node == NULL)
    return NULL;

  node->nxt = pool->nxt;
  pool->nxt = node;

  memset(node->memory, 0, total);
  return (void *)node->memory;
}

void
reset_release_pool(ReleasePool pool)
{
  if (pool == NULL)
    return;
  while (pool->nxt != NULL) {
    struct MemoryNode *tmp = pool->nxt;
    pool->nxt = tmp->nxt;
    free(tmp);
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
    free(tmp);
  }
  free(pool);
}
