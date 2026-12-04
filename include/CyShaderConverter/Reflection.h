#pragma once
#include "Export.h"
#include "Types.h"
#include <array>
#include <string_view>

namespace CyShaderConverter {
enum class ResourceKind : std::uint8_t {
    UniformBuffer,
    StorageBuffer,
    SampledImage,
    SeparateImage,
    Sampler,
    StorageImage,
    PushConstant,
    SubpassInput,
    AccelerationStructure
};
struct TypeDescription {
    std::string scalarType;
    std::uint32_t bitWidth = 0, vectorSize = 1, columns = 1;
    std::vector<std::uint32_t> arrayDimensions;
    bool operator==(const TypeDescription&) const = default;
};
struct BufferMember {
    std::string name;
    TypeDescription type;
    std::uint32_t offset = 0, size = 0, arrayStride = 0, matrixStride = 0;
    MatrixLayout matrixLayout = MatrixLayout::Auto;
    std::vector<BufferMember> members;
};
struct ResourceBinding {
    std::string name;
    std::string instanceName;
    ResourceKind kind = ResourceKind::UniformBuffer;
    std::uint32_t descriptorSet = 0, binding = 0, count = 1, byteSize = 0;
    bool readOnly = true;
    TypeDescription type;
    std::vector<BufferMember> members;
    std::string imageDimension;
    TypeDescription sampledType;
    std::uint32_t imageFormat = 0;
    bool imageArrayed = false, imageMultisampled = false, imageDepth = false;
};
struct InterfaceVariable {
    std::string name;
    std::uint32_t location = 0, component = 0;
    TypeDescription type;
    bool builtIn = false;
    std::string semantic;
    std::uint32_t index = 0;
    bool flat = false, noPerspective = false, centroid = false, sample = false, patch = false;
};
struct ExecutionMode {
    std::uint32_t mode = 0;
    std::vector<std::uint32_t> operands;
    bool operator==(const ExecutionMode&) const = default;
};
struct EntryPoint {
    std::string name;
    ShaderStage stage = ShaderStage::Auto;
    std::array<std::uint32_t, 3> workgroupSize{1, 1, 1};
    std::vector<ExecutionMode> executionModes;
};
struct ShaderReflection {
    std::vector<ResourceBinding> resources;
    std::vector<InterfaceVariable> inputs, outputs;
    std::vector<EntryPoint> entryPoints;
    CYSHADERCONVERTER_API std::string ToJson() const;
    // Ignores debug names; compares layouts, descriptors, stages, workgroups, user IO and builtin semantics.
    CYSHADERCONVERTER_API bool InterfaceEquivalent(const ShaderReflection& other,
                                                   std::string* reason = nullptr) const;
};
} // namespace CyShaderConverter
