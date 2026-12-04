#!/usr/bin/env bash
# Explicit, offline SDK preparation. Place the pinned repositories in .deps first.
set -euo pipefail
task_root=$(cd -- "$(dirname -- "$0")/.." && pwd)
deps_root="$task_root/.deps"
prefix="$deps_root/linux-install"
jobs=${1:-8}
common=(-G Ninja -DCMAKE_BUILD_TYPE=Release -DCMAKE_POSITION_INDEPENDENT_CODE=ON "-DCMAKE_INSTALL_PREFIX=$prefix")
cmake -S "$deps_root/SPIRV-Tools" -B "$deps_root/linux-tools-build" "${common[@]}" \
  "-DSPIRV-Headers_SOURCE_DIR=$deps_root/SPIRV-Headers" -DSPIRV_SKIP_TESTS=ON -DSPIRV_SKIP_EXECUTABLES=ON
cmake --build "$deps_root/linux-tools-build" --parallel "$jobs"
cmake --install "$deps_root/linux-tools-build"
cmake -S "$deps_root/glslang" -B "$deps_root/linux-glslang-build" "${common[@]}" \
  -DENABLE_OPT=OFF -DBUILD_TESTING=OFF -DENABLE_GLSLANG_BINARIES=OFF -DENABLE_HLSL=ON -DGLSLANG_TESTS=OFF
cmake --build "$deps_root/linux-glslang-build" --parallel "$jobs"
cmake --install "$deps_root/linux-glslang-build"
cmake -S "$deps_root/SPIRV-Cross" -B "$deps_root/linux-cross-build" "${common[@]}" \
  -DSPIRV_CROSS_ENABLE_TESTS=OFF -DSPIRV_CROSS_CLI=OFF -DSPIRV_CROSS_ENABLE_MSL=OFF -DSPIRV_CROSS_ENABLE_CPP=OFF -DSPIRV_CROSS_ENABLE_C_API=OFF
cmake --build "$deps_root/linux-cross-build" --parallel "$jobs"
cmake --install "$deps_root/linux-cross-build"
