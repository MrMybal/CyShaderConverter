---
id: batch-cache
title: Conversion batch et cache
description: Réutiliser workers et sessions compilateurs en contrôlant les caches de résultats.
section: Guides
parent: conversion
order: 60
sourceRevision: 2
---

## Soumettre un batch {#batch}

```cpp
std::vector<CyShaderConverter::BatchItem> items;
items.push_back({firstSource, firstOptions});
items.push_back({secondSource, secondOptions});
auto results = converter.ConvertBatch(items, 8);
```

Les résultats gardent l’ordre des entrées. Examinez le `success` de chacun ; l’échec d’un shader ne transforme pas les autres résultats en succès et ne masque pas leurs diagnostics. `maxThreads=0` choisit automatiquement le nombre de workers. Réutilisez le converter pour conserver workers et sessions compilateurs.

Les appels Convert et ConvertBatch simultanés sont supportés sur une instance. Synchronisez extérieurement déplacement/destruction et conservez les resolvers d’includes vivants et thread-safe. Un batch lancé depuis un resolver s’exécute sur des threads dédiés : il ne bloque pas le pool et ne réentre pas dans un compilateur ; n’appelez pas un `Convert` isolé de façon synchrone depuis un resolver.

## Configurer les caches {#cache}

```cpp
CyShaderConverter::ConverterConfig config;
config.memoryCacheEntries = 1024;
config.memoryCacheBytes = 64 * 1024 * 1024;
config.diskCachePath = "shader-cache";
config.diskCacheBytes = 512 * 1024 * 1024; // 0 = illimité
CyShaderConverter::ShaderConverter converter(config);
```

Le cache mémoire utilise au plus 16 shards et une éviction LRU dont la récence est mise à jour de façon opportuniste sous contention. Les clés couvrent source, options, contenus des includes et recherches observées. Le cache disque optionnel conserve code, SPIR-V, réflexion et diagnostics, avec manifestes de dépendances pour rouvrir dans un autre converter. Un hit disque est promu dans le cache mémoire. `diskCacheBytes` borne le dossier : les entrées les moins récemment utilisées sont supprimées d’abord, avec un contrôle à la première écriture puis toutes les 32 écritures, et les fichiers temporaires abandonnés sont nettoyés.

`ClearCache()` vide les résultats mémoire et remet les compteurs à zéro ; il ne supprime pas les fichiers disque. `GetCacheStats()` retourne hits, misses, entrées et octets estimés. Les statistiques d’un résultat distinguent hits de cache et hits disque.

## Durées de vie et limites {#lifetimes}

Les budgets d’octets estiment les résultats stockés ; ils ne bornent pas la mémoire interne des compilateurs. Les globaux compilateurs appartiennent au couple converter/thread, sans partage d’état mutable. Chaque thread appelant garde un pool borné de quatre identités de converters et huit configurations de session, avec rotation après 128 programmes par session. Les objets des threads externes peuvent subsister jusqu’à leur fin ; les workers internes sont joints à la destruction.

Les entrées disque sont propres au build, liées à l’identité de l’implémentation, de l’ABI et des SDK, et validées avant utilisation. Une entrée corrompue ou obsolète devient un miss. Ce n’est pas un format stable d’échange de shaders. Distinguez démarrage à froid, cache de résultats et sessions réutilisées pour dimensionner un service.
