#pragma once
#include <CyShaderConverter/Converter.h>
#include <memory>
#include <string_view>
#include <unordered_map>

namespace CyShaderConverter::detail {
using Words = std::vector<std::uint32_t>;
struct IncludeRequest {
    std::string requested, parent;
    bool system = false;
    std::uint32_t depth = 1;
    bool operator==(const IncludeRequest&) const = default;
};
class IncludeContext {
  public:
    IncludeContext(std::string_view, const ConvertOptions&, const ConverterConfig&,
                   std::span<const IncludeRequest>);
    ~IncludeContext();
    std::optional<IncludeResult> Resolve(std::string_view requested, std::string_view parent, bool system,
                                         std::uint32_t depth);
    std::optional<IncludeResult> LoadPath(std::string_view);
    std::string Combine(std::string_view from, std::string_view relative, bool directory);
    void AliasRoot(std::string path);
    std::string Fingerprint() const;
    std::vector<IncludeRequest> Dependencies() const;
    bool HasDirectives() const;
    void ValidateManifest();
    void Failure(std::string);
    std::string Failure() const;

  private:
    struct Impl;
    std::unique_ptr<Impl> impl_;
};
struct SourceBundle {
    std::shared_ptr<IncludeContext> includes;
    std::string fingerprint;
    std::uint64_t sessionSalt = 0;
};
SourceBundle SnapshotIncludes(std::string_view source, const ConvertOptions&, const ConverterConfig&,
                              std::span<const IncludeRequest> = {}, bool known = false);
std::string CanonicalKey(std::string_view, const ConvertOptions&, const SourceBundle&);
std::uint64_t XXH64(std::string_view, std::uint64_t seed = 0) noexcept;
void ParseDiagnostics(std::string_view, std::string_view tag, const ConvertOptions&,
                      std::vector<Diagnostic>&);
void Error(std::vector<Diagnostic>&, std::string, std::string_view tag, const ConvertOptions&);
bool HasErrors(const std::vector<Diagnostic>&);
ShaderStage ResolveStage(std::string_view, const ConvertOptions&);
std::string LowerExtension(std::string_view filename);
void ValidateDefines(const ConvertOptions&);
std::string_view StageName(ShaderStage);
bool CompileGlslang(std::string_view, const ConvertOptions&, const SourceBundle&, Words&,
                    std::vector<Diagnostic>&, bool validateOpenGl = false, bool relaxedVulkan = false);
bool CompileSlang(std::string_view, const ConvertOptions&, const SourceBundle&, std::uint64_t instance,
                  Words&, std::vector<Diagnostic>&);
bool EmitSlangTarget(std::string_view, const ConvertOptions&, const SourceBundle&, std::uint64_t instance,
                     ShaderLanguage, std::string&, std::vector<Diagnostic>&);
bool CrossCompile(const Words&, const ConvertOptions&, ShaderLanguage, std::string&,
                  std::vector<Diagnostic>&);
bool ProcessSpirv(Words&, const ConvertOptions&, std::string*, std::vector<Diagnostic>&);
std::string StripCombinedSamplerAttributes(std::string_view);
bool RestoreCombinedSamplers(Words&, std::string_view, const ConvertOptions&, std::vector<Diagnostic>&);
bool ApplySamplerPolicy(Words&, const ConvertOptions&, std::vector<Diagnostic>&);
bool ExpandCombinedPairs(Words&, std::vector<std::pair<std::uint32_t, std::uint32_t>>&, std::string&);
bool BuildReflection(const Words&, ShaderReflection&, std::vector<Diagnostic>&, const ConvertOptions&);
std::string ModernizeHlsl(std::string_view, const ConvertOptions&, const ShaderReflection* = nullptr);
std::string RepairStrictCasts(std::string_view, const std::vector<Diagnostic>&, std::string_view sourceName);
std::string SynthesizeSlang(std::string_view, const ConvertOptions&, const ShaderReflection&);
std::string RebindNativeHlsl(std::string_view, const ShaderReflection&);
std::string WrapMatrixArrays(std::string_view);
std::string LiftGlsl(std::string_view, const ConvertOptions&);
class HashCache {
  public:
    explicit HashCache(const ConverterConfig&);
    ~HashCache();
    bool Get(const std::string&, ConvertResult&);
    void Put(const std::string&, const ConvertResult&);
    bool GetDependencies(const std::string&, std::vector<IncludeRequest>&);
    void PutDependencies(const std::string&, const std::vector<IncludeRequest>&);
    void Clear();
    CacheStats Stats() const;

  private:
    struct Impl;
    std::unique_ptr<Impl> impl_;
};
} // namespace CyShaderConverter::detail
