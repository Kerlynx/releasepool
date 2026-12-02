# releasepool — Manual

This is the reference manual for `releasepool`. For a quick introduction, see
the [README](../README.md).

## Contents

1. [Introduction](#1-introduction)
2. [Concepts](#2-concepts)
3. [Tutorial: the macro API](#3-tutorial-the-macro-api)
4. [Tutorial: the handle API](#4-tutorial-the-handle-api)
5. [API reference](#5-api-reference)
6. [Semantics and contract](#6-semantics-and-contract)
7. [Patterns](#7-patterns)
8. [Pitfalls](#8-pitfalls)
9. [Design notes](#9-design-notes)
10. [Debugging](#10-debugging)
11. [When to use it](#11-when-to-use-it)
12. [Using it as a library](#12-using-it-as-a-library)

## 1. Introduction

`releasepool` is a small, single-threaded **region allocator** for C. You
allocate many blocks into a *pool*, then free them **all at once** — either at
the end of a scope, or when you explicitly drain the pool.

It exists because C has no destructors or `defer`. When a function allocates
several temporary buffers and has several failure paths, freeing each one on
each path is error-prone. A region collapses that into one teardown that runs no
matter how you leave.

There are two front-ends over the same core:

- **Macros** (`POOL_BEGIN` … `POOL_END`): scoped, Objective-C
  `@autoreleasepool`-style.
- **Handles** (`ReleasePool`): explicit, region-style lifetime control.

## 2. Concepts

### Regions and lifetime

A pool owns a set of allocations. Its lifetime is whatever you make it: a
`{ … }` block (macros) or an explicit `delete_release_pool` (handles). When it
ends, every block it owns is freed together.

### Ownership

Memory from a pool belongs to the pool. You never free individual allocations,
and once the pool drains, every pointer it handed out is invalid.

### Nesting

Pools can nest. The macro allocators use the **innermost** pool in scope; each
nested `POOL_BEGIN` opens a new one, and its `POOL_END` frees only that pool's
memory.

## 3. Tutorial: the macro API

Open a pool, allocate, and let the closing macro free everything:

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

- `POOL_BEGIN` opens the pool; `POOL_END` frees and destroys it.
- `PALLOC(n)` allocates `n` bytes; `PALIGNED(n, a)` allocates `a`-aligned bytes.
- **Always call `POOL_ABORT` before leaving the block early** (`return`,
  `goto`, `break`, or `continue`) — otherwise the pool leaks. C has no
  scope-exit hook, so nothing else frees it.
- To reuse a pool without leaving the scope, call **`POOL_RESET`**:

```c
POOL_BEGIN
    for (int i = 0; i < 100; i++) {
        POOL_RESET;            /* drop the previous iteration's data */
        char *scratch = PALLOC(128);
        /* ... */
    }
POOL_END
```

### Why `POOL_ABORT`?

> **Rule: if you leave a `POOL_BEGIN` block early — by `return`, `goto`,
> `break`, or `continue` — you must call `POOL_ABORT` first. Otherwise the pool
> and everything it allocated leak.**

It helps to see what the macros actually expand to. `POOL_BEGIN` / `POOL_END`
are just a block with a `free` at the end:

```c
{
    ReleasePool RELEASE_POOL = new_release_pool();
    /* ... your code ... */
    delete_release_pool(RELEASE_POOL);   /* POOL_END: runs only if reached */
}
```

That `delete_release_pool` is an ordinary statement — the *last* one in the
block. **Standard C has no scope-exit hook** (no destructors, no `defer`), so it
runs only if control actually reaches it. A `return`, `goto`, `break`, or
`continue` that leaves the block early *jumps over* it, and everything allocated
in the pool — plus the pool itself — leaks:

```c
/* WRONG: the error path leaks the pool and everything in it */
int read_config(void)
{
    POOL_BEGIN
        char *buf = PALLOC(4096);
        if (buf == NULL || !read_ok(buf))
            return -1;            /* skips POOL_END -> leak */
        /* ... */
    POOL_END
    return 0;
}
```

`POOL_ABORT` **destroys the pool**: it frees everything and sets the handle to
`NULL`, so the pool is not usable afterwards. It means "abandon this work and
leave," not "start over" (for that, use `POOL_RESET`). Because the handle
becomes `NULL`, a later `POOL_END` or `reset` is a harmless no-op — you can't
double-free if you fall through — but you should simply leave the scope.

```c
/* RIGHT: drain explicitly, then leave */
int read_config(void)
{
    POOL_BEGIN
        char *buf = PALLOC(4096);
        if (buf == NULL || !read_ok(buf)) {
            POOL_ABORT;           /* free the pool now */
            return -1;            /* nothing left to leak */
        }
        /* ... */
    POOL_END
    return 0;
}
```

This is the one discipline the macro API asks of you, and it exists precisely
because C cannot do it for you. Languages with `@autoreleasepool` or destructors
get this automatically on every exit path; portable C requires the explicit
call, placed before each early exit.

## 4. Tutorial: the handle API

Handles aren't just "macros with more typing." They give you two things the
scoped macros **cannot** express:

1. **Several pools in one scope, each with its own lifetime.** Macros open and
   close a single region; handles let pools with different lifetimes sit side by
   side.
2. **Allocate into a pool that lives outside the current scope.** A handle is a
   plain value, so you can pass it to a callee and have *it* allocate into a
   pool the caller owns.

Several pools, independent lifetimes:

```c
ReleasePool request = new_release_pool();   /* lives for the whole request */
ReleasePool scratch = new_release_pool();   /* lives for one step */

char *name = palloc(request, 64);
char *tmp  = palloc(scratch, 256);

/* ... */

reset_release_pool(scratch);   /* drop only the step's scratch ... */
/* ... `name` is still valid ... */

delete_release_pool(scratch);
delete_release_pool(request);
```

Allocating into a caller's pool from a callee:

```c
void build_message(ReleasePool out)      /* allocate into the caller's pool */
{
    char *text = palloc(out, 128);
    /* ... */
}

/* caller */
ReleasePool msg = new_release_pool();
build_message(msg);                      /* `text` lives until `msg` is drained */
delete_release_pool(msg);
```

The base lifecycle is still `new_release_pool` → `palloc` / `aligned_palloc` →
`reset_release_pool` (drain, keep) or `delete_release_pool` (drain, destroy).

## 5. API reference

### Types

`ReleasePool` — an opaque handle to a pool (a pointer to an internal node). You
only ever hold and pass it; you never dereference it.

### Macros

| Macro | Expands to |
| --- | --- |
| `POOL_BEGIN` | `{ ReleasePool RELEASE_POOL = new_release_pool();` |
| `POOL_END` | `delete_release_pool(RELEASE_POOL); }` |
| `POOL_ABORT` | `do { delete_release_pool(RELEASE_POOL); RELEASE_POOL = NULL; } while (0)` |
| `POOL_RESET` | `reset_release_pool(RELEASE_POOL)` |
| `PALLOC(n)` | `palloc(RELEASE_POOL, n)` |
| `PALIGNED(n, a)` | `aligned_palloc(RELEASE_POOL, n, a)` |

Notes:

- `POOL_BEGIN` / `POOL_END` must be paired; they form a block.
- `POOL_ABORT` frees the pool immediately and sets `RELEASE_POOL` to `NULL`, so
  the pool is not usable afterwards. It is the early-exit cleanup — see
  [Why `POOL_ABORT`?](#why-pool_abort) for when and why to use it.
- `POOL_RESET` frees but keeps the pool usable.
- Because the macros just use a local variable named `RELEASE_POOL`, nesting
  works by shadowing: the inner `POOL_BEGIN` declares a new `RELEASE_POOL`.

### Functions

#### `ReleasePool new_release_pool(void)`

Create an empty pool. Returns `NULL` on allocation failure.

#### `void *palloc(ReleasePool pool, size_t size)`

Allocate `size` bytes owned by `pool`. Returns a `void *`, or `NULL` if `pool`
is `NULL`, the size overflows, or allocation fails. `size == 0` is allowed and
returns a valid, unique, non-dereferenceable pointer. The result is aligned to
`sizeof(void *)`.

#### `void *aligned_palloc(ReleasePool pool, size_t size, size_t alignment)`

Like `palloc`, but the result is aligned to `alignment`, which must be a
non-zero power of two. Returns `NULL` on bad alignment or failure. Internally
it over-allocates by up to `alignment - 1` bytes to guarantee the alignment.

#### `void reset_release_pool(ReleasePool pool)`

Free every allocation in `pool`, but keep the pool usable. A `NULL` pool is a
no-op.

#### `void delete_release_pool(ReleasePool pool)`

Free every allocation in `pool` and the pool itself. A `NULL` pool is a no-op.

## 6. Semantics and contract

- **Single-threaded.** A pool is not thread-safe. Use one pool per thread and
  never share a pool across threads.
- **Failure is `NULL`.** Every allocation returns `NULL` on failure; check
  every result. A `NULL` pool is safe to pass: `palloc` / `aligned_palloc`
  return `NULL`, and `reset` / `delete` do nothing.
- **Alignment.** `palloc` is aligned to `sizeof(void *)` (8 bytes on 64-bit, 4
  on 32-bit). That is enough for `int`, pointers, and `double` on 64-bit; for
  `double` / `long double` / SIMD on 32-bit, or DMA buffers, use `PALIGNED`.
- **Ownership.** Memory belongs to the pool. It is freed by
  `delete_release_pool`, `reset_release_pool`, `POOL_END`, `POOL_ABORT`, or
  `POOL_RESET`. Never `free` it yourself and never use it afterwards.
- **Early exit needs `POOL_ABORT`.** Leaving a `POOL_BEGIN` block via `return`,
  `goto`, `break`, or `continue` skips `POOL_END`; call `POOL_ABORT` first or
  the pool (and its allocations) leak.
- **Zero size.** `palloc(pool, 0)` returns a valid, unique,
  non-dereferenceable pointer.

## 7. Patterns

### Early-exit cleanup (the `goto` pattern)

The reason the pool exists — one teardown on every path:

```c
int process(void)
{
    int rc = -1;
    ReleasePool pool = new_release_pool();
    char *a = palloc(pool, 64);
    char *b = palloc(pool, 4096);
    if (a == NULL || b == NULL)
        goto out;
    /* ... work, more `goto out` on failure ... */
    rc = 0;
out:
    delete_release_pool(pool);   /* frees a and b on every path */
    return rc;
}
```

### Per-iteration reuse

Create a pool once; drain it each iteration instead of creating/destroying:

```c
ReleasePool pool = new_release_pool();
for (int i = 0; i < n; i++) {
    reset_release_pool(pool);
    /* ... allocate this iteration's temporaries ... */
}
delete_release_pool(pool);
```

### Output pools

Pass a handle to a callee so it can allocate into a caller-owned region:

```c
static void parse_into(ReleasePool out, const char *text);
```

### Interfering with a macro-owned pool

The macros are sugar over the handle API: `POOL_BEGIN` declares a plain
`ReleasePool RELEASE_POOL`, and `PALLOC(x)` is `palloc(RELEASE_POOL, x)`. So a
handle function will accept `RELEASE_POOL` too — but using it on that is
**interference**, and it is worth keeping distinct from ordinary *mixing*:

- **Mixing** — using macros for one pool and handles for separate pools, never
  touching `RELEASE_POOL` — is safe and low-risk.
- **Interference** — handle code reaching into `RELEASE_POOL` to manipulate the
  macro-owned pool — is where it gets subtle. The macro owns that pool's
  lifetime (`POOL_END` / `POOL_ABORT`), so calling
  `delete_release_pool(RELEASE_POOL)` yourself double-frees; and as the logic
  grows, a pool whose lifetime is split between a macro block and hand-written
  calls becomes hard to follow and can hide bugs.

So prefer mixing over interfering: keep the two styles apart. Reaching into
`RELEASE_POOL` is doable if you know exactly what you are doing, but it is much
harder to reason about and carries a much higher risk than simply mixing.

### C++

The header is `extern "C"`, so the library links from C++. Because `PALLOC`
returns `void *`, which does not implicitly convert to `T *` in C++, cast
explicitly:

```cpp
char *buf = static_cast<char *>(PALLOC(128));
```

## 8. Pitfalls

- **Leaving a `POOL_BEGIN` block without `POOL_ABORT`.** A `return`/`goto`/
  `break` skips `POOL_END`, leaking the pool. Call `POOL_ABORT` first.
- **Double free.** Do not call `delete_release_pool(RELEASE_POOL)` yourself and
  then let `POOL_END` delete it again. (`POOL_ABORT` is safe because it nulls
  the handle.)
- **Use after drain.** Pointers handed out by a pool are invalid once the pool
  is reset, aborted, or deleted.
- **Sharing across threads.** Not thread-safe; one pool per thread.
- **Assuming over-alignment.** `palloc` gives only `sizeof(void *)` alignment;
  use `PALIGNED` for anything stricter.
- **`free()`ing pool memory yourself.** The pool owns it; freeing it directly
  corrupts the pool.

## 9. Design notes

The pool is a singly-linked stack. The pool handle is itself the sentinel
(head) node, and `palloc` prepends new nodes. Each node stores its user data
inline via a flexible array member, so an allocation is a single `malloc` of
exactly `header + size` bytes. `delete_release_pool` walks the list freeing the
sentinel first, so no separate head bookkeeping is needed. `reset_release_pool`
frees everything but the sentinel, so the pool can be reused without
reallocating it.

Complexity: allocation is O(1); reset/drain is O(number of allocations).

This exact-fit design is the right trade-off for the large-or-few allocation
case. A high-frequency small-allocation workload would want a chunked bump
allocator instead (fewer `malloc`s, better locality) — that is out of scope for
this library.

## 10. Debugging

There is no built-in debug mode; use the toolchain, which is far more precise:

```sh
# AddressSanitizer + UndefinedBehaviorSanitizer
cc -std=c11 -O1 -g -fsanitize=address,undefined releasepool.c your_app.c -o app

# Leak/UB sweep
valgrind --leak-check=full ./app
```

Because each allocation is its own `malloc`, sanitizers see each block
independently and catch overruns, use-after-free, and double-frees with exact
locations.

## 11. When to use it

Good fits — many allocations, one short shared lifetime, freed together:

- per-request / per-message handling (protocol servers, MQTT/CoAP, HTTP);
- per-frame / per-tick scratch in games and graphics;
- parsers and codecs (build a temporary tree, consume it, drop it);
- multi-step functions with several failure paths (the `goto` pattern);
- embedded per-message work on the FreeRTOS-with-heap tier.

Poor fits:

- long-lived, individually-freed objects;
- anything a framework already reference-counts (GObject, Godot `RefCounted`);
- workloads dominated by *many tiny* allocations, where a bump allocator wins.

## 12. Using it as a library

releasepool is small enough to **vendor** — copy `releasepool.c` and
`releasepool.h` into your tree and add the `.c` to your build. That is often the
simplest option.

You can also **build and install it as a library** and link against it.

### Build and install (CMake)

```sh
cmake -S . -B build -DCMAKE_BUILD_TYPE=Release -DCMAKE_INSTALL_PREFIX=/usr/local
cmake --build build
cmake --install build
```

Pass `-DBUILD_SHARED_LIBS=ON` for a shared library. The install places the
library, `releasepool.h`, a CMake package, and a pkg-config file under the
prefix.

### Link with CMake

```cmake
find_package(releasepool CONFIG REQUIRED)
target_link_libraries(myapp PRIVATE releasepool::releasepool)
```

### Link with pkg-config

```sh
cc $(pkg-config --cflags --libs releasepool) app.c -o app
```

### Link by hand

```sh
cc -I/usr/local/include app.c -L/usr/local/lib -lreleasepool -o app
```

For a non-standard prefix, point each tool at it:
`-DCMAKE_PREFIX_PATH=/opt/releasepool` for `find_package`, or
`PKG_CONFIG_PATH=/opt/releasepool/lib/pkgconfig` for pkg-config.

## License

Apache-2.0. See [LICENSE](../LICENSE).

Copyright 2026 Kerlynx Lessig
