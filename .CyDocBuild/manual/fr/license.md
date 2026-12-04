---
id: license
title: Licence et composants
description: Retrouver la licence du projet et les conditions des composants distribués.
section: Référence
parent: overview
order: 110
sourceRevision: 1
---

## CyShaderConverter {#project}

CyShaderConverter est sous licence MIT : **Copyright (c) 2026 MrMybal CyberAlien**. Conservez le fichier LICENSE du projet lors de la redistribution.

## Composants compilateurs {#compilers}

| Composant | Conditions | Périmètre |
|---|---|---|
| Slang | Apache-2.0 avec exception LLVM | Compilateur/émetteur optionnel ; runtimes partagés compagnons selon le déploiement |
| glslang | BSD-3/BSD-2 et notices complètes des composants | Frontend GLSL/HLSL et génération SPIR-V optionnels |
| SPIRV-Cross | Apache-2.0 | Émission de source et réflexion optionnelles |
| SPIRV-Tools | Apache-2.0 | Validation/optimisation optionnelles au build ; nécessaire aux conversions validées |
| SPIRV-Headers | MIT et notices propres aux fichiers | Définitions SPIR-V pour la compilation |

Les notices complètes figurent sous `docs/ThirdPartyLicenses` dans les sources et `share/CyShaderConverter/ThirdPartyLicenses` dans le package installé. Ce tableau est un index, pas un remplacement de ces conditions.

## Lecteur du manuel {#reader}

Ce manuel utilise **CyDoc Reader 0.2.0** (MIT). Son outillage emploie marked, PrismJS et esbuild sous leurs licences MIT. Leurs notices complètes sont aussi distribuées dans `DocData/assets/licenses`. Ce sont des composants de documentation, pas des dépendances des headers publics C++. La lecture du manuel exporté ne nécessite ni Node.js ni serveur.
