---
id: reflection
title: Exploiter la réflexion
description: Construire les layouts de descripteurs et examiner buffers, images et interfaces de stages.
section: Référence
parent: conversion
order: 40
sourceRevision: 1
---

## Réfléchir l’interface sélectionnée {#interface}

Incluez `CyShaderConverter/Reflection.h`. `ConvertResult::reflection` décrit l’interface active de l’entrée sélectionnée. Les déclarations de ressources inutilisées sont exclues. Un binaire d’entrée peut conserver d’autres entrées, même si la réflexion décrit uniquement celle sélectionnée.

`resources` comprend buffers uniform/storage, images combinées et séparées, samplers, images de stockage, push constants, entrées de subpass et structures d’accélération. Chaque binding fournit set, binding, nombre de descripteurs, taille et accès. Les champs d’image décrivent dimension, type échantillonné, format, tableau, multisampling et profondeur.

`BufferMember` fournit offset, taille, strides de tableau/matrice, layout de matrice, type et membres imbriqués. Une dimension nulle représente un tableau runtime. Les wrappers physiques synthétiques de matrices sont présentés sous une vue matrice unifiée avec leurs vrais offsets et strides.

`inputs` et `outputs` exposent locations, composants, index de sortie, types, qualificatifs d’interpolation et sémantiques builtin unifiées. Les IO structurés sont aplatis en membres localisés. Les métadonnées d’entrée comprennent stage, dimensions de workgroup et modes d’exécution SPIR-V avec opérandes.

## Exporter et comparer {#compare}

```cpp
auto reflected = converter.Reflect(source, options);
if (reflected.success) {
    auto json = reflected.reflection.ToJson();
    std::string reason;
    bool compatible = reflected.reflection.InterfaceEquivalent(
        anotherReflection, &reason);
}
```

`InterfaceEquivalent` ignore les noms de debug et la représentation physique des builtins en comparant l’interface active unifiée, dont images, décorations IO, modes d’exécution et layouts de buffers. Un cas précis de compatibilité stockage scalaire/byte-address est normalisé pour l’abaissement HLSL. Cette comparaison porte sur les layouts et interfaces, pas sur les valeurs calculées ou les effets de bord.

## Construire le layout de l’application {#mapping}

Utilisez les bindings retournés après un changement de politique des samplers. Avec la vérification activée, la réflexion OpenGL décrit l’interface cible remappée : sets aplatis et push constants transformés en uniforms/blocs représentables. Cette interface peut différer du layout Vulkan d’origine. Sans vérification, la réflexion reste celle du source canonique et ne certifie pas le remappage textuel.

Les registres physiques D3D du HLSL SM5.0 peuvent différer des attributs Vulkan canoniques. Cette API réfléchit le SPIR-V ; elle ne réfléchit pas les allocations de registres DXIL/DXBC.
