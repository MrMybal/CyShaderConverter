---
id: build
title: Compiler et installer
description: Configurer CMake sans téléchargement et sélectionner les SDK shaders locaux.
section: Guides
parent: quickstart
order: 20
sourceRevision: 1
---

## Préparer les toolchains {#requirements}

Utilisez CMake 3.24+, Ninja et un compilateur C++20 : clang-cl/lld-link ou MSVC sous Windows, clang++/lld ou GCC sous Linux. Conservez des compilateurs, runtimes C++ et builds SDK compatibles. Les règles de compilation macOS sont fournies, mais macOS n’est pas une plateforme validée pour cette version.

Les backends utilisent des installations locales de Slang, glslang, SPIRV-Cross et SPIRV-Tools. Les SDK Khronos doivent fournir leurs packages CMake installés ; Slang a besoin de ses headers, de sa bibliothèque et de ses runtimes compagnons. CMake ne les télécharge pas.

La détection utilise `VULKAN_SDK`, `CMAKE_PREFIX_PATH` et les racines explicites :

| Racine | SDK |
|---|---|
| `CYSHADERCONVERTER_SLANG_ROOT` | Slang |
| `CYSHADERCONVERTER_GLSLANG_ROOT` | glslang |
| `CYSHADERCONVERTER_SPIRV_CROSS_ROOT` | SPIRV-Cross |
| `CYSHADERCONVERTER_SPIRV_TOOLS_ROOT` | SPIRV-Tools |

Remplacez les chemins d’exemple ci-dessous par vos préfixes SDK installés.

## Windows {#windows}

Lancez les commandes dans un environnement développeur Visual Studio, ou utilisez `tools/DevShell.ps1`, l’assistant fourni pour une installation Community.

```powershell
. ./tools/DevShell.ps1
cmake --preset verify `
  -DCMAKE_C_COMPILER=clang-cl -DCMAKE_CXX_COMPILER=clang-cl `
  -DCMAKE_LINKER=lld-link `
  -DCMAKE_PREFIX_PATH="SDK_PREFIX" `
  -DCYSHADERCONVERTER_SLANG_ROOT="SLANG_PREFIX"
cmake --build build --parallel 8
ctest --test-dir build --output-on-failure
cmake --install build
```

Pour MSVC, utilisez un autre dossier de build et `cl` pour les deux compilateurs. Le projet détecte le préfixe d’includes MSVC localisé utilisé par Ninja.

## Linux {#linux}

```sh
cmake -S . -B build -G Ninja -DCMAKE_BUILD_TYPE=Release \
  -DCMAKE_C_COMPILER=clang -DCMAKE_CXX_COMPILER=clang++ \
  -DCMAKE_EXE_LINKER_FLAGS=-fuse-ld=lld \
  -DCMAKE_SHARED_LINKER_FLAGS=-fuse-ld=lld \
  -DCMAKE_PREFIX_PATH="$SDK_PREFIX" \
  -DCYSHADERCONVERTER_SLANG_ROOT="$SLANG_PREFIX" \
  -DCMAKE_INSTALL_PREFIX="$PWD/build/install"
cmake --build build --parallel 8
cmake --install build
```

Pour GCC, sélectionnez `gcc`/`g++` et retirez les flags lld. Définissez `SDK_PREFIX` et `SLANG_PREFIX` avant ces commandes.

## Builds optionnels et déploiement {#options}

`CYSHADERCONVERTER_ENABLE_SLANG`, `ENABLE_GLSLANG`, `ENABLE_SPIRV_CROSS` et `ENABLE_SPIRV_TOOLS` portent tous le préfixe complet `CYSHADERCONVERTER_`. Chaque option vaut ON par défaut et peut être désactivée. Tests et benchmarks sont opt-in avec `CYSHADERCONVERTER_BUILD_TESTS` et `CYSHADERCONVERTER_BUILD_BENCHMARKS`. `BUILD_SHARED_LIBS=OFF` produit une bibliothèque CyShaderConverter statique.

`tools/BuildLocalDependencies.ps1` et `.sh` compilent les sources déjà placées dans `.deps` ; ils ne récupèrent aucun dépôt. Le [guide d’intégration portable](https://github.com/MrMybal/CyShaderConverter/blob/main/docs/ConsumerHandoff.md) donne les révisions figées.

Déployez l’arbre installé complet. Les runtimes Slang sont copiés dans `bin` sous Windows et `lib` sous Linux. Le chargement Linux utilise des chemins relatifs à la bibliothèque et à la CLI installées. Un consommateur statique a besoin des dépendances de lien SDK privées ; le SDK Slang peut rester partagé. Recompilez les consommateurs C++ lors d’un changement de version ou d’ABI STL/CRT.
