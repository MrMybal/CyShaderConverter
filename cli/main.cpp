#include <CyShaderConverter/Converter.h>
#include <CyShaderConverter/Version.h>
#include <cctype>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <iterator>
#include <stdexcept>
#include <unordered_map>

using namespace CyShaderConverter;
namespace {
ShaderLanguage language(const std::string& n) {
    if (n == "glsl")
        return ShaderLanguage::Glsl;
    if (n == "hlsl")
        return ShaderLanguage::Hlsl;
    if (n == "slang")
        return ShaderLanguage::Slang;
    if (n == "spirv" || n == "spv")
        return ShaderLanguage::Spirv;
    if (n == "auto")
        return ShaderLanguage::Auto;
    throw std::runtime_error("Unknown language: " + n);
}
ShaderStage stage(const std::string& n) {
    static const std::unordered_map<std::string, ShaderStage> stages = {
        {"vertex", ShaderStage::Vertex},
        {"vert", ShaderStage::Vertex},
        {"vs", ShaderStage::Vertex},
        {"fragment", ShaderStage::Fragment},
        {"frag", ShaderStage::Fragment},
        {"pixel", ShaderStage::Fragment},
        {"ps", ShaderStage::Fragment},
        {"compute", ShaderStage::Compute},
        {"comp", ShaderStage::Compute},
        {"cs", ShaderStage::Compute},
        {"geometry", ShaderStage::Geometry},
        {"geom", ShaderStage::Geometry},
        {"gs", ShaderStage::Geometry},
        {"hull", ShaderStage::TessControl},
        {"tesc", ShaderStage::TessControl},
        {"hs", ShaderStage::TessControl},
        {"domain", ShaderStage::TessEvaluation},
        {"tese", ShaderStage::TessEvaluation},
        {"ds", ShaderStage::TessEvaluation},
        {"mesh", ShaderStage::Mesh},
        {"ms", ShaderStage::Mesh},
        {"task", ShaderStage::Task},
        {"amplification", ShaderStage::Task},
        {"as", ShaderStage::Task},
        {"raygen", ShaderStage::RayGen},
        {"raygeneration", ShaderStage::RayGen},
        {"rgen", ShaderStage::RayGen},
        {"intersection", ShaderStage::Intersection},
        {"rint", ShaderStage::Intersection},
        {"anyhit", ShaderStage::AnyHit},
        {"rahit", ShaderStage::AnyHit},
        {"closesthit", ShaderStage::ClosestHit},
        {"rchit", ShaderStage::ClosestHit},
        {"miss", ShaderStage::Miss},
        {"rmiss", ShaderStage::Miss},
        {"callable", ShaderStage::Callable},
        {"rcall", ShaderStage::Callable},
        {"auto", ShaderStage::Auto}};
    auto i = stages.find(n);
    if (i == stages.end())
        throw std::runtime_error("Unknown stage: " + n);
    return i->second;
}
std::uint64_t number(const std::string& option, const std::string& text) {
    if (text.empty() || text.find_first_not_of("0123456789") != std::string::npos)
        throw std::runtime_error("Invalid value for " + option + ": " + text);
    return std::stoull(text);
}
std::string read(const std::filesystem::path& p) {
    std::ifstream f(p, std::ios::binary);
    if (!f)
        throw std::runtime_error("Cannot read " + p.string());
    return {std::istreambuf_iterator<char>(f), {}};
}
void write(const std::filesystem::path& p, std::string_view s) {
    if (!p.parent_path().empty())
        std::filesystem::create_directories(p.parent_path());
    std::ofstream f(p, std::ios::binary);
    f.write(s.data(), static_cast<std::streamsize>(s.size()));
    if (!f)
        throw std::runtime_error("Cannot write " + p.string());
}
} // namespace
int main(int argc, char** argv) {
    try {
        ConvertOptions o;
        ConverterConfig config;
        std::filesystem::path input, output, reflection, disasm;
        std::uint32_t jobs = 0;
        for (int i = 1; i < argc; ++i) {
            std::string a = argv[i];
            auto value = [&]() {
                if (i + 1 == argc)
                    throw std::runtime_error("Missing value for " + a);
                return std::string(argv[++i]);
            };
            if (a == "--help" || a == "-h") {
                std::cout
                    << "cyshaderconv [input file|directory] --from auto|glsl|hlsl|slang|spirv --to "
                       "glsl|hlsl|slang|spirv\n"
                       "  -o PATH --entry NAME\n"
                       "  --stage auto|vertex|fragment|pixel|compute|geometry|hull|domain|mesh|task|\n"
                       "          raygen|intersection|anyhit|closesthit|miss|callable\n"
                       "          (also vert/frag/comp/geom/tesc/tese/rgen/rint/rahit/rchit/rmiss/rcall,\n"
                       "           vs/ps/cs/gs/hs/ds/ms/as)\n"
                       "  --glsl vulkan460|vulkan450|opengl460|opengl450|opengl330\n"
                       "  --hlsl sm5.0|sm6.0|sm6.2|sm6.6 --vulkan 1.2|1.3|1.4\n"
                       "  --slang-mode idiomatic|preserve|compat --opt none|size|performance\n"
                       "  --matrix auto|row|column --samplers auto|combined|separate\n"
                       "  -I PATH -D NAME[=VALUE] --confine-includes\n"
                       "  --verify --no-verify --invert-y --half-z\n"
                       "  --reflect-json PATH --disasm PATH --cache PATH --cache-limit MIB --jobs N "
                       "--version\n"
                       "  Offline manual: Documentation/Documentation.html (source tree),\n"
                       "    share/CyShaderConverter/Documentation/Documentation.html (installed).\n";
                return 0;
            }
            if (a == "--version") {
                auto b = ShaderConverter::Backends();
                std::cout << CYSHADERCONVERTER_VERSION_STRING << " slang=" << b.slang
                          << " glslang=" << b.glslang << " cross=" << b.spirvCross
                          << " tools=" << b.spirvTools << '\n';
                return 0;
            }
            if (a == "--from")
                o.sourceLanguage = language(value());
            else if (a == "--to")
                o.targetLanguage = language(value());
            else if (a == "--stage")
                o.stage = stage(value());
            else if (a == "--entry")
                o.entryPoint = value();
            else if (a == "-o" || a == "--output")
                output = value();
            else if (a == "--reflect-json")
                reflection = value();
            else if (a == "--disasm") {
                disasm = value();
                o.emitSpirvDisassembly = true;
            } else if (a == "--cache")
                config.diskCachePath = value();
            else if (a == "--cache-limit")
                config.diskCacheBytes = static_cast<std::size_t>(number(a, value()) * 1024 * 1024);
            else if (a == "--confine-includes")
                config.confineIncludes = true;
            else if (a == "--jobs") {
                auto n = number(a, value());
                if (n > 1024)
                    throw std::runtime_error("--jobs must be at most 1024");
                jobs = static_cast<std::uint32_t>(n);
            } else if (a == "--verify")
                o.verifyOutput = true;
            else if (a == "--no-verify")
                o.verifyOutput = false;
            else if (a == "--invert-y")
                o.invertY = true;
            else if (a == "--half-z")
                o.halfZ = true;
            else if (a == "-I")
                o.includePaths.push_back(value());
            else if (a == "-D") {
                auto v = value();
                auto eq = v.find('=');
                o.defines.push_back({v.substr(0, eq), eq == v.npos ? "1" : v.substr(eq + 1)});
            } else if (a == "--glsl") {
                auto v = value();
                if (v == "vulkan460")
                    o.glslTarget = GlslFlavor::Vulkan460;
                else if (v == "vulkan450")
                    o.glslTarget = GlslFlavor::Vulkan450;
                else if (v == "opengl460")
                    o.glslTarget = GlslFlavor::OpenGL460;
                else if (v == "opengl450")
                    o.glslTarget = GlslFlavor::OpenGL450;
                else if (v == "opengl330")
                    o.glslTarget = GlslFlavor::OpenGL330;
                else
                    throw std::runtime_error("Invalid GLSL flavor");
            } else if (a == "--hlsl") {
                auto v = value();
                if (v == "sm5.0")
                    o.hlslTarget = HlslShaderModel::SM5_0;
                else if (v == "sm6.0")
                    o.hlslTarget = HlslShaderModel::SM6_0;
                else if (v == "sm6.2")
                    o.hlslTarget = HlslShaderModel::SM6_2;
                else if (v == "sm6.6")
                    o.hlslTarget = HlslShaderModel::SM6_6;
                else
                    throw std::runtime_error("Invalid HLSL shader model");
            } else if (a == "--vulkan") {
                auto v = value();
                if (v == "1.2")
                    o.vulkanVersion = VulkanVersion::V1_2;
                else if (v == "1.3")
                    o.vulkanVersion = VulkanVersion::V1_3;
                else if (v == "1.4")
                    o.vulkanVersion = VulkanVersion::V1_4;
                else
                    throw std::runtime_error("Invalid Vulkan version");
            } else if (a == "--slang-mode") {
                auto v = value();
                if (v == "idiomatic")
                    o.slangMode = SlangEmissionMode::Idiomatic;
                else if (v == "preserve")
                    o.slangMode = SlangEmissionMode::PreserveSource;
                else if (v == "compat")
                    o.slangMode = SlangEmissionMode::CompatHlsl;
                else
                    throw std::runtime_error("Invalid Slang mode");
            } else if (a == "--opt") {
                auto v = value();
                if (v == "none")
                    o.optimization = OptLevel::None;
                else if (v == "size")
                    o.optimization = OptLevel::Size;
                else if (v == "performance")
                    o.optimization = OptLevel::Performance;
                else
                    throw std::runtime_error("Invalid optimization");
            } else if (a == "--matrix") {
                auto v = value();
                if (v == "auto")
                    o.matrixLayout = MatrixLayout::Auto;
                else if (v == "row")
                    o.matrixLayout = MatrixLayout::RowMajor;
                else if (v == "column")
                    o.matrixLayout = MatrixLayout::ColumnMajor;
                else
                    throw std::runtime_error("Invalid matrix layout");
            } else if (a == "--samplers") {
                auto v = value();
                if (v == "auto")
                    o.samplerPolicy = SamplerPolicy::Auto;
                else if (v == "combined")
                    o.samplerPolicy = SamplerPolicy::Combined;
                else if (v == "separate")
                    o.samplerPolicy = SamplerPolicy::Separate;
                else
                    throw std::runtime_error("Invalid sampler policy");
            } else if (!a.starts_with('-') && input.empty())
                input = a;
            else
                throw std::runtime_error("Unknown argument: " + a);
        }
        if (input.empty())
            throw std::runtime_error("Input required; use --help");
        ShaderConverter converter(config);
        std::vector<std::filesystem::path> paths;
        bool batch = std::filesystem::is_directory(input);
        if (batch) {
            if (output.empty())
                throw std::runtime_error("Directory conversion requires -o directory");
            for (const auto& e : std::filesystem::recursive_directory_iterator(input))
                if (e.is_regular_file() && ShaderConverter::LanguageFromExtension(
                                               e.path().generic_string()) != ShaderLanguage::Auto) {
                    // Headers are consumed through includes, never converted on their own.
                    auto ext = e.path().extension().string();
                    for (auto& c : ext)
                        c = static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
                    if (ext != ".hlsli" && ext != ".fxh")
                        paths.push_back(e.path());
                }
        } else
            paths.push_back(input);
        std::vector<BatchItem> items;
        for (const auto& p : paths) {
            auto options = o;
            options.sourceName = p.generic_string();
            items.push_back({read(p), std::move(options)});
        }
        auto results = converter.ConvertBatch(items, jobs);
        bool success = true;
        for (std::size_t i = 0; i < results.size(); ++i) {
            auto& r = results[i];
            for (const auto& d : r.diagnostics)
                std::cerr << d.file << '(' << d.line << ',' << d.column << "): "
                          << (d.severity == DiagnosticSeverity::Error     ? "error"
                              : d.severity == DiagnosticSeverity::Warning ? "warning"
                                                                          : "note")
                          << " [" << d.stageTag << "] " << d.message << '\n';
            if (!r.success) {
                success = false;
                continue;
            }
            auto destination = output;
            if (batch) {
                destination /= std::filesystem::relative(paths[i], input);
                destination += o.targetLanguage == ShaderLanguage::Spirv   ? ".spv"
                               : o.targetLanguage == ShaderLanguage::Slang ? ".slang"
                               : o.targetLanguage == ShaderLanguage::Hlsl  ? ".hlsl"
                                                                           : ".glsl";
            }
            std::string_view data =
                o.targetLanguage == ShaderLanguage::Spirv
                    ? std::string_view(reinterpret_cast<const char*>(r.spirv.data()), r.spirv.size() * 4)
                    : std::string_view(r.targetSource);
            if (destination.empty()) {
                if (o.targetLanguage == ShaderLanguage::Spirv)
                    throw std::runtime_error("SPIR-V output requires -o file");
                std::cout << data;
            } else
                write(destination, data);
            if (!reflection.empty())
                write(batch ? std::filesystem::path(destination.string() + ".json") : reflection,
                      r.reflection.ToJson());
            if (!disasm.empty())
                write(batch ? std::filesystem::path(destination.string() + ".spvasm") : disasm,
                      r.spirvDisassembly);
        }
        return success ? 0 : 1;
    } catch (const std::exception& e) {
        std::cerr << "cyshaderconv: " << e.what() << '\n';
        return 2;
    }
}
