---
id: troubleshooting
title: Diagnostiquer une conversion
description: Résoudre les problèmes de backends, includes, profils et déploiement.
section: Guides
parent: overview
order: 100
sourceRevision: 1
---

## Partir des diagnostics {#diagnostics}

Examinez `success` et conservez tous les diagnostics. Chacun possède une sévérité, un message, un fichier, une ligne, une colonne et un `stageTag`. Une position nulle signifie que le compilateur n’a pas fourni de localisation. Un warning n’implique pas un échec ; ne classez pas les erreurs en recherchant le mot « error » dans le shader.

| Symptôme | Vérification et correction |
|---|---|
| Backend indisponible | Consultez `Backends()` ou `--version` ; fournissez le SDK/préfixe CMake manquant puis reconfigurez. |
| Stage non inféré | Indiquez `stage`/`--stage` et le bon `entryPoint`/`--entry`. |
| Include/import absent | Vérifiez sourceName, chemins et noms canoniques ; contrôlez que le resolver retourne le fichier demandé. |
| maxIncludeDepth/maxSourceBytes | Corrigez un cycle ou une taille involontaire, ou augmentez explicitement la limite C++ pour des entrées fiables. |
| Profil HLSL promu/fonctionnalité impossible | Choisissez un modèle supporté suffisant ou adaptez le shader aux capacités de la cible. |
| Échec de vérification du source généré | Gardez la vérification active et conservez source généré et diagnostics pour examiner la construction non supportée. |
| Interface/réflexion différente | Comparez types/bindings, layout des buffers, qualificatifs IO et modes d’exécution ; tenez compte du remappage cible explicite. |
| Slang introuvable au chargement | Déployez l’installation complète avec runtimes compagnons, pas seulement le binaire CyShaderConverter. |
| Dépendance absente du package statique | Fournissez aussi les préfixes des SDK compilateurs au configure CMake consommateur. |

## Isoler l’entrée {#isolate}

Réduisez le shader en conservant l’échec, indiquez explicitement source/cible/stage et gardez macros/includes reproductibles. Comparez `OptLevel::None` au niveau demandé. Utilisez désassemblage SPIR-V et [réflexion](doc:reflection) pour examiner les changements d’interface ; ils ne prouvent pas le comportement GPU.

Pour signaler un problème, donnez versions de bibliothèque/backends, options, shader minimal et diagnostics pertinents dans le suivi du dépôt. Retirez les contenus propriétaires et les chemins d’includes locaux des exemples partagés.
