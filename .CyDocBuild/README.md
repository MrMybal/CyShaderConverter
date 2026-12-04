# Documentation workspace

The human manual is authored in `manual/en` and `manual/fr`. Both editions must have matching page IDs and explicit anchors; increment English `revision` when meaning changes and update French `sourceRevision` after translation.

This workspace pins **CyDoc Reader 0.2.0** through an official local package archive placed in `vendor/` (not committed). Node.js 22+ is required only for generation. The generated `Documentation/` tree is committed and installed, so CMake consumers do not need Node.js.

From the repository root, first prepare the archive from a trusted, already-built CyDoc 0.2.0 checkout. Set `CYDOC_ROOT` to that checkout, then run:

```sh
npm pack "$CYDOC_ROOT" --ignore-scripts --pack-destination .CyDocBuild/vendor
```

This explicit preparation reads the existing SDK build without running its prepack script. It does not modify the CyDoc checkout. The C++ library build and the exported reader do not require this archive. Then install the pinned documentation toolchain:

```sh
cd .CyDocBuild
npm ci --ignore-scripts --no-audit --no-fund
npm run build
npm run check
```

Both CyDoc commands write the export. Modify authored Markdown/assets rather than editing generated bundles or manifests. Keep `Documentation.html`, `DocAI.md`, and the entire `DocData/` directory together. No optional media module is enabled for this text/API manual. The static workflow diagram is compiled without a media dependency.

The local archive must be the `cydoc` 0.2.0 package, not the CyDoc Studio application and not an unrelated npm-registry package. The reader's default book favicon comes from CyDoc. Its MIT terms and the Markdown/highlighting/bundler notices are retained under `assets/licenses` and `docs/ThirdPartyLicenses`. Retain the archive integrity recorded in `package-lock.json` when updating tooling.

Keep working notes and verification reports under the ignored `internal/` directory or `build/`, outside the human content roots. Do not copy audit or generation histories into the manual's navigation/search.
