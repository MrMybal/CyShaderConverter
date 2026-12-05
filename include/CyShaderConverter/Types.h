#pragma once
#include <cstddef>
#include <cstdint>
#include <string>
#include <vector>

namespace CyShaderConverter {
class IIncludeResolver;
enum class ShaderLanguage : std::uint8_t { Auto, Slang, Glsl, Hlsl, Spirv };
enum class ShaderStage : std::uint8_t {
    Auto,
    Vertex,
    Fragment,
    Compute,
    Geometry,
    TessControl,
    TessEvaluation,
    Mesh,
    Task,
    RayGen,
    Intersection,
    AnyHit,
    ClosestHit,
    Miss,
    Callable
};
enum class GlslFlavor : std::uint8_t { Vulkan460, Vulkan450, OpenGL460, OpenGL450, OpenGL330 };
enum class HlslShaderModel : std::uint8_t { SM5_0, SM6_0, SM6_2, SM6_6 };
enum class SlangEmissionMode : std::uint8_t { Idiomatic, PreserveSource, CompatHlsl };
enum class OptLevel : std::uint8_t { None, Size, Performance };
enum class MatrixLayout : std::uint8_t { Auto, RowMajor, ColumnMajor };
enum class SamplerPolicy : std::uint8_t { Auto, Combined, Separate };
enum class VulkanVersion : std::uint8_t { V1_2, V1_3, V1_4 };
enum class DiagnosticSeverity : std::uint8_t { Note, Warning, Error };
enum class EmissionBackend : std::uint8_t { None, Slang, SpirvCross, SourceModernizer };
struct MacroDefine {
    std::string name;
    std::string value = "1";
};
struct ConvertOptions {
    ShaderLanguage sourceLanguage = ShaderLanguage::Auto;
    ShaderLanguage targetLanguage = ShaderLanguage::Slang;
    ShaderStage stage = ShaderStage::Auto;
    std::string entryPoint = "main";
    std::string sourceName = "shader";
    GlslFlavor glslTarget = GlslFlavor::Vulkan460;
    HlslShaderModel hlslTarget = HlslShaderModel::SM6_0;
    SlangEmissionMode slangMode = SlangEmissionMode::Idiomatic;
    OptLevel optimization = OptLevel::None;
    MatrixLayout matrixLayout = MatrixLayout::Auto;
    SamplerPolicy samplerPolicy = SamplerPolicy::Auto;
    VulkanVersion vulkanVersion = VulkanVersion::V1_2;
    bool verifyOutput = true;
    bool emitReflection = true;
    bool emitSpirv = false;
    bool emitSpirvDisassembly = false;
    bool invertY = false;
    bool halfZ = false;
    bool autoMapOpenGLUniforms = true;
    bool preserveDebugNames = true;
    std::vector<MacroDefine> defines;
    std::vector<std::string> includePaths;
    // Must outlive Convert/ConvertBatch. Concurrent calls may invoke Resolve concurrently.
    IIncludeResolver* includeResolver = nullptr;
};
struct Diagnostic {
    DiagnosticSeverity severity = DiagnosticSeverity::Error;
    std::string message;
    std::string file;
    std::uint32_t line = 0;
    std::uint32_t column = 0;
    std::string stageTag;
};
struct ConvertStats {
    double durationMicroseconds = 0;
    bool cacheHit = false;
    bool diskCacheHit = false;
    EmissionBackend emissionBackend = EmissionBackend::None;
    std::size_t spirvBytes = 0;
};
struct ConverterConfig {
    std::size_t memoryCacheEntries = 1024;
    std::size_t memoryCacheBytes = 64 * 1024 * 1024;
    std::string diskCachePath;
    // Approximate size cap of the disk cache directory; the oldest entries are removed first. 0 = unlimited.
    std::size_t diskCacheBytes = 512 * 1024 * 1024;
    std::size_t maxSourceBytes = 16 * 1024 * 1024;
    std::uint32_t maxIncludeDepth = 64;
    // When true, the built-in file system resolver only serves files located under the include
    // paths or the directory of ConvertOptions::sourceName. Custom resolvers are not affected.
    bool confineIncludes = false;
};
struct CacheStats {
    std::uint64_t hits = 0, misses = 0, entries = 0, bytes = 0;
};
struct BackendAvailability {
    bool slang = false, glslang = false, spirvCross = false, spirvTools = false;
};
struct BatchItem {
    std::string source;
    ConvertOptions options;
};
} // namespace CyShaderConverter
