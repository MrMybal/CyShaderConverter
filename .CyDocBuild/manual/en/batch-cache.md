---
id: batch-cache
title: Batch conversion and caching
description: Reuse workers and compiler sessions while controlling result caches.
section: Guides
parent: conversion
order: 60
revision: 2
---

## Submit a batch {#batch}

```cpp
std::vector<CyShaderConverter::BatchItem> items;
items.push_back({firstSource, firstOptions});
items.push_back({secondSource, secondOptions});
auto results = converter.ConvertBatch(items, 8);
```

Results keep input order. Check every result's `success`; one shader failure does not turn other results into success or hide their diagnostics. `maxThreads=0` chooses the automatic worker count. Reuse the converter to retain its workers and compiler sessions.

Concurrent Convert and ConvertBatch calls are supported on one instance. Synchronize movement/destruction externally, and keep supplied include resolvers alive and thread-safe. A batch started from inside a resolver runs on dedicated threads, so it neither deadlocks the pool nor re-enters a compiler; a single `Convert` must not be called synchronously from a resolver.

## Configure result caches {#cache}

```cpp
CyShaderConverter::ConverterConfig config;
config.memoryCacheEntries = 1024;
config.memoryCacheBytes = 64 * 1024 * 1024;
config.diskCachePath = "shader-cache";
config.diskCacheBytes = 512 * 1024 * 1024; // 0 = unlimited
CyShaderConverter::ShaderConverter converter(config);
```

The memory cache uses up to 16 shards and LRU eviction with opportunistic recency updates under contention. Keys cover source, options and observed include contents/search probes. The optional disk cache persists code, SPIR-V, reflection and diagnostics, with dependency manifests for reopening in another converter. A disk hit is promoted to the memory cache. `diskCacheBytes` bounds the directory: the least recently used entries are removed first, checked on the first write and then every 32 writes, and abandoned temporary files are cleaned up.

`ClearCache()` clears memory results and resets counters; it does not delete disk files. `GetCacheStats()` returns hits, misses, entries and estimated bytes. Result stats distinguish cache hits and disk hits.

## Lifetimes and limits {#lifetimes}

Cache byte limits estimate stored results; they do not bound compiler-internal memory. Compiler globals are owned per converter/thread rather than shared mutably. Each calling thread keeps a bounded pool of up to four converter identities and eight session configurations, with rotation after 128 programs per session. External-thread compiler objects may remain until thread exit; internal workers join on converter destruction.

Disk entries are build-local, tied to implementation/ABI/SDK identity and validated before use. Corrupt or obsolete entries become misses. They are not a stable shader interchange format. Separate cold compiler startup from result-cache and pooled-session costs when sizing a build service.
