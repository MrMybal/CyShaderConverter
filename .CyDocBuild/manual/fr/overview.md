---
id: overview
title: CyShaderConverter
description: Convertir les shaders et exploiter leur interface SPIR-V validée.
section: Guides
order: 0
sourceRevision: 1
---

## Choisir un parcours {#getting-started}

CyShaderConverter est une bibliothèque standalone C++20 avec un outil en ligne de commande et une ABI C. Convertissez GLSL, HLSL et Slang dans les deux sens, normalisez un langage source ou compilez vers SPIR-V. Les cibles GLSL comprennent Vulkan et OpenGL desktop.

- [Intégrer la bibliothèque C++](doc:quickstart).
- [Compiler avec des SDK locaux](doc:build).
- [Convertir des fichiers ou dossiers](doc:cli).
- [Appeler l’ABI C](doc:c-api).

## Comprendre un succès de conversion {#results}

Le SPIR-V est validé dans le processus. Par défaut, le source généré est recompilé indépendamment, validé et comparé à son interface réfléchie. OpenGL utilise l’interface cible remappée. Examinez `success` et `diagnostics` avant d’exploiter un résultat.

```diagram
{"type":"flow","title":"Parcours de conversion","description":"Un source et ses options produisent du code shader validé et une interface réfléchie.","nodes":[{"id":"source","label":"Source + options","x":0,"y":0},{"id":"converter","label":"ShaderConverter","x":240,"y":0},{"id":"result","label":"Code + réflexion","x":480,"y":0}],"edges":[{"from":"source","to":"converter"},{"from":"converter","to":"result"}]}
```

La compilation et la comparaison d’interface ne prouvent pas l’équivalence numérique du rendu. Votre application choisit toujours les fonctionnalités du périphérique, les états du pipeline et les états des samplers. Consultez les [profils et limites](doc:compatibility) avant de convertir une famille de shaders.

## Conserver le converter {#reuse}

Réutilisez une instance pendant votre service ou tâche de compilation pour conserver sessions compilateurs, caches de résultats et workers batch. Le guide [batch et cache](doc:batch-cache) détaille la concurrence et les limites de ressources.
