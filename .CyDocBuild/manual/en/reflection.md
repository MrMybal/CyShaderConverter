---
id: reflection
title: Use shader reflection
description: Build descriptor layouts and inspect buffers, images and stage interfaces.
section: Reference
parent: conversion
order: 40
revision: 1
---

## Reflect the selected interface {#interface}

Include `CyShaderConverter/Reflection.h`. `ConvertResult::reflection` describes the selected entry's active interface. Unused resource declarations are excluded. A binary input may retain other entry points even though reflection describes the selected one.

`resources` includes uniform/storage buffers, combined and separate images, samplers, storage images, push constants, subpass inputs and acceleration structures. Each binding records set, binding, descriptor count, byte size and access information. Image fields describe dimension, sampled type, format, arraying, multisampling and depth.

`BufferMember` records offset, size, array/matrix stride, matrix layout, type and nested members. A zero array dimension represents a runtime array. Synthetic physical matrix wrappers are presented through a unified matrix view with their actual offsets and strides.

`inputs` and `outputs` expose locations, components, output index, types, interpolation qualifiers and unified builtin semantics. Structured IO is flattened into located members. Entry metadata includes stage, workgroup dimensions and SPIR-V execution modes/operands.

## Export and compare {#compare}

```cpp
auto reflected = converter.Reflect(source, options);
if (reflected.success) {
    auto json = reflected.reflection.ToJson();
    std::string reason;
    bool compatible = reflected.reflection.InterfaceEquivalent(
        anotherReflection, &reason);
}
```

`InterfaceEquivalent` ignores debug names and physical builtin representation while comparing the unified active interface, including image metadata, IO decorations, execution modes and buffer layouts. A precise scalar-storage/byte-address compatibility case is normalized for HLSL lowering. This is a layout/interface comparison, not a proof of computed values or side effects.

## Build your application layout {#mapping}

Use the returned bindings after a sampler-policy change. With output verification enabled, OpenGL reflection describes the remapped target interface: sets are flattened and push constants become representable uniforms/blocks. That interface can differ from the original Vulkan layout. With verification disabled, reflection remains the source canonical interface and does not certify the text's remapping.

HLSL SM5.0 physical D3D registers can differ from the canonical Vulkan attributes. This API reflects SPIR-V; it does not reflect DXIL/DXBC register allocations.
