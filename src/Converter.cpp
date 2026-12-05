#include "Internal.h"
#include "SlangSynthesizer/Edits.h"
#include <algorithm>
#include <atomic>
#include <chrono>
#include <condition_variable>
#include <cstring>
#include <deque>
#include <filesystem>
#include <future>
#include <mutex>
#include <shared_mutex>
#include <stdexcept>
#include <thread>

namespace CyShaderConverter {
namespace {
std::atomic<std::uint64_t> nextId{1};
thread_local bool insidePoolWorker = false;
bool checkHlslProfile(const ConvertOptions& o, std::vector<Diagnostic>& diagnostics) {
    if (o.targetLanguage != ShaderLanguage::Hlsl)
        return true;
    if (o.stage >= ShaderStage::Mesh && o.hlslTarget != HlslShaderModel::SM6_6) {
        detail::Error(diagnostics, "Mesh/task and ray-tracing stages require the supported SM6.6 profile",
                      "hlsl-profile", o);
        return false;
    }
    const auto model = o.hlslTarget == HlslShaderModel::SM5_0   ? "sm_5_0"
                       : o.hlslTarget == HlslShaderModel::SM6_0 ? "sm_6_0"
                       : o.hlslTarget == HlslShaderModel::SM6_2 ? "sm_6_2"
                                                                : "sm_6_6";
    for (const auto& d : diagnostics)
        if (d.message.find(std::string("specified profile '") + model + "'") != std::string::npos &&
            d.message.find("automatically updated") != std::string::npos) {
            detail::Error(diagnostics,
                          "Slang upgraded the requested HLSL shader model; select a sufficient profile",
                          "hlsl-profile", o);
            return false;
        }
    return true;
}
class WorkerPool {
    std::mutex mutex_;
    std::condition_variable cv_;
    std::deque<std::packaged_task<void()>> queue_;
    bool stopping_ = false;
    std::vector<std::jthread> workers_;

  public:
    ~WorkerPool() {
        {
            std::lock_guard lock(mutex_);
            stopping_ = true;
        }
        cv_.notify_all();
        workers_.clear();
    }
    template <class F> std::future<void> Submit(F&& work, std::size_t count) {
        std::packaged_task<void()> task(std::forward<F>(work));
        auto future = task.get_future();
        {
            std::lock_guard lock(mutex_);
            while (workers_.size() < count)
                workers_.emplace_back([this]() {
                    for (;;) {
                        std::packaged_task<void()> next;
                        {
                            std::unique_lock lock(mutex_);
                            cv_.wait(lock, [this]() { return stopping_ || !queue_.empty(); });
                            if (stopping_ && queue_.empty())
                                return;
                            next = std::move(queue_.front());
                            queue_.pop_front();
                        }
                        insidePoolWorker = true;
                        next();
                        insidePoolWorker = false;
                    }
                });
            queue_.push_back(std::move(task));
        }
        cv_.notify_one();
        return future;
    }
};
bool compile(std::string_view s, const ConvertOptions& o, const detail::SourceBundle& b, std::uint64_t id,
             detail::Words& w, std::vector<Diagnostic>& d) {
    if (o.sourceLanguage == ShaderLanguage::Glsl)
        return detail::CompileGlslang(s, o, b, w, d);
    if (o.sourceLanguage == ShaderLanguage::Hlsl && !ShaderConverter::Backends().slang)
        return detail::CompileGlslang(s, o, b, w, d);
    if (o.sourceLanguage == ShaderLanguage::Hlsl && ShaderConverter::Backends().glslang) {
        std::vector<Diagnostic> primary;
        if (detail::CompileSlang(s, o, b, id, w, primary)) {
            d.insert(d.end(), primary.begin(), primary.end());
            return true;
        }
        if (b.includes && !b.includes->Failure().empty()) {
            d.insert(d.end(), primary.begin(), primary.end());
            return false;
        }
        detail::Words fallback;
        std::vector<Diagnostic> secondary;
        if (detail::CompileGlslang(s, o, b, fallback, secondary)) {
            w = std::move(fallback);
            d.insert(d.end(), secondary.begin(), secondary.end());
            d.push_back({DiagnosticSeverity::Note, "HLSL compiled through the glslang fallback", "", 0, 0,
                         "glslang-hlsl"});
            return true;
        }
        d.insert(d.end(), primary.begin(), primary.end());
        return false;
    }
    return detail::CompileSlang(s, o, b, id, w, d);
}
std::string coordinates(std::string_view glsl, const ConvertOptions& o) {
    auto ts = detail::Tokens(glsl);
    std::vector<detail::Edit> edits;
    std::string wrapper = "_cysc_original_main";
    for (std::uint32_t suffix = 1;
         std::any_of(ts.begin(), ts.end(), [&](const auto& t) { return t.Text(glsl) == wrapper; }); ++suffix)
        wrapper = "_cysc_original_main" + std::to_string(suffix);
    for (std::size_t i = 0; i + 1 < ts.size(); ++i)
        if (ts[i].Text(glsl) == "main" && ts[i + 1].Text(glsl) == "(") {
            edits.push_back({ts[i].offset, detail::End(ts[i]), wrapper});
            break;
        }
    if (edits.empty())
        throw std::runtime_error("Cannot locate vertex entry point for coordinate transform");
    auto result = detail::ApplyEdits(glsl, std::move(edits));
    result += "\nvoid main() { " + wrapper + "();\n";
    if (o.invertY)
        result += "gl_Position.y = -gl_Position.y;\n";
    if (o.halfZ)
        result += "gl_Position.z = (gl_Position.z + gl_Position.w) * 0.5;\n";
    result += "}\n";
    return result;
}
void filter(ConvertResult& r, const ConvertOptions& o) {
    if (o.targetLanguage != ShaderLanguage::Spirv && !o.emitSpirv)
        r.spirv.clear();
    if (!o.emitReflection)
        r.reflection = {};
}
} // namespace
struct ShaderConverter::Impl {
    ConverterConfig config;
    std::uint64_t id = nextId++;
    mutable detail::HashCache cache;
    mutable WorkerPool workers;
    mutable std::shared_mutex manifestMutex;
    mutable std::unordered_map<std::string, std::vector<detail::IncludeRequest>> manifests;
    explicit Impl(const ConverterConfig& c) : config(c), cache(c) {}
};
ShaderConverter::ShaderConverter(const ConverterConfig& c) : impl_(std::make_unique<Impl>(c)) {}
ShaderConverter::~ShaderConverter() = default;
ShaderConverter::ShaderConverter(ShaderConverter&&) noexcept = default;
ShaderConverter& ShaderConverter::operator=(ShaderConverter&&) noexcept = default;
BackendAvailability ShaderConverter::Backends() noexcept {
    return {CYSC_HAS_SLANG != 0, CYSC_HAS_GLSLANG != 0, CYSC_HAS_CROSS != 0, CYSC_HAS_TOOLS != 0};
}
ShaderLanguage ShaderConverter::LanguageFromExtension(std::string_view filename) {
    auto ext = detail::LowerExtension(filename);
    if (ext == ".slang")
        return ShaderLanguage::Slang;
    if (ext == ".hlsl" || ext == ".hlsli" || ext == ".fx" || ext == ".fxh")
        return ShaderLanguage::Hlsl;
    if (ext == ".spv")
        return ShaderLanguage::Spirv;
    if (ext == ".glsl" || ext == ".vert" || ext == ".frag" || ext == ".comp" || ext == ".geom" ||
        ext == ".tesc" || ext == ".tese" || ext == ".mesh" || ext == ".task" || ext == ".rgen" ||
        ext == ".rint" || ext == ".rahit" || ext == ".rchit" || ext == ".rmiss" || ext == ".rcall")
        return ShaderLanguage::Glsl;
    return ShaderLanguage::Auto;
}
ShaderLanguage ShaderConverter::DetectLanguage(std::string_view source, std::string_view filename) {
    if (auto byExtension = LanguageFromExtension(filename); byExtension != ShaderLanguage::Auto)
        return byExtension;
    if (source.size() >= 4) {
        std::uint32_t magic = 0;
        std::memcpy(&magic, source.data(), 4);
        if (magic == 0x07230203)
            return ShaderLanguage::Spirv;
    }
    auto ts = detail::Tokens(source);
    for (std::size_t i = 0; i < ts.size(); ++i) {
        auto text = ts[i].Text(source);
        // Only a preprocessor directive identifies GLSL; `version` alone is a valid HLSL identifier.
        if (text == "#" && i + 1 < ts.size() && ts[i + 1].Text(source) == "version")
            return ShaderLanguage::Glsl;
        // `[shader("...")]` is valid HLSL (DXR, SM6.x); only Slang-specific declarations select Slang.
        if (text == "import" || text == "module" || text == "implementing" || text == "__include" ||
            text == "associatedtype" || text == "__generic")
            return ShaderLanguage::Slang;
    }
    return ShaderLanguage::Hlsl;
}
ConvertResult ShaderConverter::Convert(std::string_view source, const ConvertOptions& input) const {
    const auto start = std::chrono::steady_clock::now();
    ConvertOptions o = input;
    ConvertResult r;
    auto finish = [&]() {
        r.stats.durationMicroseconds =
            std::chrono::duration<double, std::micro>(std::chrono::steady_clock::now() - start).count();
        filter(r, o);
        return r;
    };
    try {
        if (!impl_)
            throw std::runtime_error("Converter was moved from");
        auto valid = [](auto value, auto limit) {
            return static_cast<unsigned>(value) <= static_cast<unsigned>(limit);
        };
        if (!valid(o.sourceLanguage, ShaderLanguage::Spirv) ||
            !valid(o.targetLanguage, ShaderLanguage::Spirv) || !valid(o.stage, ShaderStage::Callable) ||
            !valid(o.glslTarget, GlslFlavor::OpenGL330) || !valid(o.hlslTarget, HlslShaderModel::SM6_6) ||
            !valid(o.slangMode, SlangEmissionMode::CompatHlsl) ||
            !valid(o.optimization, OptLevel::Performance) ||
            !valid(o.matrixLayout, MatrixLayout::ColumnMajor) ||
            !valid(o.samplerPolicy, SamplerPolicy::Separate) || !valid(o.vulkanVersion, VulkanVersion::V1_4))
            throw std::runtime_error("Invalid conversion option enum");
        if (source.empty() || source.size() > impl_->config.maxSourceBytes)
            throw std::runtime_error("Empty source or maxSourceBytes exceeded");
        if (o.entryPoint.empty() || o.entryPoint.find('\0') != std::string::npos)
            throw std::runtime_error("Invalid entry point");
        detail::ValidateDefines(o);
        if (o.targetLanguage == ShaderLanguage::Auto)
            throw std::runtime_error("Explicit target language required");
        if (o.sourceLanguage == ShaderLanguage::Auto)
            o.sourceLanguage = DetectLanguage(source, o.sourceName);
        if (o.sourceLanguage != ShaderLanguage::Spirv && source.find('\0') != source.npos)
            throw std::runtime_error("NUL in textual shader source");
        if (o.sourceLanguage != ShaderLanguage::Spirv)
            o.stage = detail::ResolveStage(source, o);
        if (o.sourceLanguage != ShaderLanguage::Spirv && o.stage == ShaderStage::Auto)
            throw std::runtime_error("Stage could not be inferred; specify stage explicitly");
        const auto unresolvedKey = detail::CanonicalKey(source, o, {});
        std::string manifestKey = std::to_string(detail::XXH64(unresolvedKey)) + ":" +
                                  std::to_string(detail::XXH64(unresolvedKey, 42));
        std::vector<detail::IncludeRequest> dependencies;
        bool known = false;
        {
            std::shared_lock lock(impl_->manifestMutex);
            if (auto found = impl_->manifests.find(manifestKey); found != impl_->manifests.end()) {
                dependencies = found->second;
                known = true;
            }
        }
        if (!known)
            known = impl_->cache.GetDependencies(manifestKey, dependencies);
        auto bundle = o.sourceLanguage == ShaderLanguage::Spirv
                          ? detail::SourceBundle{}
                          : detail::SnapshotIncludes(source, o, impl_->config, dependencies, known);
        auto key = detail::CanonicalKey(source, o, bundle);
        if (impl_->cache.Get(key, r)) {
            if (bundle.includes)
                bundle.includes->ValidateManifest();
            r.stats.cacheHit = true;
            return finish();
        }
        if (o.sourceLanguage == ShaderLanguage::Spirv) {
            if (source.size() % 4 || source.size() < 20)
                throw std::runtime_error("Invalid SPIR-V byte size");
            r.spirv.resize(source.size() / 4);
            std::memcpy(r.spirv.data(), source.data(), source.size());
        } else if (!compile(source, o, bundle, impl_->id, r.spirv, r.diagnostics))
            return finish();
        if (!checkHlslProfile(o, r.diagnostics))
            return finish();
        ConvertOptions validation = o;
        validation.optimization = OptLevel::None;
        validation.preserveDebugNames = true;
        if (!detail::ProcessSpirv(r.spirv, validation, nullptr, r.diagnostics))
            return finish();
        if (o.sourceLanguage == ShaderLanguage::Spirv && o.stage == ShaderStage::Auto &&
            Backends().spirvCross) {
            ShaderReflection inferred;
            if (!detail::BuildReflection(r.spirv, inferred, r.diagnostics, o))
                return finish();
            auto selected = std::find_if(inferred.entryPoints.begin(), inferred.entryPoints.end(),
                                         [&](const auto& ep) { return ep.name == o.entryPoint; });
            if (selected != inferred.entryPoints.end())
                o.stage = selected->stage;
            else if (inferred.entryPoints.size() == 1)
                o.stage = inferred.entryPoints[0].stage;
        }
        if (!detail::ApplySamplerPolicy(r.spirv, o, r.diagnostics))
            return finish();
        // Apply transforms once to the canonical IR, so SPIR-V and every emitted target agree.
        if (o.invertY || o.halfZ) {
            if (o.stage != ShaderStage::Vertex)
                throw std::runtime_error("Coordinate transforms require a vertex shader");
            ConvertOptions vertex = o;
            vertex.glslTarget = GlslFlavor::Vulkan460;
            vertex.invertY = false;
            vertex.halfZ = false;
            std::string glsl;
            if (!detail::CrossCompile(r.spirv, vertex, ShaderLanguage::Glsl, glsl, r.diagnostics))
                return finish();
            vertex.sourceLanguage = ShaderLanguage::Glsl;
            auto transformed = coordinates(glsl, o);
            detail::Words words;
            if (!detail::CompileGlslang(transformed, vertex, {}, words, r.diagnostics))
                return finish();
            r.spirv = std::move(words);
        }
        auto working = o;
        working.preserveDebugNames = true;
        if (!detail::ProcessSpirv(r.spirv, working, o.emitSpirvDisassembly ? &r.spirvDisassembly : nullptr,
                                  r.diagnostics))
            return finish();
        if (Backends().spirvCross) {
            if (!detail::BuildReflection(r.spirv, r.reflection, r.diagnostics, o))
                return finish();
        } else if (o.emitReflection) {
            detail::Error(r.diagnostics, "Reflection requires SPIRV-Cross", "reflection", o);
            return finish();
        }
        if (o.stage == ShaderStage::Auto && !r.reflection.entryPoints.empty())
            o.stage = r.reflection.entryPoints[0].stage;
        if (o.targetLanguage != ShaderLanguage::Spirv) {
            auto verifyText = [&](std::string_view text, std::vector<Diagnostic>& diagnostics, bool compare) {
                ConvertOptions verify = o;
                verify.sourceLanguage = o.targetLanguage;
                verify.invertY = false;
                verify.halfZ = false;
                verify.optimization = OptLevel::None;
                verify.preserveDebugNames = true;
                auto actualDependencies =
                    bundle.includes ? bundle.includes->Dependencies() : std::vector<detail::IncludeRequest>{};
                auto vb = detail::SnapshotIncludes(text, verify, impl_->config, actualDependencies, true);
                detail::Words checked;
                if (verify.sourceLanguage == ShaderLanguage::Glsl &&
                    verify.glslTarget >= GlslFlavor::OpenGL460)
                    if (!detail::CompileGlslang(text, verify, vb, checked, diagnostics, true))
                        return false;
                bool ok = compile(text, verify, vb, impl_->id, checked, diagnostics) &&
                          checkHlslProfile(verify, diagnostics) &&
                          detail::ProcessSpirv(checked, verify, nullptr, diagnostics);
                if (ok && compare && Backends().spirvCross) {
                    ShaderReflection reflected;
                    std::string reason;
                    ok = detail::BuildReflection(checked, reflected, diagnostics, verify) &&
                         r.reflection.InterfaceEquivalent(reflected, &reason);
                    if (!ok && !reason.empty())
                        detail::Error(diagnostics, "Generated interface differs: " + reason,
                                      "interface-verify", o);
                }
                if (ok && !compare && verify.sourceLanguage == ShaderLanguage::Glsl &&
                    verify.glslTarget >= GlslFlavor::OpenGL460) {
                    // OpenGL has one descriptor namespace and no push constants.
                    // Report the actual target layout after its canonical recompilation.
                    auto targetOptions = o;
                    targetOptions.preserveDebugNames = true;
                    ok = detail::ProcessSpirv(checked, targetOptions,
                                              o.emitSpirvDisassembly ? &r.spirvDisassembly : nullptr,
                                              diagnostics) &&
                         detail::BuildReflection(checked, r.reflection, diagnostics, o);
                    if (ok)
                        r.spirv = std::move(checked);
                }
                return ok;
            };
            bool native = false, alreadyVerified = false;
            const bool vulkanGlsl =
                o.targetLanguage == ShaderLanguage::Glsl &&
                (o.glslTarget == GlslFlavor::Vulkan450 || o.glslTarget == GlslFlavor::Vulkan460);
            const bool nativeEligible =
                Backends().slang &&
                (o.sourceLanguage == ShaderLanguage::Slang || o.sourceLanguage == ShaderLanguage::Hlsl) &&
                (vulkanGlsl ||
                 (o.targetLanguage == ShaderLanguage::Slang && o.sourceLanguage == ShaderLanguage::Slang) ||
                 (o.targetLanguage == ShaderLanguage::Hlsl && o.sourceLanguage == ShaderLanguage::Slang)) &&
                !o.invertY && !o.halfZ && o.samplerPolicy == SamplerPolicy::Auto;
            if (nativeEligible) {
                std::vector<Diagnostic> attempt;
                std::string text;
                auto nativeTarget =
                    o.targetLanguage == ShaderLanguage::Slang ? ShaderLanguage::Hlsl : o.targetLanguage;
                bool emitted =
                    detail::EmitSlangTarget(source, o, bundle, impl_->id, nativeTarget, text, attempt);
                if (!checkHlslProfile(o, attempt)) {
                    r.diagnostics.insert(r.diagnostics.end(), attempt.begin(), attempt.end());
                    return finish();
                }
                if (emitted && nativeTarget == ShaderLanguage::Hlsl) {
                    try {
                        text = detail::SynthesizeSlang(detail::RebindNativeHlsl(text, r.reflection), o,
                                                       r.reflection);
                    } catch (const std::exception&) {
                        emitted = false;
                    }
                }
                if (emitted && (!o.verifyOutput || verifyText(text, attempt, true))) {
                    r.targetSource = std::move(text);
                    r.diagnostics.insert(r.diagnostics.end(), attempt.begin(), attempt.end());
                    native = true;
                    alreadyVerified = o.verifyOutput;
                    r.stats.emissionBackend = EmissionBackend::Slang;
                }
            }
            if (!native && o.targetLanguage == ShaderLanguage::Slang) {
                // Source modernization keeps the original text, so it cannot carry IR-level
                // transforms (coordinates, sampler policy); those go through SPIRV-Cross.
                const bool modernize = o.sourceLanguage == ShaderLanguage::Hlsl &&
                                       o.slangMode != SlangEmissionMode::Idiomatic && !o.invertY &&
                                       !o.halfZ && o.samplerPolicy == SamplerPolicy::Auto;
                if (modernize)
                    r.targetSource = detail::ModernizeHlsl(source, o);
                else {
                    std::string hlsl;
                    if (!detail::CrossCompile(r.spirv, o, ShaderLanguage::Slang, hlsl, r.diagnostics))
                        return finish();
                    r.targetSource = detail::SynthesizeSlang(hlsl, o, r.reflection);
                }
                r.stats.emissionBackend =
                    modernize ? EmissionBackend::SourceModernizer : EmissionBackend::SpirvCross;
            } else if (!native &&
                       !detail::CrossCompile(r.spirv, o, o.targetLanguage, r.targetSource, r.diagnostics))
                return finish();
            if (!native && r.stats.emissionBackend == EmissionBackend::None)
                r.stats.emissionBackend = EmissionBackend::SpirvCross;
            if (o.verifyOutput && !alreadyVerified) {
                auto first = r.diagnostics.size();
                std::vector<Diagnostic> verification;
                const bool compare =
                    !(o.targetLanguage == ShaderLanguage::Glsl && o.glslTarget >= GlslFlavor::OpenGL460);
                bool ok = verifyText(r.targetSource, verification, compare);
                if (!ok && o.sourceLanguage == ShaderLanguage::Hlsl &&
                    o.targetLanguage == ShaderLanguage::Slang) {
                    auto repaired = detail::RepairStrictCasts(r.targetSource, verification, o.sourceName);
                    if (repaired != r.targetSource) {
                        std::vector<Diagnostic> retry;
                        ok = verifyText(repaired, retry, compare);
                        r.targetSource = std::move(repaired);
                        verification = std::move(retry);
                    }
                }
                r.diagnostics.insert(r.diagnostics.end(), verification.begin(), verification.end());
                for (auto i = first; i < r.diagnostics.size(); ++i)
                    r.diagnostics[i].stageTag += "-verify";
                if (!ok) {
                    detail::Error(r.diagnostics, "Generated output failed round-trip compilation/validation",
                                  "verify", o);
                    return finish();
                }
            } else if (!o.verifyOutput && o.targetLanguage == ShaderLanguage::Glsl &&
                       o.glslTarget >= GlslFlavor::OpenGL460) {
                // OpenGL emission flattens descriptor sets. Without verification, reflection and SPIR-V
                // must still describe the emitted layout: recompile the generated text for that only.
                std::vector<Diagnostic> layout;
                if (!verifyText(r.targetSource, layout, false))
                    r.diagnostics.push_back({DiagnosticSeverity::Warning,
                                             "OpenGL layout could not be recomputed without verification; "
                                             "reflection describes the canonical Vulkan bindings",
                                             o.sourceName, 0, 0, "opengl-layout"});
            }
        }
        if (!o.preserveDebugNames) {
            auto finalOptions = o;
            finalOptions.optimization = OptLevel::None;
            if (!detail::ProcessSpirv(r.spirv, finalOptions,
                                      o.emitSpirvDisassembly ? &r.spirvDisassembly : nullptr, r.diagnostics))
                return finish();
        }
        r.stats.spirvBytes = r.spirv.size() * 4;
        r.success = !detail::HasErrors(r.diagnostics);
        if (bundle.includes) {
            bundle.fingerprint = bundle.includes->Fingerprint();
            key = detail::CanonicalKey(source, o, bundle);
            dependencies = bundle.includes->Dependencies();
            std::unique_lock lock(impl_->manifestMutex);
            if (impl_->manifests.size() >= 1024 && !impl_->manifests.contains(manifestKey))
                impl_->manifests.clear();
            impl_->manifests[manifestKey] = dependencies;
        }
        if (bundle.includes && bundle.includes->HasDirectives())
            impl_->cache.PutDependencies(manifestKey, dependencies);
        impl_->cache.Put(key, r);
    } catch (const std::exception& e) {
        r.success = false;
        detail::Error(r.diagnostics, e.what(), "converter", o);
    }
    return finish();
}
std::vector<ConvertResult> ShaderConverter::ConvertBatch(std::span<const BatchItem> items,
                                                         std::uint32_t maxThreads) const {
    std::vector<ConvertResult> results(items.size());
    if (items.empty())
        return results;
    auto count = std::min<std::size_t>(
        items.size(), maxThreads ? maxThreads : std::max(1u, std::thread::hardware_concurrency()));
    std::atomic<std::size_t> next{0};
    std::vector<std::future<void>> pending;
    pending.reserve(count);
    // A batch started from a pool worker (e.g. by an include resolver) must neither wait on tasks
    // queued behind itself nor re-enter the compilers (glslang is not reentrant on one thread):
    // it runs on dedicated threads.
    if (insidePoolWorker && impl_) {
        {
            std::vector<std::jthread> threads;
            for (std::size_t n = 0; n < count; ++n)
                threads.emplace_back([&]() {
                    insidePoolWorker = true;
                    for (auto i = next.fetch_add(1); i < items.size(); i = next.fetch_add(1))
                        results[i] = Convert(items[i].source, items[i].options);
                });
        }
        return results;
    }
    if (count == 1 || !impl_) {
        for (std::size_t i = 0; i < items.size(); ++i)
            results[i] = Convert(items[i].source, items[i].options);
        return results;
    }
    try {
        for (std::size_t n = 0; n < count; ++n)
            pending.push_back(impl_->workers.Submit(
                [&]() {
                    for (;;) {
                        auto i = next.fetch_add(1, std::memory_order_relaxed);
                        if (i >= items.size())
                            break;
                        results[i] = Convert(items[i].source, items[i].options);
                    }
                },
                count));
    } catch (...) {
        for (auto& task : pending)
            task.wait();
        throw;
    }
    // Every task must finish before any exception from a worker can unwind the
    // references to results/items/next captured above.
    for (auto& task : pending)
        task.wait();
    for (auto& task : pending)
        task.get();
    return results;
}
ConvertResult ShaderConverter::Reflect(std::string_view source, const ConvertOptions& options) const {
    auto o = options;
    o.targetLanguage = ShaderLanguage::Spirv;
    o.emitReflection = true;
    return Convert(source, o);
}
void ShaderConverter::ClearCache() {
    if (impl_)
        impl_->cache.Clear();
}
CacheStats ShaderConverter::GetCacheStats() const {
    return impl_ ? impl_->cache.Stats() : CacheStats{};
}
} // namespace CyShaderConverter
