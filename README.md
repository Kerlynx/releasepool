# releasepool

A small, single-threaded memory pool for C (linkable from C++).

`releasepool` groups allocations into a region and frees them all at once. It
gives you Objective-C `@autoreleasepool`-style scoped syntax, or manual,
region-style control — your choice. Minimal by design: one header, one source
file, one job.

## Features

- **Two APIs**: scoped macros (`POOL_BEGIN` / `POOL_END`) or explicit handles.
- **One `malloc` per allocation**; user data lives inline via a flexible array
  member, so teardown frees each node once. Exact size, no chunk waste.
- **Reusable regions**: `POOL_RESET` / `reset_release_pool` drain without
  destroying the pool.
- **Opt-in alignment** for over-aligned types (`long double`, SIMD, DMA).
- **Overflow-safe** size checks and **`NULL`-on-OOM** throughout.
- **`extern "C"`** guards for C++.

## Usage

There are two ways to use it — **macros** (scoped, `@autoreleasepool`-like) and
**pool handles** (manual lifetime). Both sit on the same core.

### With macros

| Macro | Meaning |
| --- | --- |
| `POOL_BEGIN` | Open a pool (declares the scoped handle `RELEASE_POOL`). |
| `POOL_END` | Free everything and destroy the pool. |
| `POOL_ABORT` | Free everything and invalidate the pool (for early exit). |
| `POOL_RESET` | Free everything but keep the pool usable. |
| `PALLOC(size)` | Allocate `size` bytes from the current (innermost) pool. |
| `PALIGNED(size, align)` | Allocate `align`-aligned bytes from the current pool. |

Rules:

- **Call `POOL_ABORT` before leaving the scope early** (`return`, `goto`, or a
  `break` out of the block) — otherwise the memory leaks, because C has no
  scope-exit hook. After `POOL_ABORT` the pool is dead: never use it again.
- **`POOL_RESET`** frees everything but keeps the pool usable, for reusing a
  pool across iterations without leaving the scope.
- **Pools nest.** `PALLOC` / `PALIGNED` use the innermost pool; each nested
  `POOL_BEGIN` opens a new one.
- **`PALLOC` takes no alignment argument.** It returns ordinary, non-over-aligned
  memory. If you need a specific alignment (e.g. `long double`, SIMD, DMA), use
  `PALIGNED`.

```c
#include "releasepool.h"

void handle_request(int fail)
{
    POOL_BEGIN
        char   *body = PALLOC(256);
        int    *ids  = PALLOC(sizeof *ids * 16);
        double *v    = PALIGNED(sizeof *v * 4, _Alignof(double));

        if (fail || body == NULL || ids == NULL) {
            POOL_ABORT;          /* free everything, then leave the scope */
            return;
        }

        /* ... use the buffers ... */
    POOL_END                     /* free everything */
}
```

Nesting — the inner pool is freed at its own `POOL_END`; the outer data is
untouched:

```c
POOL_BEGIN                     /* outer pool */
    char *a = PALLOC(64);      /* lives in the outer pool */

    POOL_BEGIN                 /* inner pool */
        char *b = PALLOC(64);  /* lives in the inner pool */
    POOL_END                   /* frees b only */

    /* a is still valid here */
POOL_END                       /* frees a */
```

Reusing one pool per iteration:

```c
POOL_BEGIN
    for (int i = 0; i < 100; i++) {
        POOL_RESET;            /* drop the previous iteration's data */
        char *scratch = PALLOC(128);
        /* ... */
    }
POOL_END
```

### With pool handles

When a pool must outlive a scope, or you want to allocate into it from
elsewhere, manage a `ReleasePool` handle yourself.

| Function | Meaning |
| --- | --- |
| `ReleasePool new_release_pool(void)` | Create a pool (`NULL` on failure). |
| `void *palloc(ReleasePool, size_t)` | Allocate from the pool (`NULL` on failure). |
| `void *aligned_palloc(ReleasePool, size_t, size_t)` | Allocate aligned (`NULL` on failure or bad alignment). |
| `void reset_release_pool(ReleasePool)` | Free everything, keep the pool. |
| `void delete_release_pool(ReleasePool)` | Free everything and the pool. |

```c
ReleasePool pool = new_release_pool();

char *a = palloc(pool, 64);
char *b = aligned_palloc(pool, 64, 64);

/* ... */

reset_release_pool(pool);    /* free a and b, keep the pool */
char *c = palloc(pool, 64);

delete_release_pool(pool);   /* free c and the pool itself */
```

A handle can be passed to functions and used from any scope — e.g. several
pools in one function, or a caller-owned "output" pool a callee allocates into.

### Mixing the two

The macros are sugar over the handle API: `POOL_BEGIN` declares a plain
`ReleasePool RELEASE_POOL`, and `PALLOC(x)` is `palloc(RELEASE_POOL, x)`. So
inside a `POOL_BEGIN` block you *may* call handle functions on `RELEASE_POOL`.
But **don't mix ownership**: `POOL_END` / `POOL_ABORT` already destroy the pool,
so an extra `delete_release_pool(RELEASE_POOL)` would double-free. Pick one
style per scope.

> In C++, `PALLOC` returns `void *`, which does not implicitly convert to
> `T *`. Cast explicitly: `static_cast<char *>(PALLOC(128))`.

## Building

```sh
# build (release)
cc -std=c11 -O2 releasepool.c test.c -o test

# for debugging, use a sanitizer instead of homegrown checks
cc -std=c11 -O1 -g -fsanitize=address,undefined releasepool.c test.c -o test-asan
```

## Contract

- **Single-threaded.** One pool per thread; never share a pool across threads.
- **Allocations return `NULL` on failure** — check every result. A `NULL` pool
  is safe: allocation returns `NULL`, and reset/delete are no-ops.
- **Alignment.** `palloc` returns ordinary alignment but takes no alignment
  argument; use `aligned_palloc` / `PALIGNED` when you need a specific one. The
  `alignment` argument must be a non-zero power of two.
- **Ownership.** Memory belongs to the pool and dies with
  `delete_release_pool` / `reset_release_pool` / `POOL_END` / `POOL_ABORT` /
  `POOL_RESET`. Never `free` it yourself, and never use it afterwards.
- **Zero size.** `palloc(pool, 0)` returns a valid, unique, non-dereferenceable
  pointer.

## Design notes

The pool is a singly-linked stack. The pool handle is the sentinel node;
`palloc` prepends nodes, and `delete_release_pool` walks the list freeing the
sentinel first, so no separate head bookkeeping is needed. `reset_release_pool`
frees everything but the sentinel, so the pool can be reused without
reallocating it. Exact-fit is the right trade-off for large or few allocations;
a high-frequency small-allocation workload would want a chunked bump allocator
instead — out of scope here.

## License

Apache-2.0. See [LICENSE](LICENSE).

Copyright 2026 Kerlynx Lessig
