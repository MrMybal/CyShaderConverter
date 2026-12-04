#pragma once
#include "Export.h"
#include <memory>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

namespace CyShaderConverter {
struct IncludeResult {
    std::string canonicalName;
    std::string contents;
};
class CYSHADERCONVERTER_API IIncludeResolver {
  public:
    virtual ~IIncludeResolver() = default;
    virtual std::optional<IncludeResult> Resolve(std::string_view requested, std::string_view includingFile,
                                                 bool systemInclude) const = 0;
};
class MemoryIncludeResolver final : public IIncludeResolver {
  public:
    CYSHADERCONVERTER_API MemoryIncludeResolver();
    CYSHADERCONVERTER_API ~MemoryIncludeResolver() override;
    MemoryIncludeResolver(const MemoryIncludeResolver&) = delete;
    MemoryIncludeResolver& operator=(const MemoryIncludeResolver&) = delete;
    CYSHADERCONVERTER_API void Add(std::string name, std::string contents);
    CYSHADERCONVERTER_API void Remove(std::string_view name);
    CYSHADERCONVERTER_API std::optional<IncludeResult> Resolve(std::string_view, std::string_view,
                                                               bool) const override;

  private:
    struct Impl;
    std::unique_ptr<Impl> impl_;
};
class FileSystemIncludeResolver final : public IIncludeResolver {
  public:
    CYSHADERCONVERTER_API explicit FileSystemIncludeResolver(std::vector<std::string> searchPaths = {});
    CYSHADERCONVERTER_API ~FileSystemIncludeResolver() override;
    CYSHADERCONVERTER_API std::optional<IncludeResult> Resolve(std::string_view, std::string_view,
                                                               bool) const override;

  private:
    struct Impl;
    std::unique_ptr<Impl> impl_;
};
} // namespace CyShaderConverter
