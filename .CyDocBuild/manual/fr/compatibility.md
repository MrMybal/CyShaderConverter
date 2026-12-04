---
id: compatibility
title: Profils et limites de compatibilité
description: Comprendre les limites des cibles, les layouts et les garanties de vérification.
section: Référence
parent: conversion
order: 90
sourceRevision: 1
---

## Choisir un shader model suffisant {#profiles}

Les cibles HLSL couvrent SM5.0, 6.0, 6.2 et 6.6. Une cible nécessitant des capacités supérieures au modèle demandé échoue au lieu d’accepter silencieusement une promotion de profil Slang. Mesh/Task et les stages ray tracing nécessitent ici le choix SM6.6 exposé. Certains échantillonnages de textures entières nécessitent HLSL 6.7 et ne peuvent pas être exprimés avec la cible maximale 6.6 de cette API. Les builtins non supportés produisent aussi des diagnostics.

SM5.0 ne possède pas de register spaces. La sortie alloue des plages physiques disjointes par classe de registre D3D, tout en conservant les sets/bindings canoniques dans les attributs Vulkan. Utilisez l’interface adaptée à votre renderer ; la réflexion SPIR-V n’est pas une réflexion DXIL/DXBC.

Le support dépend du stage, des fonctionnalités et des versions de backends. Les chemins courants vertex/fragment/compute/geometry et les chemins supplémentaires Mesh/Task/RayQuery n’impliquent pas que toute combinaison avancée tessellation ou ray tracing soit disponible. L’activation des extensions du périphérique reste à votre charge.

## Préserver le layout mémoire attendu {#layout}

Les qualificatifs de matrices et `#pragma pack_matrix` définissent les conventions de stockage. Le code généré peut introduire des wrappers typés pour représenter des layouts mixtes de tableaux de matrices. Les réécritures de tableaux entiers ou membres masqués non résolues de façon conservatrice échouent. Les modes conservant le source HLSL gardent structure et commentaires, mais ne remplacent pas généralement le frontend HLSL.

La conversion de samplers combinés résout les origines globales, tableaux de descripteurs et helpers pouvant être inlinés. Une provenance d’image/sampler non résolue reste un échec explicite. Séparation, appariement et aplatissement OpenGL peuvent changer les bindings : consultez le [remappage de réflexion](doc:reflection#mapping).

## Portée de la vérification {#guarantees}

Le round-trip par défaut vérifie compilation, validité SPIR-V et interface active. Il n’exécute pas le shader sur GPU, ne reproduit pas les états pipeline/samplers du renderer et ne prouve pas l’équivalence numérique. Avec `verifyOutput=false`, le texte généré n’est pas certifié par ces contrôles.

Le lifting OpenGL legacy traite les uniforms nus et les graphies anciennes courantes. Ce n’est pas un émulateur complet de GLSL ES, Shadertoy ou des pipelines fixes OpenGL.

Windows et Linux x64 sont les environnements de build supportés décrits ici. Les règles macOS sont présentes sans validation sur cette cible. Les consommateurs C++ doivent être recompilés lors des changements de layout ABI ; l’ABI C opaque est versionnée séparément.
