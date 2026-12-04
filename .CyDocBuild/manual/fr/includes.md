---
id: includes
title: Résoudre includes et imports
description: Fournir des fichiers virtuels, des macros et des limites de source communes.
section: Guides
parent: conversion
order: 50
sourceRevision: 1
---

## Fournir les fichiers en mémoire {#memory}

```cpp
#include <CyShaderConverter/Converter.h>

namespace cysc = CyShaderConverter;
cysc::MemoryIncludeResolver files;
files.Add("common/color.h", "float4 shade(){return float4(1,0,0,1);}");
cysc::ConvertOptions options;
options.sourceLanguage = cysc::ShaderLanguage::Slang;
options.targetLanguage = cysc::ShaderLanguage::Spirv;
options.stage = cysc::ShaderStage::Fragment;
options.includeResolver = &files;
cysc::ShaderConverter converter;
auto result = converter.Convert(
    "#include \"common/color.h\"\n"
    "[shader(\"fragment\")]float4 main():SV_Target0{return shade();}", options);
```

Conservez le resolver jusqu’à la fin de la conversion ou du batch. `MemoryIncludeResolver` synchronise Add, Remove et Resolve. Un resolver personnalisé implémente `Resolve(requested, includingFile, systemInclude) const` et retourne un `IncludeResult` propriétaire optionnel avec nom canonique et contenu. Il doit supporter les appels simultanés lorsque le converter est partagé. Les sessions persistantes ne conservent aucun pointeur de resolver.

## Fichiers et prétraitement {#filesystem}

Sans resolver virtuel, chemins d’includes et nom du source guident la résolution sur disque. `FileSystemIncludeResolver` expose aussi ce comportement explicitement. `defines` contient des couples nom/valeur de macros et `includePaths` les chemins de recherche.

Les préprocesseurs natifs traitent includes conditionnels et imports Slang. Les contenus observés par les compilateurs et les recherches infructueuses participent à l’invalidation du cache, y compris les includes calculés. GLSL conserve la syntaxe acceptée par glslang ; il n’acquiert pas toutes les extensions du préprocesseur C.

## Quotas et cycles {#limits}

`ConverterConfig::maxSourceBytes` vaut 16 Mio par défaut et `maxIncludeDepth` vaut 64. Le budget d’octets compte le source racine et chaque fichier canonique effectivement consommé une fois. Les branches inactives ne le consomment pas. Les limites s’appliquent aux trois frontends, aux includes calculés et aux hits de cache. Un fallback ne peut pas effacer un quota dépassé.

Les cycles sont diagnostiqués ; les gardes d’include peuvent autoriser une récursion protégée. Utilisez des noms canoniques stables pour reconnaître un même fichier. Les échecs du resolver remontent dans les diagnostics de conversion.
