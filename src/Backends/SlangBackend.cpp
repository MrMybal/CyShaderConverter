#include "../Internal.h"
#include "../SlangSynthesizer/Edits.h"
#if CYSC_HAS_SLANG
#include <algorithm>
#include <atomic>
#include <cstring>
#include <filesystem>
#include <list>
#include <slang-com-ptr.h>
#include <slang.h>
#include <stdexcept>

namespace CyShaderConverter::detail {
namespace {
using Slang::ComPtr;
bool eq(const SlangUUID& a, const SlangUUID& b) {
    return std::memcmp(&a, &b, sizeof(a)) == 0;
}
thread_local IncludeContext* activeIncludes = nullptr;
class Blob final : public ISlangBlob {
    std::atomic<std::uint32_t> refs_{1};
    std::string text_;

  public:
    explicit Blob(std::string text) : text_(std::move(text)) {}
    SlangResult SLANG_MCALL queryInterface(const SlangUUID& id, void** out) noexcept override {
        if (eq(id, ISlangBlob::getTypeGuid()) || eq(id, ISlangUnknown::getTypeGuid())) {
            *out = static_cast<ISlangBlob*>(this);
            addRef();
            return SLANG_OK;
        }
        *out = nullptr;
        return SLANG_E_NO_INTERFACE;
    }
    std::uint32_t SLANG_MCALL addRef() noexcept override {
        return ++refs_;
    }
    std::uint32_t SLANG_MCALL release() noexcept override {
        auto n = --refs_;
        if (!n)
            delete this;
        return n;
    }
    const void* SLANG_MCALL getBufferPointer() noexcept override {
        return text_.c_str();
    }
    std::size_t SLANG_MCALL getBufferSize() noexcept override {
        return text_.size();
    }
};
class FileSystem final : public ISlangFileSystemExt {
    std::atomic<std::uint32_t> refs_{1};
    template <class F> SlangResult invoke(ISlangBlob** out, F&& fn) noexcept {
        *out = nullptr;
        try {
            if (!activeIncludes)
                return SLANG_E_NOT_FOUND;
            auto text = fn();
            if (!text)
                return SLANG_E_NOT_FOUND;
            *out = new Blob(std::move(*text));
            return SLANG_OK;
        } catch (const std::exception& e) {
            if (activeIncludes)
                activeIncludes->Failure(e.what());
            return SLANG_FAIL;
        } catch (...) {
            return SLANG_FAIL;
        }
    }

  public:
    void* SLANG_MCALL castAs(const SlangUUID& id) noexcept override {
        if (eq(id, ISlangFileSystemExt::getTypeGuid()))
            return static_cast<ISlangFileSystemExt*>(this);
        if (eq(id, ISlangFileSystem::getTypeGuid()) || eq(id, ISlangUnknown::getTypeGuid()) ||
            eq(id, ISlangCastable::getTypeGuid()))
            return static_cast<ISlangFileSystem*>(this);
        return nullptr;
    }
    SlangResult SLANG_MCALL queryInterface(const SlangUUID& id, void** out) noexcept override {
        *out = castAs(id);
        if (*out) {
            addRef();
            return SLANG_OK;
        }
        return SLANG_E_NO_INTERFACE;
    }
    std::uint32_t SLANG_MCALL addRef() noexcept override {
        return ++refs_;
    }
    std::uint32_t SLANG_MCALL release() noexcept override {
        auto n = --refs_;
        if (!n)
            delete this;
        return n;
    }
    SlangResult SLANG_MCALL loadFile(const char* path, ISlangBlob** out) noexcept override {
        return invoke(out, [&]() -> std::optional<std::string> {
            auto file = activeIncludes->LoadPath(path);
            if (file)
                return file->contents;
            return {};
        });
    }
    SlangResult SLANG_MCALL getFileUniqueIdentity(const char* path, ISlangBlob** out) noexcept override {
        return invoke(out, [&]() -> std::optional<std::string> {
            auto file = activeIncludes->LoadPath(path);
            if (!file)
                return {};
            return file->canonicalName + ":" + std::to_string(XXH64(file->contents)) + ":" +
                   std::to_string(XXH64(file->contents, 42));
        });
    }
    SlangResult SLANG_MCALL calcCombinedPath(SlangPathType type, const char* from, const char* path,
                                             ISlangBlob** out) noexcept override {
        return invoke(out, [&]() -> std::optional<std::string> {
            return activeIncludes->Combine(from, path, type == SLANG_PATH_TYPE_DIRECTORY);
        });
    }
    SlangResult SLANG_MCALL getPathType(const char* path, SlangPathType* out) noexcept override {
        try {
            if (activeIncludes && activeIncludes->LoadPath(path)) {
                *out = SLANG_PATH_TYPE_FILE;
                return SLANG_OK;
            }
        } catch (const std::exception& e) {
            if (activeIncludes)
                activeIncludes->Failure(e.what());
            return SLANG_FAIL;
        } catch (...) {
            return SLANG_FAIL;
        }
        return SLANG_E_NOT_FOUND;
    }
    SlangResult SLANG_MCALL getPath(PathKind kind, const char* path, ISlangBlob** out) noexcept override {
        return invoke(out, [&]() -> std::optional<std::string> {
            if (kind == PathKind::OperatingSystem)
                return {};
            auto file = activeIncludes->LoadPath(path);
            return file ? file->canonicalName
                        : std::filesystem::path(path).lexically_normal().generic_string();
        });
    }
    void SLANG_MCALL clearCache() noexcept override {}
    SlangResult SLANG_MCALL enumeratePathContents(const char*, FileSystemContentsCallBack,
                                                  void*) noexcept override {
        return SLANG_E_NOT_IMPLEMENTED;
    }
    OSPathKind SLANG_MCALL getOSPathKind() noexcept override {
        return OSPathKind::None;
    }
};
SlangStage stage(ShaderStage s) {
    switch (s) {
    case ShaderStage::Vertex:
        return SLANG_STAGE_VERTEX;
    case ShaderStage::Fragment:
        return SLANG_STAGE_FRAGMENT;
    case ShaderStage::Compute:
        return SLANG_STAGE_COMPUTE;
    case ShaderStage::Geometry:
        return SLANG_STAGE_GEOMETRY;
    case ShaderStage::TessControl:
        return SLANG_STAGE_HULL;
    case ShaderStage::TessEvaluation:
        return SLANG_STAGE_DOMAIN;
    case ShaderStage::Mesh:
        return SLANG_STAGE_MESH;
    case ShaderStage::Task:
        return SLANG_STAGE_AMPLIFICATION;
    case ShaderStage::RayGen:
        return SLANG_STAGE_RAY_GENERATION;
    case ShaderStage::Intersection:
        return SLANG_STAGE_INTERSECTION;
    case ShaderStage::AnyHit:
        return SLANG_STAGE_ANY_HIT;
    case ShaderStage::ClosestHit:
        return SLANG_STAGE_CLOSEST_HIT;
    case ShaderStage::Miss:
        return SLANG_STAGE_MISS;
    case ShaderStage::Callable:
        return SLANG_STAGE_CALLABLE;
    default:
        return SLANG_STAGE_NONE;
    }
}
void diagnostics(const ComPtr<slang::IBlob>& b, const ConvertOptions& o, std::vector<Diagnostic>& d) {
    if (b && b->getBufferSize()) {
        auto start = d.size();
        ParseDiagnostics({static_cast<const char*>(b->getBufferPointer()), b->getBufferSize()}, "slang", o,
                         d);
        for (auto i = start; i < d.size(); ++i)
            if (d[i].file.find("cysc_") != std::string::npos)
                d[i].file = o.sourceName;
    }
}
struct Session {
    std::string key;
    ComPtr<ISlangFileSystem> fs;
    ComPtr<slang::ISession> session;
    struct Program {
        ComPtr<slang::IComponentType> component;
        std::vector<Diagnostic> diagnostics;
        std::unordered_map<int, std::vector<Diagnostic>> codeDiagnostics;
    };
    std::unordered_map<std::string, Program> programs;
};
struct Global {
    std::uint64_t id;
    ComPtr<slang::IGlobalSession> global;
    std::list<Session> sessions;
    explicit Global(std::uint64_t i) : id(i) {
        if (SLANG_FAILED(slang::createGlobalSession(global.writeRef())))
            throw std::runtime_error("Slang global session creation failed");
    }
};
// Every worker owns its compiler objects: no concurrent mutation of Slang global sessions.
thread_local std::list<Global> globals;
ConvertOptions effectiveOptions(std::string_view source, const ConvertOptions& input) {
    auto o = input;
    if (o.matrixLayout == MatrixLayout::Auto) {
        o.matrixLayout =
            o.sourceLanguage == ShaderLanguage::Slang ? MatrixLayout::RowMajor : MatrixLayout::ColumnMajor;
        auto ts = Tokens(source);
        for (std::size_t i = 0; i + 5 < ts.size(); ++i)
            if (ts[i].Text(source) == "#" && ts[i + 1].Text(source) == "pragma" &&
                ts[i + 2].Text(source) == "pack_matrix" && ts[i + 3].Text(source) == "(")
                o.matrixLayout = ts[i + 4].Text(source) == "row_major" ? MatrixLayout::RowMajor
                                                                       : MatrixLayout::ColumnMajor;
    }
    return o;
}
std::string prepare(std::string_view source) {
    auto ts = Tokens(source);
    std::vector<Edit> edits;
    for (std::size_t i = 0; i + 5 < ts.size(); ++i)
        if (ts[i].Text(source) == "#" && ts[i + 1].Text(source) == "pragma" &&
            ts[i + 2].Text(source) == "pack_matrix" && ts[i + 3].Text(source) == "(")
            edits.push_back(
                {ts[i].offset, End(ts[i + 5]), "/* matrix layout configured in Slang session */"});
    return StripCombinedSamplerAttributes(ApplyEdits(source, std::move(edits)));
}
Global& global(std::uint64_t id) {
    auto i = std::find_if(globals.begin(), globals.end(), [&](const auto& g) { return g.id == id; });
    if (i != globals.end()) {
        globals.splice(globals.begin(), globals, i);
        return globals.front();
    }
    globals.emplace_front(id);
    if (globals.size() > 4)
        globals.pop_back();
    return globals.front();
}
Session& session(Global& g, const ConvertOptions& o, const SourceBundle& bundle) {
    ConvertOptions copy;
    copy.sourceLanguage = o.sourceLanguage;
    copy.defines = o.defines;
    copy.includePaths = o.includePaths;
    copy.matrixLayout = o.matrixLayout;
    copy.hlslTarget = o.hlslTarget;
    copy.glslTarget = o.glslTarget;
    copy.vulkanVersion = o.vulkanVersion;
    copy.entryPoint.clear();
    copy.sourceName.clear();
    copy.stage = ShaderStage::Auto;
    std::string key = CanonicalKey({}, copy, bundle) + ":" + std::to_string(bundle.sessionSalt);
    auto i = std::find_if(g.sessions.begin(), g.sessions.end(), [&](const auto& s) { return s.key == key; });
    if (i != g.sessions.end() && i->programs.size() < 128) {
        g.sessions.splice(g.sessions.begin(), g.sessions, i);
        return g.sessions.front();
    }
    if (i != g.sessions.end())
        g.sessions.erase(i);
    Session state;
    state.key = std::move(key);
    state.fs.attach(new FileSystem());
    slang::TargetDesc targets[3]{};
    targets[0].format = SLANG_SPIRV;
    targets[1].format = SLANG_HLSL;
    targets[2].format = SLANG_GLSL;
    const char* profile = o.vulkanVersion == VulkanVersion::V1_2 ? "spirv_1_5" : "spirv_1_6";
    targets[0].profile = g.global->findProfile(profile);
    targets[1].profile = g.global->findProfile(o.hlslTarget == HlslShaderModel::SM5_0   ? "sm_5_0"
                                               : o.hlslTarget == HlslShaderModel::SM6_6 ? "sm_6_6"
                                               : o.hlslTarget == HlslShaderModel::SM6_2 ? "sm_6_2"
                                                                                        : "sm_6_0");
    targets[2].profile =
        g.global->findProfile(o.glslTarget == GlslFlavor::Vulkan450 ? "glsl_450" : "glsl_460");
    std::vector<slang::PreprocessorMacroDesc> macros;
    for (const auto& m : o.defines)
        macros.push_back({m.name.c_str(), m.value.c_str()});
    std::vector<const char*> paths;
    for (const auto& p : o.includePaths)
        paths.push_back(p.c_str());
    std::vector<slang::CompilerOptionEntry> opts;
    auto opt = [&](slang::CompilerOptionName n, int v) {
        slang::CompilerOptionEntry e{};
        e.name = n;
        e.value.intValue0 = v;
        opts.push_back(e);
    };
    opt(slang::CompilerOptionName::Language,
        o.sourceLanguage == ShaderLanguage::Hlsl ? SLANG_SOURCE_LANGUAGE_HLSL : SLANG_SOURCE_LANGUAGE_SLANG);
    opt(slang::CompilerOptionName::VulkanUseEntryPointName, 1);
    opt(slang::CompilerOptionName::Optimization, SLANG_OPTIMIZATION_LEVEL_NONE);
    opt(slang::CompilerOptionName::VulkanUseGLLayout, 1);
    slang::SessionDesc desc{};
    desc.targets = targets;
    desc.targetCount = 3;
    desc.defaultMatrixLayoutMode = o.matrixLayout == MatrixLayout::RowMajor
                                       ? SLANG_MATRIX_LAYOUT_ROW_MAJOR
                                       : SLANG_MATRIX_LAYOUT_COLUMN_MAJOR;
    desc.preprocessorMacros = macros.data();
    desc.preprocessorMacroCount = static_cast<SlangInt>(macros.size());
    desc.searchPaths = paths.data();
    desc.searchPathCount = static_cast<SlangInt>(paths.size());
    desc.fileSystem = state.fs;
    desc.compilerOptionEntries = opts.data();
    desc.compilerOptionEntryCount = static_cast<std::uint32_t>(opts.size());
    if (SLANG_FAILED(g.global->createSession(desc, state.session.writeRef())))
        throw std::runtime_error("Slang session creation failed");
    g.sessions.push_front(std::move(state));
    if (g.sessions.size() > 8)
        g.sessions.pop_back();
    return g.sessions.front();
}
Session::Program* program(std::string_view source, const ConvertOptions& o, const SourceBundle& bundle,
                          std::uint64_t id, std::vector<Diagnostic>& d) {
    auto& s = session(global(id), o, bundle);
    std::string key = std::to_string(XXH64(source)) + ":" + std::to_string(XXH64(source, 42)) + ":" +
                      o.entryPoint + ":" + std::to_string(static_cast<int>(o.stage)) + ":" + o.sourceName;
    if (auto i = s.programs.find(key); i != s.programs.end()) {
        d.insert(d.end(), i->second.diagnostics.begin(), i->second.diagnostics.end());
        return &i->second;
    }
    const auto first = d.size();
    ComPtr<slang::IBlob> diag;
    auto moduleName = "cysc_" + std::to_string(XXH64(key));
    std::string text = prepare(source);
    auto uniquePath = (std::filesystem::path(o.sourceName).parent_path() /
                       (moduleName + "_" + std::filesystem::path(o.sourceName).filename().string()))
                          .generic_string();
    if (bundle.includes)
        bundle.includes->AliasRoot(uniquePath);
    auto* module = s.session->loadModuleFromSourceString(moduleName.c_str(), uniquePath.c_str(), text.c_str(),
                                                         diag.writeRef());
    diagnostics(diag, o, d);
    if (!module)
        return {};
    ComPtr<slang::IEntryPoint> entry;
    auto status = module->findAndCheckEntryPoint(o.entryPoint.c_str(), stage(o.stage), entry.writeRef(),
                                                 diag.writeRef());
    diagnostics(diag, o, d);
    if (SLANG_FAILED(status))
        return {};
    slang::IComponentType* components[] = {module, entry};
    ComPtr<slang::IComponentType> composite, linked;
    status = s.session->createCompositeComponentType(components, 2, composite.writeRef(), diag.writeRef());
    diagnostics(diag, o, d);
    if (SLANG_FAILED(status))
        return {};
    status = composite->link(linked.writeRef(), diag.writeRef());
    diagnostics(diag, o, d);
    if (SLANG_FAILED(status))
        return {};
    auto inserted = s.programs.emplace(
        std::move(key),
        Session::Program{linked, {d.begin() + static_cast<std::ptrdiff_t>(first), d.end()}, {}});
    return &inserted.first->second;
}
bool code(std::string_view source, const ConvertOptions& o, const SourceBundle& b, std::uint64_t id,
          int target, ComPtr<slang::IBlob>& out, std::vector<Diagnostic>& d) {
    struct Active {
        IncludeContext* previous;
        explicit Active(const SourceBundle& value) : previous(activeIncludes) {
            activeIncludes = value.includes.get();
        }
        ~Active() {
            activeIncludes = previous;
        }
    } active(b);
    auto p = program(source, o, b, id, d);
    if (!p) {
        if (b.includes && !b.includes->Failure().empty())
            Error(d, b.includes->Failure(), "includes", o);
        return false;
    }
    ComPtr<slang::IBlob> diag;
    auto first = d.size();
    auto status = p->component->getEntryPointCode(0, target, out.writeRef(), diag.writeRef());
    diagnostics(diag, o, d);
    if (d.size() > first)
        p->codeDiagnostics[target] = {d.begin() + static_cast<std::ptrdiff_t>(first), d.end()};
    else if (auto found = p->codeDiagnostics.find(target); found != p->codeDiagnostics.end())
        d.insert(d.end(), found->second.begin(), found->second.end());
    return SLANG_SUCCEEDED(status) && out;
}
} // namespace
bool CompileSlang(std::string_view source, const ConvertOptions& o, const SourceBundle& b, std::uint64_t id,
                  Words& words, std::vector<Diagnostic>& d) {
    auto effective = effectiveOptions(source, o);
    ComPtr<slang::IBlob> blob;
    if (!code(source, effective, b, id, 0, blob, d))
        return false;
    if (blob->getBufferSize() % 4) {
        Error(d, "Invalid SPIR-V byte size", "slang", o);
        return false;
    }
    words.resize(blob->getBufferSize() / 4);
    std::memcpy(words.data(), blob->getBufferPointer(), blob->getBufferSize());
    return RestoreCombinedSamplers(words, source, o, d);
}
bool EmitSlangTarget(std::string_view source, const ConvertOptions& o, const SourceBundle& b,
                     std::uint64_t id, ShaderLanguage target, std::string& out, std::vector<Diagnostic>& d) {
    auto effective = effectiveOptions(source, o);
    ComPtr<slang::IBlob> blob;
    if (!code(source, effective, b, id, target == ShaderLanguage::Hlsl ? 1 : 2, blob, d))
        return false;
    out.assign(static_cast<const char*>(blob->getBufferPointer()), blob->getBufferSize());
    while (!out.empty() && out.back() == '\0')
        out.pop_back();
    return true;
}
} // namespace CyShaderConverter::detail
#else
namespace CyShaderConverter::detail {
bool CompileSlang(std::string_view, const ConvertOptions& o, const SourceBundle&, std::uint64_t, Words&,
                  std::vector<Diagnostic>& d) {
    Error(d, "Slang backend unavailable", "slang", o);
    return false;
}
bool EmitSlangTarget(std::string_view, const ConvertOptions& o, const SourceBundle&, std::uint64_t,
                     ShaderLanguage, std::string&, std::vector<Diagnostic>& d) {
    Error(d, "Slang backend unavailable", "slang", o);
    return false;
}
} // namespace CyShaderConverter::detail
#endif
