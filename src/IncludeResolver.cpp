#include <CyShaderConverter/IncludeResolver.h>
#include <filesystem>
#include <fstream>
#include <iterator>
#include <mutex>
#include <shared_mutex>
#include <unordered_map>

namespace CyShaderConverter {
namespace {
std::string normalize(std::string_view p) {
    return std::filesystem::path(p).lexically_normal().generic_string();
}
} // namespace
struct MemoryIncludeResolver::Impl {
    mutable std::shared_mutex mutex;
    std::unordered_map<std::string, std::string> files;
};
MemoryIncludeResolver::MemoryIncludeResolver() : impl_(std::make_unique<Impl>()) {}
MemoryIncludeResolver::~MemoryIncludeResolver() = default;
void MemoryIncludeResolver::Add(std::string n, std::string c) {
    std::unique_lock lock(impl_->mutex);
    impl_->files[normalize(n)] = std::move(c);
}
void MemoryIncludeResolver::Remove(std::string_view n) {
    std::unique_lock lock(impl_->mutex);
    impl_->files.erase(normalize(n));
}
std::optional<IncludeResult> MemoryIncludeResolver::Resolve(std::string_view n, std::string_view parent,
                                                            bool system) const {
    std::shared_lock lock(impl_->mutex);
    if (!system) {
        auto relative = normalize((std::filesystem::path(parent).parent_path() / n).generic_string());
        if (auto i = impl_->files.find(relative); i != impl_->files.end())
            return IncludeResult{i->first, i->second};
    }
    if (auto i = impl_->files.find(normalize(n)); i != impl_->files.end())
        return IncludeResult{i->first, i->second};
    return {};
}
struct FileSystemIncludeResolver::Impl {
    std::vector<std::string> paths;
};
FileSystemIncludeResolver::FileSystemIncludeResolver(std::vector<std::string> p)
    : impl_(std::make_unique<Impl>(Impl{std::move(p)})) {}
FileSystemIncludeResolver::~FileSystemIncludeResolver() = default;
std::optional<IncludeResult> FileSystemIncludeResolver::Resolve(std::string_view n, std::string_view parent,
                                                                bool system) const {
    std::vector<std::filesystem::path> candidates;
    if (!system)
        candidates.push_back(std::filesystem::path(parent).parent_path() / n);
    for (const auto& p : impl_->paths)
        candidates.push_back(std::filesystem::path(p) / n);
    for (const auto& p : candidates) {
        std::ifstream in(p, std::ios::binary);
        if (in)
            return IncludeResult{std::filesystem::weakly_canonical(p).generic_string(),
                                 std::string(std::istreambuf_iterator<char>(in), {})};
    }
    return {};
}
} // namespace CyShaderConverter
