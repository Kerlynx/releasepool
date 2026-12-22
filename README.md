# releasepool

A lightweight, single-threaded memory pool for C (linkable from C++).

Group allocations into a region and free them all at once — with Objective-C
`@autoreleasepool`-style scoped syntax, or explicit handles.

## Features

- **Automatic scope cleanup (recommended)**: `AUTO_POOL_BEGIN` /
  `AUTO_POOL_END` in `autoreleasepool.h`.
- **Manual scoped macros**: `POOL_BEGIN` / `POOL_END` for compilers without
  automatic cleanup support.
- **Handle API**: explicit `ReleasePool` handles for multiple or long-lived
  pools.
- **Allocation variants**: `palloc`, zero-initializing `pcalloc`, and
  over-aligned `aligned_palloc`.
- **One `malloc` per allocation**; user data lives inline via a flexible array
  member, so teardown frees each node once. Exact size, no chunk waste.
- **Reusable regions**: `POOL_RESET` / `reset_release_pool` drain without
  destroying the pool.
- **Overflow-safe** size checks and **`NULL`-on-OOM** throughout.
- **`extern "C"`** guards for C++.

## Quick start

```c
#include "autoreleasepool.h"

void handle_request(int fail)
{
    AUTO_POOL_BEGIN
        char *body = PALLOC(256);
        int  *ids  = PALLOC(sizeof *ids * 16);

        if (fail || body == NULL || ids == NULL)
            return;              /* pool is freed automatically */

        /* ... use the buffers ... */
    AUTO_POOL_END                /* free everything */
}
```

`AUTO_POOL_BEGIN` / `AUTO_POOL_END` use GCC/Clang `cleanup` attributes or MSVC
SEH, so the pool is freed on every scope exit, including early returns. To reuse
a pool, use `POOL_RESET`.

For compilers without automatic cleanup support, include `releasepool.h` and
use `POOL_BEGIN` / `POOL_END`. If you leave that block early (`return`, `goto`,
`break`), call `POOL_ABORT` first — otherwise the pool leaks.

The macros are sugar over a small handle API (`new_release_pool`, `palloc`,
`pcalloc`, `aligned_palloc`, `reset_release_pool`, `delete_release_pool`) for
when a pool must outlive a scope — or when you need several pools with
independent lifetimes, or want to allocate into a pool from another function.

## Building

Vendor it (copy `releasepool.c` and `include/releasepool.h`, plus
`include/autoreleasepool.h` if needed) or build it as a library:

```sh
# quick build of the test
cc -std=c11 -Iinclude -O2 releasepool.c test.c -o test && ./test

# as an installable library
cmake -S . -B build -DCMAKE_BUILD_TYPE=Release -DCMAKE_INSTALL_PREFIX=/usr/local
cmake --build build
ctest --test-dir build --output-on-failure
cmake --install build
```

After installing, link with `pkg-config --cflags --libs releasepool`,
`find_package(releasepool)` in CMake, or plain `-I/usr/local/include
-L/usr/local/lib -lreleasepool`. See
[Using it as a library](docs/manual.md#using-it-as-a-library).

## Documentation

- [Manual](docs/manual.md) — concepts, API reference, patterns, pitfalls.

## License

Apache-2.0. See [LICENSE](LICENSE).

Copyright 2026 Kerlynx Lessig
