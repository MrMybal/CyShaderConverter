---
id: c-api
title: Référence de l’ABI C
description: Créer un converter, inspecter les résultats empruntés et libérer les handles opaques.
section: Référence
parent: overview
order: 80
kind: api
sourceRevision: 2
---

## Propriété et initialisation {#ownership}

Incluez `CyShaderConverter/CApi.h`. Initialisez options et configuration avec `cysc_options_init` et `cysc_config_init` ; ne recréez pas manuellement les valeurs par défaut. `struct_size` et `abi_version` sont contrôlés. L’ABI C opaque actuelle est en version 1. Depuis la 1.2, `cysc_config` se termine par `disk_cache_bytes`, `max_source_bytes`, `max_include_depth` et `confine_includes` ; un appelant compilé avec la 1.1 transmet un `struct_size` plus petit et conserve leurs valeurs par défaut.

`cysc_create` retourne un handle de converter et `cysc_convert` un handle propriétaire de résultat. Une erreur de shader retourne normalement un résultat non nul dont le succès vaut false. Un handle nul indique une erreur d’argument, d’ABI ou d’allocation : consultez `cysc_last_error()`, chaîne propre au thread et bornée à 2047 octets.

## Exemple C complet {#example}

```c
#include <CyShaderConverter/CApi.h>
#include <stdio.h>
#include <string.h>

int main(void) {
    cysc_options options;
    cysc_options_init(&options);
    options.source_language = CYSC_GLSL;
    options.target_language = CYSC_SLANG;
    options.stage = CYSC_FRAGMENT;
    cysc_converter* converter = cysc_create(NULL);
    if (!converter) return 1;
    const char* text = "#version 460\nlayout(location=0)out vec4 c;"
                       "void main(){c=vec4(1);}";
    cysc_result* result = cysc_convert(converter, text, strlen(text), &options);
    int ok = result && cysc_result_success(result);
    if (ok) {
        size_t length = 0;
        const char* output = cysc_result_source(result, &length);
        fwrite(output, 1, length, stdout);
    }
    cysc_result_free(result);
    cysc_destroy(converter);
    return ok ? 0 : 1;
}
```

## Inspecter un résultat {#getters}

| Fonction | Résultat |
|---|---|
| `cysc_result_success` | Non nul en cas de succès shader |
| `cysc_result_source` | Texte cible emprunté ; longueur en octets |
| `cysc_result_spirv` | Mots uint32 empruntés ; nombre en mots |
| `cysc_result_reflection_json` | JSON de réflexion emprunté |
| `cysc_result_disassembly` | Désassemblage emprunté |
| `cysc_result_diagnostic_count`, `cysc_result_diagnostic` | Énumération des diagnostics structurés |
| `cysc_result_duration_us`, `cysc_result_cache_hit`, `cysc_result_disk_cache_hit` | Statistiques de conversion |
| `cysc_result_emission_backend` | Backend ayant émis le texte (`CYSC_EMISSION_*`) |

Les pointeurs empruntés restent valides jusqu’à `cysc_result_free`. Ne libérez pas les chaînes avec un autre allocateur. Un résultat peut survivre au converter. Appelez `cysc_result_free` et `cysc_destroy` exactement une fois par handle possédé.

`cysc_backend_mask()` utilise Slang=1, glslang=2, SPIRV-Cross=4 et SPIRV-Tools=8. `cysc_version()` retourne la version de la bibliothèque. Les options numériques de profils suivent l’ordre des enums C++ dans `Types.h`.

## Conversion par lot {#batch}

`cysc_convert_batch(converter, items, count, max_threads, results)` convertit un tableau de `cysc_batch_item` (source, longueur en octets, options ou NULL pour les valeurs par défaut) et range un résultat propriétaire par élément, dans l’ordre d’entrée. Elle retourne 1 en cas de succès. Sur un argument invalide, elle retourne 0, met NULL dans chaque case et renseigne `cysc_last_error()`. Libérez chaque résultat avec `cysc_result_free`.

## Includes et lien {#integration}

`cysc_include_callback` fournit nom canonique, contenu et longueur en octets. Les chaînes retournées sont copiées avant le callback suivant. Conservez un état de callback vivant et thread-safe pour les conversions simultanées.

Un consommateur C partagé n’a pas besoin de fichier source C++. Le lien statique nécessite un linker/runtime C++ et les bibliothèques SDK privées. L’API C++ utilise les layouts STL : runtimes compatibles et recompilation sont nécessaires lors des mises à jour modifiant ces layouts.
