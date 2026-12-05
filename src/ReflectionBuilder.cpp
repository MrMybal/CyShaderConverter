#include "Internal.h"
#include <algorithm>
#include <functional>
#include <sstream>
#include <tuple>
#if CYSC_HAS_CROSS
#include <spirv_cross/spirv_cross.hpp>
#endif

namespace CyShaderConverter {
namespace {
std::string quote(std::string_view s) {
    std::string r = "\"";
    for (unsigned char c : s) {
        switch (c) {
        case '"':
            r += "\\\"";
            break;
        case '\\':
            r += "\\\\";
            break;
        case '\n':
            r += "\\n";
            break;
        case '\r':
            r += "\\r";
            break;
        case '\t':
            r += "\\t";
            break;
        default:
            if (c < 32) {
                constexpr char hex[] = "0123456789abcdef";
                r += "\\u00";
                r += hex[c >> 4];
                r += hex[c & 15];
            } else
                r += static_cast<char>(c);
        }
    }
    return r + '"';
}
// Numeric enum values stay for compatibility; the *Name fields are self-describing.
std::string_view kindName(ResourceKind kind) {
    switch (kind) {
    case ResourceKind::UniformBuffer:
        return "uniformBuffer";
    case ResourceKind::StorageBuffer:
        return "storageBuffer";
    case ResourceKind::SampledImage:
        return "sampledImage";
    case ResourceKind::SeparateImage:
        return "separateImage";
    case ResourceKind::Sampler:
        return "sampler";
    case ResourceKind::StorageImage:
        return "storageImage";
    case ResourceKind::PushConstant:
        return "pushConstant";
    case ResourceKind::SubpassInput:
        return "subpassInput";
    case ResourceKind::AccelerationStructure:
        return "accelerationStructure";
    }
    return "unknown";
}
std::string_view matrixLayoutName(MatrixLayout layout) {
    return layout == MatrixLayout::RowMajor      ? "rowMajor"
           : layout == MatrixLayout::ColumnMajor ? "columnMajor"
                                                 : "auto";
}
void typeJson(std::ostream& out, const TypeDescription& t) {
    out << "{\"scalarType\":" << quote(t.scalarType) << ",\"bitWidth\":" << t.bitWidth
        << ",\"vectorSize\":" << t.vectorSize << ",\"columns\":" << t.columns << ",\"arrayDimensions\":[";
    bool first = true;
    for (auto a : t.arrayDimensions) {
        if (!first)
            out << ',';
        first = false;
        out << a;
    }
    out << "]}";
}
void memberJson(std::ostream& out, const std::vector<BufferMember>& members) {
    out << '[';
    bool first = true;
    for (const auto& m : members) {
        if (!first)
            out << ',';
        first = false;
        out << "{\"name\":" << quote(m.name) << ",\"offset\":" << m.offset << ",\"size\":" << m.size
            << ",\"arrayStride\":" << m.arrayStride << ",\"matrixStride\":" << m.matrixStride
            << ",\"matrixLayout\":" << int(m.matrixLayout)
            << ",\"matrixLayoutName\":" << quote(matrixLayoutName(m.matrixLayout)) << ",\"type\":";
        typeJson(out, m.type);
        out << ",\"members\":";
        memberJson(out, m.members);
        out << '}';
    }
    out << ']';
}
bool membersEqual(const std::vector<BufferMember>& a, const std::vector<BufferMember>& b) {
    if (a.size() != b.size())
        return false;
    for (std::size_t i = 0; i < a.size(); ++i) {
        const auto& x = a[i];
        const auto& y = b[i];
        if (x.offset != y.offset || x.size != y.size || x.arrayStride != y.arrayStride ||
            x.matrixStride != y.matrixStride || x.matrixLayout != y.matrixLayout || x.type != y.type ||
            !membersEqual(x.members, y.members))
            return false;
    }
    return true;
}
// A scalar storage block and element zero of a runtime scalar buffer have the same
// descriptor and byte layout. HLSL expresses scalar SSBOs as ByteAddressBuffer views.
bool scalarStorageCompatible(const ResourceBinding& a, const ResourceBinding& b) {
    if (a.kind != ResourceKind::StorageBuffer || a.members.size() != 1 || b.members.size() != 1)
        return false;
    const auto& x = a.members[0];
    const auto& y = b.members[0];
    auto xt = x.type, yt = y.type;
    const bool xr = xt.arrayDimensions == std::vector<std::uint32_t>{0},
               yr = yt.arrayDimensions == std::vector<std::uint32_t>{0};
    if (xr == yr || x.offset != 0 || y.offset != 0 || !x.members.empty() || !y.members.empty())
        return false;
    if (xr)
        xt.arrayDimensions.clear();
    if (yr)
        yt.arrayDimensions.clear();
    const auto stride = xr ? x.arrayStride : y.arrayStride;
    const auto size = xr ? y.size : x.size;
    return xt == yt && xt.columns == 1 && xt.vectorSize == 1 && stride == size && size == xt.bitWidth / 8;
}
} // namespace
std::string ShaderReflection::ToJson() const {
    std::ostringstream s;
    s << "{\"entryPoints\":[";
    bool first = true;
    for (const auto& e : entryPoints) {
        if (!first)
            s << ',';
        first = false;
        s << "{\"name\":" << quote(e.name) << ",\"stage\":" << quote(detail::StageName(e.stage))
          << ",\"workgroupSize\":[" << e.workgroupSize[0] << ',' << e.workgroupSize[1] << ','
          << e.workgroupSize[2] << "],\"executionModes\":[";
        bool firstMode = true;
        for (const auto& mode : e.executionModes) {
            if (!firstMode)
                s << ',';
            firstMode = false;
            s << "{\"mode\":" << mode.mode << ",\"operands\":[";
            bool firstOperand = true;
            for (auto operand : mode.operands) {
                if (!firstOperand)
                    s << ',';
                firstOperand = false;
                s << operand;
            }
            s << "]}";
        }
        s << "]}";
    }
    s << "],\"resources\":[";
    first = true;
    for (const auto& r : resources) {
        if (!first)
            s << ',';
        first = false;
        s << "{\"name\":" << quote(r.name) << ",\"instanceName\":" << quote(r.instanceName)
          << ",\"kind\":" << int(r.kind) << ",\"kindName\":" << quote(kindName(r.kind))
          << ",\"set\":" << r.descriptorSet << ",\"binding\":" << r.binding << ",\"count\":" << r.count
          << ",\"byteSize\":" << r.byteSize << ",\"readOnly\":" << (r.readOnly ? "true" : "false")
          << ",\"type\":";
        typeJson(s, r.type);
        s << ",\"members\":";
        memberJson(s, r.members);
        s << ",\"imageDimension\":" << quote(r.imageDimension) << ",\"imageFormat\":" << r.imageFormat
          << ",\"imageArrayed\":" << (r.imageArrayed ? "true" : "false")
          << ",\"imageMultisampled\":" << (r.imageMultisampled ? "true" : "false")
          << ",\"imageDepth\":" << (r.imageDepth ? "true" : "false") << ",\"sampledType\":";
        typeJson(s, r.sampledType);
        s << '}';
    }
    auto io = [&](std::string_view name, const auto& list) {
        s << "]," << quote(name) << ":[";
        first = true;
        for (const auto& v : list) {
            if (!first)
                s << ',';
            first = false;
            s << "{\"name\":" << quote(v.name) << ",\"location\":" << v.location
              << ",\"component\":" << v.component << ",\"builtIn\":" << (v.builtIn ? "true" : "false")
              << ",\"semantic\":" << quote(v.semantic) << ",\"type\":";
            typeJson(s, v.type);
            s << ",\"index\":" << v.index << ",\"flat\":" << (v.flat ? "true" : "false")
              << ",\"noPerspective\":" << (v.noPerspective ? "true" : "false")
              << ",\"centroid\":" << (v.centroid ? "true" : "false")
              << ",\"sample\":" << (v.sample ? "true" : "false")
              << ",\"patch\":" << (v.patch ? "true" : "false");
            s << '}';
        }
    };
    io("inputs", inputs);
    io("outputs", outputs);
    s << "]}";
    return s.str();
}
bool ShaderReflection::InterfaceEquivalent(const ShaderReflection& other, std::string* reason) const {
    auto fail = [&](std::string s) {
        if (reason)
            *reason = std::move(s);
        return false;
    };
    if (entryPoints.size() != other.entryPoints.size())
        return fail("Entry point count differs");
    for (std::size_t i = 0; i < entryPoints.size(); ++i)
        if (entryPoints[i].stage != other.entryPoints[i].stage ||
            entryPoints[i].workgroupSize != other.entryPoints[i].workgroupSize ||
            entryPoints[i].executionModes != other.entryPoints[i].executionModes)
            return fail("Shader stage/workgroup size differs");
    auto a = resources, b = other.resources;
    auto less = [](const auto& x, const auto& y) {
        return std::tie(x.kind, x.descriptorSet, x.binding) < std::tie(y.kind, y.descriptorSet, y.binding);
    };
    std::sort(a.begin(), a.end(), less);
    std::sort(b.begin(), b.end(), less);
    if (a.size() != b.size())
        return fail("Descriptor/push constant count differs (" + std::to_string(a.size()) + " vs " +
                    std::to_string(b.size()) + ")");
    for (std::size_t i = 0; i < a.size(); ++i) {
        const auto& x = a[i];
        const auto& y = b[i];
        if (x.kind != y.kind || x.descriptorSet != y.descriptorSet || x.binding != y.binding ||
            x.count != y.count || x.readOnly != y.readOnly || x.imageDimension != y.imageDimension ||
            x.sampledType != y.sampledType || x.imageFormat != y.imageFormat ||
            x.imageArrayed != y.imageArrayed || x.imageMultisampled != y.imageMultisampled ||
            x.imageDepth != y.imageDepth ||
            ((x.byteSize != y.byteSize || !membersEqual(x.members, y.members)) &&
             !scalarStorageCompatible(x, y)))
            return fail("Resource layout differs: " + x.name);
    }
    auto ioEqual = [](auto x, auto y) {
        auto semantics = [](const auto& list) {
            std::vector<std::string> result;
            for (const auto& item : list)
                if (item.builtIn)
                    result.push_back(item.semantic);
            std::sort(result.begin(), result.end());
            result.erase(std::unique(result.begin(), result.end()), result.end());
            return result;
        };
        if (semantics(x) != semantics(y))
            return false;
        std::erase_if(x, [](const auto& v) { return v.builtIn; });
        std::erase_if(y, [](const auto& v) { return v.builtIn; });
        auto lt = [](const auto& p, const auto& q) {
            return std::tie(p.location, p.component) < std::tie(q.location, q.component);
        };
        std::sort(x.begin(), x.end(), lt);
        std::sort(y.begin(), y.end(), lt);
        if (x.size() != y.size())
            return false;
        for (std::size_t i = 0; i < x.size(); ++i)
            if (x[i].location != y[i].location || x[i].component != y[i].component ||
                x[i].type != y[i].type || x[i].index != y[i].index || x[i].flat != y[i].flat ||
                x[i].noPerspective != y[i].noPerspective || x[i].centroid != y[i].centroid ||
                x[i].sample != y[i].sample || x[i].patch != y[i].patch)
                return false;
        return true;
    };
    if (!ioEqual(inputs, other.inputs))
        return fail("Stage inputs differ");
    if (!ioEqual(outputs, other.outputs))
        return fail("Stage outputs differ");
    if (reason)
        reason->clear();
    return true;
}
} // namespace CyShaderConverter
#if CYSC_HAS_CROSS
namespace CyShaderConverter::detail {
namespace {
ShaderStage stage(spv::ExecutionModel s) {
    switch (s) {
    case spv::ExecutionModelVertex:
        return ShaderStage::Vertex;
    case spv::ExecutionModelFragment:
        return ShaderStage::Fragment;
    case spv::ExecutionModelGLCompute:
        return ShaderStage::Compute;
    case spv::ExecutionModelGeometry:
        return ShaderStage::Geometry;
    case spv::ExecutionModelTessellationControl:
        return ShaderStage::TessControl;
    case spv::ExecutionModelTessellationEvaluation:
        return ShaderStage::TessEvaluation;
    case spv::ExecutionModelMeshEXT:
        return ShaderStage::Mesh;
    case spv::ExecutionModelTaskEXT:
        return ShaderStage::Task;
    case spv::ExecutionModelRayGenerationKHR:
        return ShaderStage::RayGen;
    case spv::ExecutionModelIntersectionKHR:
        return ShaderStage::Intersection;
    case spv::ExecutionModelAnyHitKHR:
        return ShaderStage::AnyHit;
    case spv::ExecutionModelClosestHitKHR:
        return ShaderStage::ClosestHit;
    case spv::ExecutionModelMissKHR:
        return ShaderStage::Miss;
    case spv::ExecutionModelCallableKHR:
        return ShaderStage::Callable;
    default:
        return ShaderStage::Auto;
    }
}
TypeDescription type(const spirv_cross::SPIRType& t) {
    TypeDescription r;
    r.bitWidth = t.width;
    r.vectorSize = t.vecsize;
    r.columns = t.columns;
    r.arrayDimensions.assign(t.array.begin(), t.array.end());
    using T = spirv_cross::SPIRType;
    switch (t.basetype) {
    case T::Float:
    case T::Half:
    case T::Double:
        r.scalarType = "float";
        break;
    case T::Int:
    case T::Int64:
    case T::Short:
    case T::SByte:
        r.scalarType = "int";
        break;
    case T::UInt:
    case T::UInt64:
    case T::UShort:
    case T::UByte:
        r.scalarType = "uint";
        break;
    case T::Boolean:
        r.scalarType = "bool";
        break;
    case T::Struct:
        r.scalarType = "struct";
        break;
    case T::Image:
        r.scalarType = "image";
        break;
    case T::SampledImage:
        r.scalarType = "sampledImage";
        break;
    case T::Sampler:
        r.scalarType = "sampler";
        break;
    default:
        r.scalarType = "opaque";
        break;
    }
    return r;
}
std::vector<BufferMember> members(spirv_cross::Compiler& c, const spirv_cross::SPIRType& t) {
    std::vector<BufferMember> result;
    result.reserve(t.member_types.size());
    for (std::uint32_t i = 0; i < t.member_types.size(); ++i) {
        const auto& mt = c.get_type(t.member_types[i]);
        BufferMember m;
        m.name = c.get_member_name(t.self, i);
        m.type = type(mt);
        m.offset = c.type_struct_member_offset(t, i);
        m.size = static_cast<std::uint32_t>(c.get_declared_struct_member_size(t, i));
        if (!mt.array.empty())
            m.arrayStride = c.type_struct_member_array_stride(t, i);
        if (mt.columns > 1) {
            m.matrixStride = c.type_struct_member_matrix_stride(t, i);
            m.matrixLayout = c.has_member_decoration(t.self, i, spv::DecorationRowMajor)
                                 ? MatrixLayout::RowMajor
                                 : MatrixLayout::ColumnMajor;
        }
        if (mt.basetype == spirv_cross::SPIRType::Struct) {
            m.members = members(c, mt);
            // Slang inserts a one-field physical wrapper around arrays of matrices.
            // Expose the actual array and its unchanged physical offsets/strides.
            auto name = c.get_name(mt.self);
            if (name.starts_with("_cysc_matrix_") && m.members.size() == 1 && m.members[0].offset == 0 &&
                m.members[0].matrixStride) {
                auto inner = std::move(m.members[0]);
                inner.type.arrayDimensions.insert(inner.type.arrayDimensions.end(),
                                                  m.type.arrayDimensions.begin(),
                                                  m.type.arrayDimensions.end());
                m.type = std::move(inner.type);
                m.matrixStride = inner.matrixStride;
                m.matrixLayout = inner.matrixLayout;
                m.members.clear();
            }
            if (name.starts_with("_Array_") && name.find("matrix") != std::string::npos &&
                m.members.size() == 1 && m.members[0].offset == 0) {
                auto inner = std::move(m.members[0]);
                m.type = std::move(inner.type);
                m.arrayStride = inner.arrayStride;
                m.matrixStride = inner.matrixStride;
                m.matrixLayout = inner.matrixLayout;
                m.members = std::move(inner.members);
            }
        }
        result.push_back(std::move(m));
    }
    return result;
}
} // namespace
bool BuildReflection(const Words& words, ShaderReflection& reflection, std::vector<Diagnostic>& d,
                     const ConvertOptions& o) {
    try {
        spirv_cross::Compiler c(words);
        reflection = {};
        auto entries = c.get_entry_points_and_stages();
        auto selected = std::find_if(entries.begin(), entries.end(),
                                     [&](const auto& e) { return e.name == o.entryPoint; });
        if (selected == entries.end()) {
            if (entries.size() != 1)
                throw std::runtime_error("Ambiguous SPIR-V entry point; specify entryPoint");
            selected = entries.begin();
        }
        c.set_entry_point(selected->name, selected->execution_model);
        const auto resources = c.get_shader_resources(c.get_active_interface_variables());
        {
            const auto& e = *selected;
            EntryPoint ep{e.name, stage(e.execution_model), {1, 1, 1}, {}};
            if (ep.stage == ShaderStage::Compute || ep.stage == ShaderStage::Mesh ||
                ep.stage == ShaderStage::Task)
                for (std::uint32_t i = 0; i < 3; ++i)
                    ep.workgroupSize[i] = c.get_execution_mode_argument(spv::ExecutionModeLocalSize, i);
            c.get_execution_mode_bitset().for_each_bit([&](std::uint32_t value) {
                auto mode = static_cast<spv::ExecutionMode>(value);
                if (mode == spv::ExecutionModeLocalSize || mode == spv::ExecutionModeLocalSizeId)
                    return;
                ExecutionMode reflected;
                reflected.mode = value;
                if (mode == spv::ExecutionModeInvocations || mode == spv::ExecutionModeOutputVertices ||
                    mode == spv::ExecutionModeOutputPrimitivesEXT || mode == spv::ExecutionModeSubgroupSize ||
                    mode == spv::ExecutionModeSubgroupsPerWorkgroup)
                    reflected.operands.push_back(c.get_execution_mode_argument(mode));
                if (mode == spv::ExecutionModeLocalSizeHint)
                    for (std::uint32_t index = 0; index < 3; ++index)
                        reflected.operands.push_back(c.get_execution_mode_argument(mode, index));
                if (mode == spv::ExecutionModeInvocations && reflected.operands[0] == 1)
                    return;
                ep.executionModes.push_back(std::move(reflected));
            });
            reflection.entryPoints.push_back(std::move(ep));
        }
        auto add = [&](const auto& list, ResourceKind kind) {
            for (const auto& r : list) {
                ResourceBinding b;
                b.name = r.name.empty() ? c.get_name(r.id) : r.name;
                b.instanceName = c.get_name(r.id);
                b.kind = kind;
                b.descriptorSet = c.get_decoration(r.id, spv::DecorationDescriptorSet);
                b.binding = c.get_decoration(r.id, spv::DecorationBinding);
                const auto& base = c.get_type(r.base_type_id);
                const auto& rt = c.get_type(r.type_id);
                b.type = type(rt);
                if (rt.basetype == spirv_cross::SPIRType::Image ||
                    rt.basetype == spirv_cross::SPIRType::SampledImage) {
                    b.imageDimension = rt.image.dim == spv::Dim1D       ? "1D"
                                       : rt.image.dim == spv::Dim2D     ? "2D"
                                       : rt.image.dim == spv::Dim3D     ? "3D"
                                       : rt.image.dim == spv::DimCube   ? "Cube"
                                       : rt.image.dim == spv::DimRect   ? "Rect"
                                       : rt.image.dim == spv::DimBuffer ? "Buffer"
                                                                        : "Subpass";
                    b.sampledType = type(c.get_type(rt.image.type));
                    b.imageFormat = static_cast<std::uint32_t>(rt.image.format);
                    b.imageArrayed = rt.image.arrayed;
                    b.imageMultisampled = rt.image.ms;
                    b.imageDepth = rt.image.depth;
                }
                for (auto n : rt.array)
                    b.count *= n;
                b.readOnly = kind != ResourceKind::StorageBuffer && kind != ResourceKind::StorageImage;
                if (c.has_decoration(r.id, spv::DecorationNonWritable))
                    b.readOnly = true;
                if (kind == ResourceKind::StorageBuffer &&
                    c.get_buffer_block_flags(r.id).get(spv::DecorationNonWritable))
                    b.readOnly = true;
                if (kind == ResourceKind::UniformBuffer || kind == ResourceKind::StorageBuffer ||
                    kind == ResourceKind::PushConstant) {
                    b.byteSize = static_cast<std::uint32_t>(c.get_declared_struct_size(base));
                    b.members = members(c, base);
                }
                reflection.resources.push_back(std::move(b));
            }
        };
        add(resources.uniform_buffers, ResourceKind::UniformBuffer);
        add(resources.storage_buffers, ResourceKind::StorageBuffer);
        add(resources.sampled_images, ResourceKind::SampledImage);
        add(resources.separate_images, ResourceKind::SeparateImage);
        add(resources.separate_samplers, ResourceKind::Sampler);
        add(resources.storage_images, ResourceKind::StorageImage);
        add(resources.push_constant_buffers, ResourceKind::PushConstant);
        add(resources.subpass_inputs, ResourceKind::SubpassInput);
        add(resources.acceleration_structures, ResourceKind::AccelerationStructure);
        auto io = [&](const auto& list, auto& out) {
            auto locations = [&](auto&& self, const spirv_cross::SPIRType& t) -> std::uint32_t {
                std::uint32_t count = 0;
                if (t.basetype == spirv_cross::SPIRType::Struct) {
                    for (auto member : t.member_types)
                        count += self(self, c.get_type(member));
                } else
                    count = t.columns * ((t.width == 64 && t.vecsize > 2) ? 2u : 1u);
                for (auto size : t.array)
                    count *= size ? size : 1;
                return count;
            };
            auto flatten = [&](auto&& self, const spirv_cross::SPIRType& t, InterfaceVariable v,
                               unsigned depth) -> void {
                if (depth > 64)
                    throw std::runtime_error("Stage IO nesting exceeds reflection limit");
                if (t.basetype != spirv_cross::SPIRType::Struct) {
                    v.type = type(t);
                    if (!v.builtIn)
                        out.push_back(std::move(v));
                    return;
                }
                auto cursor = v.location;
                for (std::uint32_t index = 0; index < t.member_types.size(); ++index) {
                    if (c.has_member_decoration(t.self, index, spv::DecorationBuiltIn))
                        continue;
                    auto member = v;
                    member.name += '.' + c.get_member_name(t.self, index);
                    auto value = [&](spv::Decoration decoration, std::uint32_t inherited) {
                        return c.has_member_decoration(t.self, index, decoration)
                                   ? c.get_member_decoration(t.self, index, decoration)
                                   : inherited;
                    };
                    member.location = value(spv::DecorationLocation, cursor);
                    member.component = value(spv::DecorationComponent, v.component);
                    member.index = value(spv::DecorationIndex, v.index);
                    member.flat |= c.has_member_decoration(t.self, index, spv::DecorationFlat);
                    member.noPerspective |=
                        c.has_member_decoration(t.self, index, spv::DecorationNoPerspective);
                    member.centroid |= c.has_member_decoration(t.self, index, spv::DecorationCentroid);
                    member.sample |= c.has_member_decoration(t.self, index, spv::DecorationSample);
                    member.patch |= c.has_member_decoration(t.self, index, spv::DecorationPatch);
                    auto mt = c.get_type(t.member_types[index]);
                    const auto slots = locations(locations, mt);
                    mt.array.insert(mt.array.end(), t.array.begin(), t.array.end());
                    self(self, mt, std::move(member), depth + 1);
                    cursor = value(spv::DecorationLocation, cursor) + slots;
                }
            };
            for (const auto& r : list) {
                InterfaceVariable v;
                v.name = r.name;
                v.location = c.get_decoration(r.id, spv::DecorationLocation);
                v.component = c.get_decoration(r.id, spv::DecorationComponent);
                v.type = type(c.get_type(r.type_id));
                v.index = c.get_decoration(r.id, spv::DecorationIndex);
                v.flat = c.has_decoration(r.id, spv::DecorationFlat);
                v.noPerspective = c.has_decoration(r.id, spv::DecorationNoPerspective);
                v.centroid = c.has_decoration(r.id, spv::DecorationCentroid);
                v.sample = c.has_decoration(r.id, spv::DecorationSample);
                v.patch = c.has_decoration(r.id, spv::DecorationPatch);
                v.builtIn = c.has_decoration(r.id, spv::DecorationBuiltIn);
                if (v.builtIn)
                    v.semantic = std::to_string(c.get_decoration(r.id, spv::DecorationBuiltIn));
                flatten(flatten, c.get_type(r.type_id), std::move(v), 0);
            }
        };
        io(resources.stage_inputs, reflection.inputs);
        io(resources.stage_outputs, reflection.outputs);
        c.update_active_builtins();
        auto builtins = [&](const auto& list, auto& out, spv::StorageClass storage) {
            for (const auto& r : list) {
                if (!c.has_active_builtin(r.builtin, storage))
                    continue;
                InterfaceVariable v;
                v.name = r.resource.name;
                v.builtIn = true;
                v.type = type(c.get_type(r.value_type_id));
                switch (r.builtin) {
                case spv::BuiltInPosition:
                case spv::BuiltInFragCoord:
                    v.semantic = "SV_Position";
                    break;
                case spv::BuiltInVertexId:
                case spv::BuiltInVertexIndex:
                    v.semantic = "SV_VertexID";
                    break;
                case spv::BuiltInInstanceId:
                case spv::BuiltInInstanceIndex:
                    v.semantic = "SV_InstanceID";
                    break;
                case spv::BuiltInGlobalInvocationId:
                    v.semantic = "SV_DispatchThreadID";
                    break;
                case spv::BuiltInLocalInvocationId:
                    v.semantic = "SV_GroupThreadID";
                    break;
                case spv::BuiltInWorkgroupId:
                    v.semantic = "SV_GroupID";
                    break;
                case spv::BuiltInLocalInvocationIndex:
                    v.semantic = "SV_GroupIndex";
                    break;
                case spv::BuiltInFrontFacing:
                    v.semantic = "SV_IsFrontFace";
                    break;
                case spv::BuiltInFragDepth:
                    v.semantic = "SV_Depth";
                    break;
                default:
                    v.semantic = "SPIRV_BuiltIn_" + std::to_string(r.builtin);
                    break;
                }
                out.push_back(std::move(v));
            }
        };
        builtins(resources.builtin_inputs, reflection.inputs, spv::StorageClassInput);
        builtins(resources.builtin_outputs, reflection.outputs, spv::StorageClassOutput);
        return true;
    } catch (const std::exception& e) {
        Error(d, e.what(), "reflection", o);
        return false;
    }
}
} // namespace CyShaderConverter::detail
#else
namespace CyShaderConverter::detail {
bool BuildReflection(const Words&, ShaderReflection&, std::vector<Diagnostic>& d, const ConvertOptions& o) {
    Error(d, "SPIRV-Cross is required for reflection", "reflection", o);
    return false;
}
} // namespace CyShaderConverter::detail
#endif
