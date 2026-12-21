/* SPDX-License-Identifier: Apache-2.0 */
/*
 * autoreleasepool.h - optional scope-exit macros for releasepool.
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
#pragma once
#include "releasepool.h"

#if defined  (__GNUC__) || defined  (__clang__)

static inline void
release_pool_cleanup(ReleasePool * pool)
{
  delete_release_pool (*pool);
}

#define AUTO_POOL_BEGIN { ReleasePool \
  RELEASE_POOL __attribute__((cleanup(release_pool_cleanup))) \
    = new_release_pool();
#define AUTO_POOL_END }

#elif defined (_MSC_VER)

#define AUTO_POOL_BEGIN { ReleasePool RELEASE_POOL = new_release_pool(); __try {
#define AUTO_POOL_END } __finally { delete_release_pool(RELEASE_POOL); } }

#else

#error "auto release pool not supported"

#endif
