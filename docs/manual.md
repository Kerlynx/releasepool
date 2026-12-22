# releasepool — Manual

Reference manual for `releasepool`. For a quick introduction, see the
[README](../README.md).

## Contents

1. [Introduction](#introduction)
2. [Concepts](#concepts)
3. [Automatic cleanup](#automatic-cleanup)
4. [Manual macro API](#manual-macro-api)
5. [Handle API](#handle-api)
6. [API reference](#api-reference)
7. [Semantics and contract](#semantics-and-contract)
8. [Patterns and pitfalls](#patterns-and-pitfalls)
9. [Design and debugging](#design-and-debugging)
10. [Using it as a library](#using-it-as-a-library)

## Introduction

`releasepool` is a lightweight, single-threaded **region allocator** for C. You
allocate many blocks into a *pool*, then free them **all at once** — either at
the end of a scope, or when you explicitly drain the pool.

It exists because C has no destructors or `defer`. When a function allocates
several temporary buffers and has several failure paths, freeing each one on
each path is error-prone. A pool collapses that into one teardown per region.

The core header is `releasepool.h`. The recommended `autoreleasepool.h` adds
automatic scope-exit cleanup macros for GCC/Clang and MSVC.

## Concepts

### Regions and lifetime

A pool owns a set of allocations. Its lifetime is whatever you make it: a
`{ … }` block (scoped macros) or an explicit `delete_release_pool` (handles).
When it ends, every block it owns is freed together.

### Ownership

Memory from a pool belongs to the pool. You never free individual allocations,
and once the pool drains, every pointer it handed out is invalid.

### Nesting

Pools can nest. The scoped macros use the **innermost** pool in scope; each
nested `POOL_BEGIN` opens a new one, and its `POOL_END` frees only that pool's
memory.

## Automatic cleanup

Include `autoreleasepool.h` to have the pool freed automatically when the block
exits, including early `return` / `goto` / `break`:

```c
#include "autoreleasepool.h"

void handle_request(int fail)
{
    AUTO_POOL_BEGIN
        char   *body = PALLOC(256);
        int    *ids  = PALLOC(sizeof *ids * 16);
        double *v    = PALIGNED(sizeof *v * 4, _Alignof(double));

        if (fail || body == NULL || ids == NULL)
            return;            /* pool is cleaned up automatically */

        /* ... use the buffers ... */
    AUTO_POOL_END
}
```

- GCC/Clang use `__attribute__((cleanup(...)))`; MSVC uses
  `__try` / `__finally`. Other compilers get a `#error`.
- `PALLOC`, `PALIGNED`, `POOL_RESET`, and `POOL_ABORT` work inside
  `AUTO_POOL_BEGIN` because the local pool variable has the same name.
- Do **not** use `POOL_END` to close an `AUTO_POOL_BEGIN` block: it would delete
  the pool without closing the scope, then automatic cleanup would delete it
  again. Use `AUTO_POOL_END`. A nested, matched `POOL_BEGIN` / `POOL_END` pair
  inside `AUTO_POOL_BEGIN` is fine — the inner block shadows `RELEASE_POOL` and
  cleans up only the inner pool.
- `POOL_ABORT` is safe: it nulls the handle, so the automatic cleanup sees
  `NULL` and does nothing.
- On MSVC, SEH `__finally` has C++ exception-unwinding caveats; prefer the
  handle API or avoid throwing through an `AUTO_POOL_BEGIN` block.

## Manual macro API

For compilers without automatic cleanup support, include `releasepool.h` and
use the manual macros. You must clean up explicitly before early exits:

```c
#include "releasepool.h"

void handle_request(int fail)
{
    POOL_BEGIN
        char   *body = PALLOC(256);
        int    *ids  = PALLOC(sizeof *ids * 16);

        if (fail || body == NULL || ids == NULL) {
            POOL_ABORT;          /* free everything, then leave the scope */
            return;
        }

        /* ... use the buffers ... */
    POOL_END                     /* free everything */
}
```

- `POOL_BEGIN` opens a block and creates a pool variable named `RELEASE_POOL`.
- `POOL_END` frees and destroys the pool, then closes the block.
- `PALLOC(n)` allocates `n` bytes; `PALIGNED(n, a)` allocates `a`-aligned
  bytes.
- `POOL_ABORT` frees the pool immediately and sets its handle to `NULL`.
- `POOL_RESET` drains the pool but keeps it usable.

### Early exits

`POOL_BEGIN` / `POOL_END` are just a block with a `delete_release_pool` at the
end:

```c
{
    ReleasePool RELEASE_POOL = new_release_pool();
    /* ... your code ... */
    delete_release_pool(RELEASE_POOL);
}
```

Standard C has no scope-exit hook, so `return`, `goto`, `break`, or `continue`
that leaves the block early jumps over that cleanup and leaks the pool. Call
`POOL_ABORT` before leaving early:

```c
POOL_BEGIN
    char *buf = PALLOC(4096);
    if (buf == NULL || !read_ok(buf)) {
        POOL_ABORT;
        return -1;
    }
    /* ... */
POOL_END
```

`POOL_ABORT` destroys the pool (it is not usable afterwards). Because it sets
`RELEASE_POOL = NULL`, a later cleanup is a harmless no-op.

### Reuse

```c
POOL_BEGIN
    for (int i = 0; i < 100; i++) {
        POOL_RESET;            /* drop the previous iteration's data */
        char *scratch = PALLOC(128);
        /* ... */
    }
POOL_END
```

## Handle API

Handles let you keep several pools with independent lifetimes in one scope, or
pass a pool to another function:

```c
void build_message(ReleasePool out)
{
    char *text = palloc(out, 128);
    /* ... */
}

void handle(void)
{
    ReleasePool request = new_release_pool();
    ReleasePool scratch = new_release_pool();

    char *name = palloc(request, 64);
    build_message(request);

    /* ... */
    reset_release_pool(scratch);   /* drain only scratch */
    delete_release_pool(scratch);
    delete_release_pool(request);
}
```

Allocate into another function's pool and let the owner decide when to free it.

## API reference

### Header summary

- `autoreleasepool.h` — `AUTO_POOL_BEGIN` / `AUTO_POOL_END` (recommended).
- `releasepool.h` — types, functions, and `POOL_*` / `PALLOC` / `PALIGNED`
  macros.

### Types

`ReleasePool` — an opaque handle to a pool (a pointer to an internal node). You
only hold and pass it; never dereference it.

### Macros

| Macro | Expands to |
| --- | --- |
| `AUTO_POOL_BEGIN` | block with automatic cleanup (`autoreleasepool.h`) |
| `AUTO_POOL_END` | closes the auto pool block (`autoreleasepool.h`) |
| `POOL_BEGIN` | `{ ReleasePool RELEASE_POOL = new_release_pool();` |
| `POOL_END` | `delete_release_pool(RELEASE_POOL); }` |
| `POOL_ABORT` | `do { delete_release_pool(RELEASE_POOL); RELEASE_POOL = NULL; } while (0)` |
| `POOL_RESET` | `reset_release_pool(RELEASE_POOL)` |
| `PALLOC(n)` | `palloc(RELEASE_POOL, n)` |
| `PALIGNED(n, a)` | `aligned_palloc(RELEASE_POOL, n, a)` |

### Functions

#### `ReleasePool new_release_pool(void)`

Create an empty pool. Returns `NULL` on allocation failure.

#### `void *palloc(ReleasePool pool, size_t size)`

Allocate `size` bytes owned by `pool`. Returns `NULL` if `pool` is `NULL`, the
size overflows, or allocation fails. `size == 0` returns a valid, unique,
non-dereferenceable pointer. The result is aligned to `sizeof(void *)`.

#### `void *pcalloc(ReleasePool pool, size_t num, size_t size)`

Allocate `num * size` bytes owned by `pool`, zero-initialized. Checks
`num * size` for overflow. Returns `NULL` if `pool` is `NULL`, the size
overflows, or allocation fails. A zero total size returns a valid, unique,
non-dereferenceable pointer.

#### `void *aligned_palloc(ReleasePool pool, size_t size, size_t alignment)`

Like `palloc`, but the result is aligned to `alignment`, which must be a
non-zero power of two. Returns `NULL` on bad alignment or failure. Internally
allocates up to `alignment - 1` extra bytes to satisfy the alignment.

#### `void reset_release_pool(ReleasePool pool)`

Free every allocation in `pool`, but keep the pool usable. A `NULL` pool is a
no-op.

#### `void delete_release_pool(ReleasePool pool)`

Free every allocation in `pool` and the pool itself. A `NULL` pool is a no-op.

## Semantics and contract

- **Single-threaded.** Use one pool per thread; never share a pool across
  threads.
- **Failure is `NULL`.** Check every allocation result. A `NULL` pool is safe:
  allocations return `NULL`, and `reset` / `delete` do nothing.
- **Alignment.** `palloc` / `pcalloc` are aligned to `sizeof(void *)` (typically
  8 bytes on 64-bit, 4 on 32-bit). Use `aligned_palloc` / `PALIGNED` for
  over-aligned types such as `long double`, SIMD vectors, or DMA buffers.
- **Zeroing.** `palloc` and `aligned_palloc` leave memory uninitialized;
  `pcalloc` zeroes every allocated byte.
- **Ownership.** Memory belongs to the pool. It is freed by
  `delete_release_pool`, `reset_release_pool`, `POOL_END`, `POOL_ABORT`,
  `POOL_RESET`, or `AUTO_POOL_END`. Never `free` it yourself and never use it
  afterwards.
- **Early exit.** With `POOL_BEGIN`, call `POOL_ABORT` before `return`, `goto`,
  `break`, or `continue`. With `AUTO_POOL_BEGIN`, cleanup is automatic; use
  `AUTO_POOL_END` to close the block.

## Patterns and pitfalls

### Early-exit cleanup with handles

```c
int process(void)
{
    int rc = -1;
    ReleasePool pool = new_release_pool();
    char *a = palloc(pool, 64);
    char *b = pcalloc(pool, 16, sizeof *b);
    if (a == NULL || b == NULL)
        goto out;
    /* ... more `goto out` on failure ... */
    rc = 0;
out:
    delete_release_pool(pool);   /* frees a and b on every path */
    return rc;
}
```

### Per-iteration reuse

Create a pool once; drain it each iteration:

```c
ReleasePool pool = new_release_pool();
for (int i = 0; i < n; i++) {
    reset_release_pool(pool);
    /* ... allocate this iteration's temporaries ... */
}
delete_release_pool(pool);
```

### Mixing macros and handles

Using macros for one pool and handles for separate pools is fine. Reaching into
the macro-owned `RELEASE_POOL` is risky: calling `delete_release_pool` yourself
and then letting `POOL_END` / `AUTO_POOL_END` run causes a double free.

### Pitfalls

- Leaving `POOL_BEGIN` early without `POOL_ABORT` leaks the pool.
- Using `POOL_END` to close `AUTO_POOL_BEGIN` (instead of `AUTO_POOL_END`)
  double-frees the pool; a matched nested `POOL_BEGIN` / `POOL_END` is fine.
- Using pointers after reset/drain/delete is invalid.
- Freeing pooled memory with `free()` corrupts the pool.
- Assuming over-alignment from `palloc` — use `PALIGNED`.

### C++

The header is `extern "C"`, so the library links from C++. Cast `void *` results
explicitly:

```cpp
char *buf = static_cast<char *>(PALLOC(128));
```

## Design and debugging

The pool is a singly-linked stack. The handle itself is the sentinel head
node, and allocations prepend new nodes. Each node stores its data inline via a
flexible array member, so each allocation is one `malloc` of
`header + size` bytes. `delete_release_pool` frees the list; `reset_release_pool`
frees all allocations but keeps the sentinel usable.

Allocation is O(1); reset/delete is O(number of allocations).

There is no built-in debug mode; use sanitizers and Valgrind:

```sh
cc -std=c11 -Iinclude -O1 -g -fsanitize=address,undefined releasepool.c your_app.c -o app
valgrind --leak-check=full ./app
```

## Using it as a library

Vendor it by copying `releasepool.c` and `include/releasepool.h` (plus
`include/autoreleasepool.h` if you use `AUTO_POOL_*`) into your tree.

### Build and install (CMake)

```sh
cmake -S . -B build -DCMAKE_BUILD_TYPE=Release -DCMAKE_INSTALL_PREFIX=/usr/local
cmake --build build
ctest --test-dir build --output-on-failure
cmake --install build
```

Pass `-DBUILD_SHARED_LIBS=ON` for a shared library. The install places the
library, both headers, a CMake package, and a pkg-config file under the prefix.

### Link with CMake

```cmake
find_package(releasepool CONFIG REQUIRED)
target_link_libraries(myapp PRIVATE releasepool::releasepool)
```

### Link with pkg-config

```sh
cc app.c $(pkg-config --cflags --libs releasepool) -o app
```

### Link by hand

```sh
cc -I/usr/local/include app.c -L/usr/local/lib -lreleasepool -o app
```

For a non-standard prefix, use `-DCMAKE_PREFIX_PATH=/opt/releasepool` for
`find_package`, or `PKG_CONFIG_PATH=/opt/releasepool/lib/pkgconfig` for
pkg-config.

## License

Apache-2.0. See [LICENSE](../LICENSE).

Copyright 2026 Kerlynx Lessig
