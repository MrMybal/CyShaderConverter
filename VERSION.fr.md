# CyShaderConverter 1.2.0

Livraison source de la bibliothèque C++20, de la CLI et de l’ABI C. Ces notes n’attribuent aucune classification Alpha/Beta/Stable ni release binaire précompilée.

## Comportements disponibles

- Conversion bidirectionnelle GLSL/HLSL/Slang, normalisation et SPIR-V validé/optimisé.
- Recompilation round-trip et contrôle de l’interface active par défaut, dont le remappage OpenGL explicite.
- Dépendances d’includes/imports observées par les compilateurs, quotas communs et caches persistants.
- Samplers combinés/séparés et partagés ; layouts de tableaux de matrices ; émission native Slang et fallback SPIRV-Cross.
- Layouts de ressources actives, images, IO structurés et modes d’exécution dans la réflexion.
- Batchs parallèles, diagnostics structurés, profils CLI et package CMake déplaçable.
- Confinement optionnel des includes, cache disque borné avec promotion en mémoire, définitions de macros validées.
- Détection du langage et du stage plus fiable (HLSL DXR, alias `pixel`, marqueurs mesh/task, extensions sans casse) et relèvement du GLSL ES / GLSL legacy.
- Réflexion OpenGL identique avec ou sans vérification ; noms explicites dans le JSON de réflexion.
- Ajouts à l’ABI C : conversion par lot, chaîne de version, statistiques de hit disque et de backend d’émission, configuration étendue.
- Manuel hors ligne anglais/français avec CyDoc Reader 0.2.0.

## Compatibilité

Recompilez les consommateurs C++ : `ConverterConfig` a reçu de nouveaux champs. Les bibliothèques partagées Unix utilisent SOVERSION 3. L’ABI C opaque reste en version 1, compatible en source et en binaire avec les appelants 1.1.

Windows et Linux x64 sont les environnements de build supportés. macOS n’est pas validé sur cible. Le HLSL émis est du source, pas du DXIL/DXBC. Certaines fonctionnalités ne sont pas représentables dans le modèle demandé, dont des échantillonnages entiers dépassant SM6.6. La réécriture conservant le source est prudente ; les combinaisons avancées tessellation/ray tracing dépendent des backends. La compilation et le contrôle d’interface ne prouvent pas l’équivalence numérique GPU.

Consultez la [compatibilité du manuel](Documentation/Documentation.html#/fr/compatibility) et le [guide d’intégration](docs/ConsumerHandoff.md). Signalez les problèmes reproductibles dans le [dépôt](https://github.com/MrMybal/CyShaderConverter) ; ces notes ne maintiennent pas d’inventaire distinct de tickets de bugs.
