# releasepool

A small, single-threaded memory pool for C (linkable from C++).

Group allocations into a region and free them all at once — with Objective-C
`@autoreleasepool`-style scoped syntax, or explicit handles. One header, one
source file, one job.

## Features

- **Two APIs**: scoped macros (`POOL_BEGIN` / `POOL_END`) or explicit
  `ReleasePool` handles.
- **One `malloc` per allocation**; user data lives inline via a flexible array
  member, so teardown frees each node once. Exact size, no chunk waste.
- **Reusable regions**: `POOL_RESET` / `reset_release_pool` drain without
  destroying the pool.
- **Opt-in alignment** for over-aligned types (`long double`, SIMD, DMA).
- **Overflow-safe** size checks and **`NULL`-on-OOM** throughout.
- **`extern "C"`** guards for C++.

## Quick start

```c
#include "releasepool.h"

void handle_request(int fail)
{
    POOL_BEGIN
        char *body = PALLOC(256);
        int  *ids  = PALLOC(sizeof *ids * 16);

        if (fail || body == NULL || ids == NULL) {
            POOL_ABORT;          /* drain now: leaving early skips POOL_END */
            return;
        }

        /* ... use the buffers ... */
    POOL_END                     /* free everything */
}
```

If you leave the `POOL_BEGIN` block early (`return`, `goto`, `break`), you
**must** call `POOL_ABORT` first — otherwise the pool leaks. It destroys the
pool (after it the pool is not usable; just leave the scope). To reuse a pool
instead of destroying it, use `POOL_RESET`.

The macros are sugar over a small handle API (`new_release_pool`, `palloc`,
`aligned_palloc`, `reset_release_pool`, `delete_release_pool`) for when a pool
must outlive a scope — or when you need several pools with independent lifetimes,
or want to allocate into a pool from another function.

## Building

Vendor it (drop `releasepool.c` + `releasepool.h` into your tree) or build it as
a library:

```sh
# quick build of the test
cc -std=c11 -O2 releasepool.c test.c -o test && ./test

# as an installable library
cmake -S . -B build -DCMAKE_BUILD_TYPE=Release -DCMAKE_INSTALL_PREFIX=/usr/local
cmake --build build
cmake --install build
```

After installing, link with `pkg-config --libs releasepool`,
`find_package(releasepool)` in CMake, or plain `-lreleasepool`. See
[Using it as a library](docs/manual.md#12-using-it-as-a-library).

## Documentation

- [Manual](docs/manual.md) — concepts, full API, patterns, pitfalls.

## License

Apache-2.0. See [LICENSE](LICENSE).

Copyright 2026 Kerlynx Lessig
