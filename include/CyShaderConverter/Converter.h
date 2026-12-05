#pragma once
#include "Export.h"
#include "IncludeResolver.h"
#include "Reflection.h"
#include "Types.h"
#include <memory>
#include <span>
#include <string_view>

namespace CyShaderConverter {
struct ConvertResult {
    bool success = false;
    std::string targetSource;
    std::vector<std::uint32_t> spirv;
    std::string spirvDisassembly;
    ShaderReflection reflection;
    std::vector<Diagnostic> diagnostics;
    ConvertStats stats;
};
class ShaderConverter {
  public:
    CYSHADERCONVERTER_API explicit ShaderConverter(const ConverterConfig& config = {});
    CYSHADERCONVERTER_API ~ShaderConverter();
    ShaderConverter(const ShaderConverter&) = delete;
    ShaderConverter& operator=(const ShaderConverter&) = delete;
    CYSHADERCONVERTER_API ShaderConverter(ShaderConverter&&) noexcept;
    CYSHADERCONVERTER_API ShaderConverter& operator=(ShaderConverter&&) noexcept;
    CYSHADERCONVERTER_API ConvertResult Convert(std::string_view source,
                                                const ConvertOptions& options = {}) const;
    CYSHADERCONVERTER_API std::vector<ConvertResult> ConvertBatch(std::span<const BatchItem> items,
                                                                  std::uint32_t maxThreads = 0) const;
    CYSHADERCONVERTER_API ConvertResult Reflect(std::string_view source,
                                                const ConvertOptions& options = {}) const;
    CYSHADERCONVERTER_API static ShaderLanguage DetectLanguage(std::string_view source,
                                                               std::string_view filename = {});
    // Language implied by a file extension (case-insensitive), or Auto for an unknown extension.
    CYSHADERCONVERTER_API static ShaderLanguage LanguageFromExtension(std::string_view filename);
    CYSHADERCONVERTER_API static BackendAvailability Backends() noexcept;
    CYSHADERCONVERTER_API void ClearCache();
    CYSHADERCONVERTER_API CacheStats GetCacheStats() const;

  private:
    struct Impl;
    std::unique_ptr<Impl> impl_;
};
} // namespace CyShaderConverter
