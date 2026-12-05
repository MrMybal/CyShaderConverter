#include "Internal.h"
#include "SlangSynthesizer/Lexer.h"
#include <algorithm>
#include <atomic>
#include <filesystem>
#include <set>
#include <stdexcept>

namespace CyShaderConverter::detail {
namespace {
std::string normalize(std::string_view path) {
    return std::filesystem::path(path).lexically_normal().generic_string();
}
std::filesystem::path canonicalDirectory(const std::filesystem::path& path) {
    std::error_code ec;
    auto absolute = std::filesystem::absolute(path.empty() ? std::filesystem::path(".") : path, ec);
    if (ec)
        return {};
    auto canonical = std::filesystem::weakly_canonical(absolute, ec);
    return ec ? absolute.lexically_normal() : canonical;
}
bool within(const std::filesystem::path& file, const std::filesystem::path& root) {
    if (root.empty())
        return false;
    auto relative = file.lexically_relative(root);
    return !relative.empty() && !relative.is_absolute() && *relative.begin() != "..";
}
std::string requestKey(std::string_view name, std::string_view parent, bool system) {
    return std::to_string(parent.size()) + ":" + std::string(parent) + (system ? "<" : "\"") +
           std::string(name);
}
} // namespace
struct IncludeContext::Impl {
    ConvertOptions options;
    ConverterConfig config;
    FileSystemIncludeResolver fs;
    struct Value {
        IncludeRequest request;
        std::optional<IncludeResult> result;
        bool denied = false;
    };
    std::vector<std::filesystem::path> allowedRoots;
    std::unordered_map<std::string, Value> values;
    std::unordered_map<std::string, IncludeRequest> hints;
    std::unordered_map<std::string, std::uint32_t> depths;
    std::set<std::string> roots, charged, observed;
    std::size_t bytes;
    bool directives = false;
    std::string failure;
    Impl(std::string_view source, const ConvertOptions& o, const ConverterConfig& c)
        : options(o), config(c), fs(o.includePaths), bytes(source.size()) {
        if (c.confineIncludes && !o.includeResolver) {
            for (const auto& path : o.includePaths)
                allowedRoots.push_back(canonicalDirectory(path));
            allowedRoots.push_back(canonicalDirectory(std::filesystem::path(o.sourceName).parent_path()));
        }
        roots.insert(normalize(o.sourceName));
        depths[normalize(o.sourceName)] = 0;
        auto tokens = Tokens(source);
        for (std::size_t i = 0; i < tokens.size(); ++i)
            if (tokens[i].Text(source) == "import" ||
                (tokens[i].Text(source) == "#" && i + 1 < tokens.size() &&
                 tokens[i + 1].Text(source) == "include"))
                directives = true;
    }
    Value& lookup(const IncludeRequest& request) {
        auto key = requestKey(request.requested, request.parent, request.system);
        if (auto found = values.find(key); found != values.end())
            return found->second;
        auto file = options.includeResolver
                        ? options.includeResolver->Resolve(request.requested, request.parent, request.system)
                        : fs.Resolve(request.requested, request.parent, request.system);
        bool denied = false;
        if (file && !options.includeResolver && config.confineIncludes) {
            const std::filesystem::path resolved(file->canonicalName);
            denied = std::none_of(allowedRoots.begin(), allowedRoots.end(),
                                  [&](const auto& root) { return within(resolved, root); });
            if (denied)
                file.reset();
        }
        if (file)
            file->canonicalName = normalize(file->canonicalName);
        return values.emplace(std::move(key), Value{request, std::move(file), denied}).first->second;
    }
};
IncludeContext::IncludeContext(std::string_view source, const ConvertOptions& o, const ConverterConfig& c,
                               std::span<const IncludeRequest> manifest)
    : impl_(std::make_unique<Impl>(source, o, c)) {
    // Preload only the previous compiler-observed dependencies, including failed search probes.
    // Quotas apply when the compiler actually consumes a file, not to obsolete/inactive branches.
    for (const auto& item : manifest)
        impl_->lookup(item);
}
IncludeContext::~IncludeContext() = default;
std::optional<IncludeResult> IncludeContext::Resolve(std::string_view name, std::string_view parent,
                                                     bool system, std::uint32_t depth) {
    if (!impl_->failure.empty())
        throw std::runtime_error(impl_->failure);
    auto realParent = normalize(parent);
    if (impl_->roots.contains(realParent))
        realParent = normalize(impl_->options.sourceName);
    IncludeRequest request{std::string(name), realParent, system, depth};
    auto& value = impl_->lookup(request);
    impl_->observed.insert(requestKey(name, realParent, system));
    if (value.denied) {
        impl_->failure = "Include outside the confined include directories: " + std::string(name);
        throw std::runtime_error(impl_->failure);
    }
    if (!value.result)
        return {};
    if (depth > impl_->config.maxIncludeDepth) {
        impl_->failure = "maxIncludeDepth exceeded at " + value.result->canonicalName;
        throw std::runtime_error(impl_->failure);
    }
    const auto& file = *value.result;
    if (!impl_->charged.contains(file.canonicalName)) {
        if (file.contents.size() >
            impl_->config.maxSourceBytes - std::min(impl_->bytes, impl_->config.maxSourceBytes)) {
            impl_->failure = "maxSourceBytes exceeded at " + file.canonicalName;
            throw std::runtime_error(impl_->failure);
        }
        impl_->charged.insert(file.canonicalName);
        impl_->bytes += file.contents.size();
    }
    impl_->depths[file.canonicalName] = depth;
    impl_->hints[file.canonicalName] = request;
    return file;
}
std::string IncludeContext::Combine(std::string_view from, std::string_view relative, bool directory) {
    auto parent = normalize(from);
    if (impl_->roots.contains(parent))
        parent = normalize(impl_->options.sourceName);
    auto combined = normalize(
        ((directory ? std::filesystem::path(parent) : std::filesystem::path(parent).parent_path()) / relative)
            .generic_string());
    auto found = impl_->depths.find(parent);
    const auto depth = found == impl_->depths.end() ? 1u : found->second + 1;
    if (directory)
        impl_->hints.try_emplace(combined, IncludeRequest{combined, impl_->options.sourceName, true, 1});
    else
        impl_->hints[combined] = {std::string(relative), parent, false, depth};
    return combined;
}
std::optional<IncludeResult> IncludeContext::LoadPath(std::string_view path) {
    const auto key = normalize(path);
    if (auto hint = impl_->hints.find(key); hint != impl_->hints.end()) {
        const auto request = hint->second;
        return Resolve(request.requested, request.parent, request.system, request.depth);
    }
    return Resolve(key, impl_->options.sourceName, false, 1);
}
void IncludeContext::AliasRoot(std::string path) {
    impl_->roots.insert(normalize(path));
    impl_->depths[normalize(path)] = 0;
}
std::string IncludeContext::Fingerprint() const {
    std::vector<std::string> keys;
    for (const auto& [key, value] : impl_->values) {
        (void)value;
        if (impl_->observed.empty() || impl_->observed.contains(key))
            keys.push_back(key);
    }
    std::sort(keys.begin(), keys.end());
    std::string result;
    for (const auto& key : keys) {
        const auto& value = impl_->values.at(key);
        result += std::to_string(key.size()) + ":" + key;
        if (value.result) {
            const auto& file = *value.result;
            result += "=" + std::to_string(file.canonicalName.size()) + ":" + file.canonicalName + ":" +
                      std::to_string(file.contents.size()) + ":" + std::to_string(XXH64(file.contents)) +
                      ":" + std::to_string(XXH64(file.contents, 42));
        } else
            result += "!";
    }
    return result;
}
std::vector<IncludeRequest> IncludeContext::Dependencies() const {
    std::vector<IncludeRequest> result;
    for (const auto& [key, value] : impl_->values)
        if (impl_->observed.empty() || impl_->observed.contains(key))
            result.push_back(value.request);
    std::sort(result.begin(), result.end(), [](const auto& a, const auto& b) {
        return requestKey(a.requested, a.parent, a.system) < requestKey(b.requested, b.parent, b.system);
    });
    return result;
}
bool IncludeContext::HasDirectives() const {
    return impl_->directives;
}
void IncludeContext::ValidateManifest() {
    auto list = Dependencies();
    for (const auto& r : list)
        Resolve(r.requested, r.parent, r.system, r.depth);
}
void IncludeContext::Failure(std::string value) {
    impl_->failure = std::move(value);
}
std::string IncludeContext::Failure() const {
    return impl_->failure;
}
SourceBundle SnapshotIncludes(std::string_view source, const ConvertOptions& options,
                              const ConverterConfig& config, std::span<const IncludeRequest> manifest,
                              bool known) {
    SourceBundle bundle;
    bundle.includes = std::make_shared<IncludeContext>(source, options, config, manifest);
    bundle.fingerprint = bundle.includes->Fingerprint();
    if (!known && bundle.includes->HasDirectives()) {
        static std::atomic<std::uint64_t> nonce{0};
        bundle.sessionSalt = ++nonce;
    }
    return bundle;
}
} // namespace CyShaderConverter::detail
