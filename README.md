# releasepool

A small, single-threaded memory pool for C (and linkable from C++).

`releasepool` lets you group allocations and free them all at once, with
scoped `@autoreleasepool`-style syntax via a few macros. It's deliberately
minimal: one header, one source file, one job.

## Features

- Scoped pools (`POOL_BEGIN` / `POOL_END`) with early-exit drain (`POOL_ABORT`).
- One `malloc` per allocation; the user data lives inline via a flexible array
  member, so teardown frees each node exactly once.
- Exact-size allocation (a flat 8-byte header, no chunk waste).
- Opt-in alignment (`PALIGNED` / `aligned_palloc`) for over-aligned types.
- Overflow-safe size checks and `NULL`-on-OOM throughout.
- `extern "C"` guards for C++.
- Optional debug build (`-DRELEASEPOOL_DEBUG`): magic word + trailing canary to
  catch corruption and buffer overruns, with a drain summary at teardown.

## Usage

```c
#include "releasepool.h"

POOL_BEGIN
  char *buf        = PALLOC(128);
  long double *d   = PALIGNED(sizeof *d, _Alignof(long double));

  if (fail) {
    POOL_ABORT;      /* drain, then leave scope */
    return NULL;
  }
POOL_END             /* frees everything here */
```

Direct (non-macro) API:

```c
ReleasePool pool = new_release_pool();
void *a = palloc(pool, 100);
void *b = aligned_palloc(pool, 100, 64);   /* 64-byte aligned */
delete_release_pool(pool);
```

> In C++, `PALLOC` returns `void *`, which does not implicitly convert to
> `T *` — use an explicit cast (`static_cast<char *>(PALLOC(128))`).

## Building

```sh
# release build
cc -std=c11 -O2 releasepool.c example.c -o example

# debug build (canaries + magic + drain summary)
cc -std=c11 -O0 -g -DRELEASEPOOL_DEBUG releasepool.c example.c -o example-debug
```

## Contract

- **Threading:** single-threaded. Use one pool per thread; do not share a pool
  across threads.
- **Failures:** every allocation returns `NULL` on failure; check each result.
  A `NULL` pool is safe to pass — `palloc`/`aligned_palloc` return `NULL` and
  `delete_release_pool` is a no-op.
- **Alignment:** `palloc` returns memory aligned for any type up to 8 bytes.
  Use `aligned_palloc`/`PALIGNED` for `long double`, SIMD vectors, etc. The
  `alignment` argument must be a non-zero power of two.
- **Ownership:** memory is owned by the pool and freed by
  `delete_release_pool`, `POOL_END`, or `POOL_ABORT`. Never `free` it yourself,
  and never use it after the pool is drained.
- **Zero size:** `palloc(pool, 0)` returns a valid, unique,
  non-dereferenceable pointer.

## Design notes

The pool is a singly-linked stack. The pool handle is the sentinel node;
`palloc` prepends new nodes, and `delete_release_pool` walks the list freeing
the sentinel first, so no separate head bookkeeping is needed. For large or
few allocations this exact-fit design is the right trade-off; if you ever need
a high-frequency small-allocation allocator, a chunked bump allocator would be
the next step — but that's out of scope here.

## License

Apache-2.0. See [LICENSE](LICENSE).

Copyright 2026 Kerlynx Lessig
