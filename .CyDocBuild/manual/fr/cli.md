---
id: cli
title: Convertir avec cyshaderconv
description: Convertir fichiers ou dossiers, exporter réflexion et désassemblage.
section: Guides
parent: overview
order: 70
sourceRevision: 2
---

## Premières commandes {#commands}

Lancez les commandes depuis les sources après compilation ; ajoutez le dossier de l’exécutable au PATH ou utilisez son chemin complet. Les exemples emploient le corpus fourni.

```sh
cyshaderconv tests/Corpus/pbr.frag --to slang -o material.slang --reflect-json material.json
cyshaderconv tests/Corpus/particles.comp --to spirv --opt performance -o particles.spv --disasm particles.spvasm
cyshaderconv shader-folder --to hlsl --hlsl sm6.6 -o converted --jobs 8
cyshaderconv --version
cyshaderconv --help
```

Une entrée dossier nécessite un dossier de sortie. Les chemins relatifs sont conservés avec ajout d’une extension cible. Seules les extensions shaders supportées sont traitées, sans tenir compte de la casse : vertex/fragment/compute/geometry, tessellation, Mesh/Task, extensions GLSL ray tracing, `.glsl`, `.hlsl`, `.fx`, `.slang` et `.spv`. Les en-têtes (`.hlsli`, `.fxh`) ne sont lus qu’à travers les includes.

## Sélectionner un profil {#profiles}

| Option | Valeurs acceptées |
|---|---|
| `--from` | auto, glsl, hlsl, slang, spirv |
| `--to` | glsl, hlsl, slang, spirv |
| `--glsl` | vulkan460, vulkan450, opengl460, opengl450, opengl330 |
| `--hlsl` | sm5.0, sm6.0, sm6.2, sm6.6 |
| `--vulkan` | 1.2, 1.3, 1.4 |
| `--slang-mode` | idiomatic, preserve, compat |
| `--opt` | none, size, performance |
| `--matrix` | auto, row, column |
| `--samplers` | auto, combined, separate |

Utilisez `--stage vertex|fragment|compute|geometry` pour les stages courants ; tessellation (`hull`/`domain`), `mesh`, `task`/`amplification`, stages ray (`raygen`, `intersection`, `anyhit`, `closesthit`, `miss`, `callable`) et `auto` sont aussi acceptés, de même que `pixel`, les noms d’extension GLSL (`vert`, `frag`, `rgen`, `rchit`…) et les noms courts HLSL (`vs`, `ps`, `cs`, `gs`, `hs`, `ds`, `ms`, `as`). `--entry NAME` sélectionne l’entrée. `-I PATH` ajoute un dossier d’includes et `-D NAME[=VALUE]` définit une macro. Ces deux options prennent un argument séparé. `--confine-includes` limite les includes sur disque aux dossiers d’includes et au dossier du source.

## Sorties et diagnostics {#output}

La vérification est activée par défaut ; `--no-verify` retire les contrôles du source généré. `--invert-y` et `--half-z` appliquent les transformations vertex. `--cache PATH` active le cache disque et `--cache-limit MIB` borne sa taille (512 Mio par défaut, 0 pour illimité). `--jobs N` accepte de 0 (automatique) à 1024.

`--reflect-json PATH` exporte la réflexion et `--disasm PATH` le désassemblage. Pour un dossier, ces options activent des fichiers compagnons près de chaque sortie. Le texte peut être envoyé à stdout ; le SPIR-V binaire nécessite `-o`.

Les diagnostics sont envoyés à stderr avec fichier, ligne, colonne et tag de stage. Codes de sortie : **0** succès, **1** échec de shader/conversion, **2** erreur d’argument ou d’I/O. Conservez les diagnostics lorsque la CLI est appelée par un système de build.
