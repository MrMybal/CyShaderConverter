<table width="100%">
  <tr>
    <td width="300" align="left" valign="top">
      <a href="Documentation/Documentation.html#/fr/overview">Manuel (HTML local)</a><br>
      <a href="https://github.com/MrMybal/CyShaderConverter">Dépôt</a><br><br>
      <sub>README</sub><br><a href="README.md">English</a> · <a href="README.fr.md">Français</a>
    </td>
    <td width="400" align="center" valign="middle">
      <strong>CyShaderConverter</strong><br><code>GLSL ↔ HLSL ↔ Slang</code><br><sub>C++20 · SPIR-V</sub>
    </td>
    <td width="300" align="right" valign="top">
      <p><sub>Licence de la bibliothèque</sub><br><a href="LICENSE"><strong>MIT</strong></a></p>
      <p><sub>Version</sub><br><a href="VERSION.fr.md"><strong>1.2.0</strong></a><br><strong>Distribution source</strong></p>
      <p><sub>Compilation depuis les sources<br>Windows x64 · Linux x64</sub></p>
    </td>
  </tr>
</table>

<h1 align="center">CyShaderConverter</h1>
<p align="center">Par <a href="https://github.com/MrMybal">CyberAlien</a></p>

Bibliothèque standalone C++20 de conversion, validation, optimisation et réflexion de shaders. Intégrez-la dans un renderer, un éditeur ou un pipeline de build, ou utilisez `cyshaderconv` et son ABI C versionnée.

> **Distribution source · 1.2.0**
>
> Compilez avec des SDK shaders locaux. Aucune release binaire précompilée ni classification de stabilité n’est attribuée ici. Consultez les [notes de version et limites de compatibilité](VERSION.fr.md).

## Convertir et inspecter les shaders

Convertissez GLSL, HLSL et Slang dans les deux sens, normalisez un source dans son langage ou produisez du SPIR-V validé. Les cibles GLSL comprennent Vulkan 450/460 et OpenGL 330/450/460 ; HLSL couvre SM5.0, 6.0, 6.2 et 6.6.

Slang, glslang, SPIRV-Cross et SPIRV-Tools fonctionnent **dans le processus**. Le source généré est recompilé indépendamment et son interface active contrôlée par défaut. La réflexion expose bindings, offsets/strides, layouts de matrices, métadonnées d’images, IO de stages et modes d’exécution. Ces contrôles ne prouvent pas l’équivalence numérique GPU.

- **Styles de source** : Slang idiomatique, modes conservant le source HLSL et de compatibilité.
- **Contrôle des layouts** : matrices row/column-major, samplers combinés/séparés, lifting des uniforms OpenGL legacy et transformations de coordonnées vertex.
- **Intégration** : includes/imports virtuels, diagnostics structurés, batchs parallèles et sessions compilateurs persistantes.
- **Caches** : résultats XXH64 shardés et persistance disque optionnelle avec invalidation des includes.
- **Interfaces** : headers C++20 uniquement STL, ABI C opaque v1 et CLI avec réflexion JSON et désassemblage.

---

## Installation

Utilisez CMake 3.24+, Ninja et un compilateur C++20. Windows supporte clang-cl/lld-link ou MSVC ; Linux supporte clang++/lld ou GCC. Les règles macOS sont fournies sans validation sur cette cible.

Installez des SDK **locaux** compatibles pour Slang, glslang, SPIRV-Cross et SPIRV-Tools. CMake ne les télécharge jamais. La détection utilise `VULKAN_SDK`, `CMAKE_PREFIX_PATH` et `CYSHADERCONVERTER_{SLANG,GLSLANG,SPIRV_CROSS,SPIRV_TOOLS}_ROOT`. Les backends optionnels absents sont signalés par `ShaderConverter::Backends()`.

Déployez l’installation complète, dont les runtimes Slang compagnons. Un consommateur partagé n’a besoin que du package installé ; un consommateur statique fournit aussi les SDK activés pour le lien.

## Sources, compilation et utilisation

```sh
git clone https://github.com/MrMybal/CyShaderConverter.git
cd CyShaderConverter
```

<details>
<summary>Configurer et installer</summary>

Dans un environnement développeur Windows, remplacez les chemins d’exemple par vos préfixes SDK installés :

```powershell
cmake --preset verify `
  -DCMAKE_C_COMPILER=clang-cl -DCMAKE_CXX_COMPILER=clang-cl -DCMAKE_LINKER=lld-link `
  -DCMAKE_PREFIX_PATH="SDK_PREFIX" -DCYSHADERCONVERTER_SLANG_ROOT="SLANG_PREFIX"
cmake --build build --parallel 8
ctest --test-dir build --output-on-failure
cmake --install build
```

Sous Linux, utilisez `cmake -S . -B build -G Ninja -DCMAKE_BUILD_TYPE=Release`, choisissez `clang`/`clang++` ou `gcc`/`g++` et fournissez les mêmes préfixes SDK. Pour Clang/lld, ajoutez `-DCMAKE_EXE_LINKER_FLAGS=-fuse-ld=lld -DCMAKE_SHARED_LINKER_FLAGS=-fuse-ld=lld`.

Chaque backend possède une option `ENABLE_*` avec le préfixe `CYSHADERCONVERTER_`. Tests et benchmarks sont opt-in avec `CYSHADERCONVERTER_BUILD_TESTS` et `CYSHADERCONVERTER_BUILD_BENCHMARKS`. `BUILD_SHARED_LIBS=OFF` sélectionne une bibliothèque statique. Le [guide d’intégration](docs/ConsumerHandoff.md) fournit révisions de dépendances et commandes complémentaires.

</details>

```cmake
find_package(CyShaderConverter CONFIG REQUIRED)
target_link_libraries(my_renderer PRIVATE CyShaderConverter::CyShaderConverter)
```

```sh
cyshaderconv tests/Corpus/pbr.frag --to slang -o material.slang --reflect-json material.json
cyshaderconv tests/Corpus/particles.comp --to spirv --opt performance -o particles.spv
```

Le manuel bilingue complet est fourni dans `Documentation/`. Ouvrez localement `Documentation/Documentation.html` avec son dossier `DocData/` à côté. GitHub affiche le HTML comme un fichier du dépôt ; il n’exécute pas le lecteur. La lecture ne nécessite ni Node.js ni serveur web. Le lecteur utilise **CyDoc 0.2.0**.

---

## Licence

CyShaderConverter est sous [licence MIT](LICENSE), **Copyright (c) 2026 MrMybal CyberAlien**.

| Bibliothèque · sources | Licence · texte | Utilisation / périmètre |
|---|---|---|
| [Slang](https://github.com/shader-slang/slang) | [Apache-2.0 + LLVM exception](docs/ThirdPartyLicenses/Slang.txt) | Compilateur/émetteur natif ; runtime optionnel |
| [glslang](https://github.com/KhronosGroup/glslang) | [BSD-3/BSD-2 + notices](docs/ThirdPartyLicenses/glslang.txt) | Frontend GLSL/HLSL |
| [SPIRV-Cross](https://github.com/KhronosGroup/SPIRV-Cross) | [Apache-2.0](docs/ThirdPartyLicenses/SPIRV-Cross.txt) | Réflexion et émission de source |
| [SPIRV-Tools](https://github.com/KhronosGroup/SPIRV-Tools) | [Apache-2.0](docs/ThirdPartyLicenses/SPIRV-Tools.txt) | Validation et optimisation |
| [SPIRV-Headers](https://github.com/KhronosGroup/SPIRV-Headers) | [MIT + notices](docs/ThirdPartyLicenses/SPIRV-Headers.txt) | Définitions SPIR-V à la compilation |
| [CyDoc 0.2.0](https://github.com/MrMybal/CyDoc) | [MIT](docs/ThirdPartyLicenses/CyDoc.txt) | Lecteur du manuel et génération |
| [marked](https://github.com/markedjs/marked) | [MIT](docs/ThirdPartyLicenses/marked.txt) | Compilation Markdown du manuel |
| [PrismJS](https://github.com/PrismJS/prism) | [MIT](docs/ThirdPartyLicenses/PrismJS.txt) | Coloration syntaxique du manuel |
| [esbuild](https://github.com/evanw/esbuild) | [MIT](docs/ThirdPartyLicenses/esbuild.txt) | Bundling du manuel |

Conservez les notices tierces complètes lors de la redistribution de leurs composants. Ce tableau est un index de leurs conditions.

## Références

- [Manuel HTML local](Documentation/Documentation.html#/fr/overview)
- [Intégration CMake et consommateurs](docs/ConsumerHandoff.md)
- [Notes de version et limites](VERSION.fr.md)
- [GitHub](https://github.com/MrMybal/CyShaderConverter)
