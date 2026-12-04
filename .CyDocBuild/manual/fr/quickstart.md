---
id: quickstart
title: Intégrer la bibliothèque C++
description: Lier le package installé et effectuer une première conversion.
section: Guides
parent: overview
order: 10
sourceRevision: 1
---

## Lier le package installé {#cmake}

Après la [compilation et l’installation](doc:build), faites pointer `CMAKE_PREFIX_PATH` vers le préfixe installé. Un consommateur partagé n’a besoin que de ce package ; un consommateur statique a aussi besoin des SDK compilateurs activés pour le lien.

```cmake
cmake_minimum_required(VERSION 3.24)
project(ShaderExample LANGUAGES CXX)
find_package(CyShaderConverter CONFIG REQUIRED)
add_executable(example main.cpp)
target_link_libraries(example PRIVATE CyShaderConverter::CyShaderConverter)
```

La cible demande C++20. Les headers publics incluent uniquement la bibliothèque standard et d’autres headers CyShaderConverter.

## Convertir un fragment shader {#convert}

```cpp
#include <CyShaderConverter/Converter.h>
#include <iostream>

int main() {
    namespace cysc = CyShaderConverter;
    cysc::ShaderConverter converter;
    cysc::ConvertOptions options;
    options.sourceLanguage = cysc::ShaderLanguage::Glsl;
    options.targetLanguage = cysc::ShaderLanguage::Slang;
    options.stage = cysc::ShaderStage::Fragment;
    options.emitSpirv = true;
    const auto result = converter.Convert(
        "#version 460\nlayout(location=0)out vec4 color;"
        "void main(){color=vec4(0.5);}", options);
    for (const auto& diagnostic : result.diagnostics)
        std::cerr << diagnostic.file << ':' << diagnostic.line << ':'
                  << diagnostic.column << ' ' << diagnostic.message << '\n';
    if (!result.success) return 1;
    std::cout << result.targetSource;
    return 0;
}
```

`targetSource` contient le texte, `spirv` contient les mots 32 bits lorsqu’ils sont demandés et `reflection` décrit l’interface active sélectionnée. Les résultats possèdent leurs données. `stats` fournit la durée en microsecondes, les hits de cache, la taille SPIR-V en octets et le backend d’émission.

## Vérifier les backends disponibles {#availability}

Appelez `ShaderConverter::Backends()` pour consulter `slang`, `glslang`, `spirvCross` et `spirvTools`. L’absence d’un backend optionnel peut rendre une conversion indisponible. Un échec fournit des diagnostics au lieu de présenter comme réussi un texte shader non contrôlé.

`Reflect(source, options)` compile, valide et réfléchit sans émission textuelle. `DetectLanguage(source, filename)` détecte le langage ; indiquez le stage lorsqu’une inférence est ambiguë.
