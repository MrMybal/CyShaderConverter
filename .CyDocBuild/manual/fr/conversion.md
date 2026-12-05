---
id: conversion
title: Choisir une conversion
description: Choisir langage, stage, profil cible et options de vérification.
section: Guides
parent: overview
order: 30
sourceRevision: 2
---

## Langages et stages {#languages}

`ConvertOptions::sourceLanguage` accepte `Auto`, `Glsl`, `Hlsl`, `Slang` et le binaire `Spirv`. Indiquez explicitement `targetLanguage`. Les trois langages sources peuvent cibler les deux autres, eux-mêmes ou SPIR-V, selon les capacités des backends et du profil.

Renseignez `sourceName` pour les includes et les diagnostics. `entryPoint` vaut `main` par défaut. L’inférence du stage utilise l’extension du fichier (sans tenir compte de la casse), les attributs `[shader("...")]` y compris l’alias `pixel`, et des marqueurs du source comme les intrinsèques mesh/task ; indiquez `stage` en cas d’ambiguïté. La détection du langage utilise l’extension, le nombre magique SPIR-V, une directive `#version` (GLSL) ou des déclarations propres à Slang comme `import`/`module` ; tout le reste est traité comme HLSL. Le GLSL legacy (`attribute`, `varying`, `gl_FragColor`) et le GLSL ES sont relevés en GLSL desktop 450. Un SPIR-V binaire se fournit comme une vue d’octets de taille multiple de quatre ; sélectionnez une entrée non ambiguë.

## Profils cibles {#profiles}

| Champ | Valeurs | Défaut |
|---|---|---|
| `glslTarget` | Vulkan460, Vulkan450, OpenGL460, OpenGL450, OpenGL330 | Vulkan460 |
| `hlslTarget` | SM5_0, SM6_0, SM6_2, SM6_6 | SM6_0 |
| `vulkanVersion` | V1_2, V1_3, V1_4 | V1_2 |

Le profil doit représenter les fonctionnalités du shader. La sortie HLSL est du source, pas du DXIL/DXBC. La page [compatibilité](doc:compatibility#profiles) détaille les stages avancés et le remappage des registres.

## Style du source et layout {#style}

`slangMode` propose `Idiomatic`, `PreserveSource` et `CompatHlsl`. Le mode idiomatique produit du Slang normalisé avec buffers typés et attributs natifs. Les autres modes partent du HLSL original et gardent commentaires et organisation avec les modifications nécessaires. Ils peuvent refuser les constructions que le moderniseur conservateur ne sait pas réécrire sûrement.

`matrixLayout` vaut `Auto`, `RowMajor` ou `ColumnMajor`. Auto respecte les conventions explicites et utilise les défauts row-major de Slang et column-major de HLSL. `samplerPolicy` vaut `Auto`, `Combined` ou `Separate` ; séparer ou combiner des descripteurs peut modifier les bindings. Utilisez la [réflexion retournée](doc:reflection).

## Validation et sorties {#verification}

`verifyOutput=true` recompile le texte généré, le valide et compare son interface. Sa désactivation retire ces contrôles sur le texte généré ; le SPIR-V canonique reste validé. `optimization` choisit `None`, `Size` ou `Performance`.

`emitReflection` vaut true par défaut. Activez `emitSpirv` pour garder le SPIR-V avec le texte et `emitSpirvDisassembly` pour lire l’IR. Une cible SPIR-V retourne directement ses mots. `preserveDebugNames=false` retire les noms de debug après synthèse et réflexion.

`invertY` et `halfZ` s’appliquent uniquement aux vertex shaders. Cette dernière option calcule `(z+w)/2`. Aucun remappage inverse n’est déduit automatiquement du profil cible. `autoMapOpenGLUniforms=true` lève les uniforms legacy nus dans un bloc canonique.
