#include "Internal.h"
#include <algorithm>
#include <array>
#include <atomic>
#include <bit>
#include <chrono>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <iomanip>
#include <list>
#include <mutex>
#include <shared_mutex>
#include <sstream>
#include <thread>
#include <type_traits>

namespace CyShaderConverter::detail {
namespace {
// The disk format is build-local. Field traversal is shared by the reader and
// writer so reflection and structured diagnostics survive cache hits exactly.
#define CYSC_FIELDS(Type, ...)                                                                               \
    template <class Archive, class T>                                                                        \
        requires std::is_same_v<std::remove_const_t<T>, Type>                                                \
    void Fields(Archive& archive, T& value) {                                                                \
        archive(__VA_ARGS__);                                                                                \
    }
CYSC_FIELDS(TypeDescription, value.scalarType, value.bitWidth, value.vectorSize, value.columns,
            value.arrayDimensions)
CYSC_FIELDS(BufferMember, value.name, value.type, value.offset, value.size, value.arrayStride,
            value.matrixStride, value.matrixLayout, value.members)
CYSC_FIELDS(ResourceBinding, value.name, value.instanceName, value.kind, value.descriptorSet, value.binding,
            value.count, value.byteSize, value.readOnly, value.type, value.members, value.imageDimension,
            value.sampledType, value.imageFormat, value.imageArrayed, value.imageMultisampled,
            value.imageDepth)
CYSC_FIELDS(InterfaceVariable, value.name, value.location, value.component, value.type, value.builtIn,
            value.semantic, value.index, value.flat, value.noPerspective, value.centroid, value.sample,
            value.patch)
CYSC_FIELDS(ExecutionMode, value.mode, value.operands)
CYSC_FIELDS(EntryPoint, value.name, value.stage, value.workgroupSize, value.executionModes)
CYSC_FIELDS(ShaderReflection, value.resources, value.inputs, value.outputs, value.entryPoints)
CYSC_FIELDS(Diagnostic, value.severity, value.message, value.file, value.line, value.column, value.stageTag)
CYSC_FIELDS(IncludeRequest, value.requested, value.parent, value.system, value.depth)
#undef CYSC_FIELDS
struct MetadataWriter {
    std::ostringstream stream{std::ios::binary};
    template <class... T> void operator()(const T&... value) {
        (Write(value), ...);
    }
    template <class T>
        requires(std::is_arithmetic_v<T> || std::is_enum_v<T>)
    void Write(const T& value) {
        stream.write(reinterpret_cast<const char*>(&value), sizeof(value));
    }
    void Write(const std::string& value) {
        Write(static_cast<std::uint64_t>(value.size()));
        stream.write(value.data(), static_cast<std::streamsize>(value.size()));
    }
    template <class T> void Write(const std::vector<T>& value) {
        Write(static_cast<std::uint64_t>(value.size()));
        for (const auto& item : value)
            Write(item);
    }
    template <class T, std::size_t N> void Write(const std::array<T, N>& value) {
        for (const auto& item : value)
            Write(item);
    }
    template <class T>
        requires requires(MetadataWriter& a, const T& t) { Fields(a, t); }
    void Write(const T& value) {
        Fields(*this, value);
    }
};
struct MetadataReader {
    std::istringstream stream;
    bool okay = true;
    unsigned depth = 0;
    explicit MetadataReader(const std::string& data) : stream(data, std::ios::binary) {}
    template <class... T> void operator()(T&... value) {
        (Read(value), ...);
    }
    template <class T>
        requires(std::is_arithmetic_v<T> || std::is_enum_v<T>)
    void Read(T& value) {
        if (!okay)
            return;
        stream.read(reinterpret_cast<char*>(&value), sizeof(value));
        okay = !!stream;
    }
    void Read(std::string& value) {
        std::uint64_t size = 0;
        Read(size);
        if (!okay || size > 64 * 1024 * 1024) {
            okay = false;
            return;
        }
        value.resize(static_cast<std::size_t>(size));
        stream.read(value.data(), static_cast<std::streamsize>(size));
        okay = !!stream;
    }
    template <class T> void Read(std::vector<T>& value) {
        std::uint64_t size = 0;
        Read(size);
        if (!okay || size > 100000 || depth >= 64) {
            okay = false;
            return;
        }
        ++depth;
        value.resize(static_cast<std::size_t>(size));
        for (auto& item : value) {
            Read(item);
            if (!okay)
                break;
        }
        --depth;
    }
    template <class T, std::size_t N> void Read(std::array<T, N>& value) {
        for (auto& item : value)
            Read(item);
    }
    template <class T>
        requires requires(MetadataReader& a, T& t) { Fields(a, t); }
    void Read(T& value) {
        if (okay)
            Fields(*this, value);
    }
};
constexpr std::uint64_t p1 = 11400714785074694791ull, p2 = 14029467366897019727ull,
                        p3 = 1609587929392839161ull, p4 = 9650029242287828579ull, p5 = 2870177450012600261ull;
std::uint64_t read64(const char* p) {
    std::uint64_t v;
    std::memcpy(&v, p, 8);
    if constexpr (std::endian::native == std::endian::big) {
        std::uint64_t r = 0;
        for (int i = 0; i < 8; ++i) {
            r = (r << 8) | (v & 255);
            v >>= 8;
        }
        return r;
    }
    return v;
}
std::uint32_t read32(const char* p) {
    std::uint32_t v;
    std::memcpy(&v, p, 4);
    if constexpr (std::endian::native == std::endian::big) {
        return (v >> 24) | ((v >> 8) & 0xff00) | ((v << 8) & 0xff0000) | (v << 24);
    }
    return v;
}
std::uint64_t round64(std::uint64_t a, std::uint64_t b) {
    return std::rotl(a + b * p2, 31) * p1;
}
void append(std::string& k, std::string_view s) {
    k += std::to_string(s.size());
    k += ':';
    k += s;
}
std::string hex(std::uint64_t h) {
    std::ostringstream s;
    s << std::hex << std::setw(16) << std::setfill('0') << h;
    return s.str();
}
// Cheap structural estimate of the heap held by a result; no serialization on the hot path.
std::size_t typeSize(const TypeDescription& t) {
    return sizeof(t) + t.scalarType.size() + t.arrayDimensions.size() * sizeof(std::uint32_t);
}
std::size_t membersSize(const std::vector<BufferMember>& members) {
    std::size_t size = 0;
    for (const auto& m : members)
        size += sizeof(m) + m.name.size() + typeSize(m.type) + membersSize(m.members);
    return size;
}
std::size_t resultSize(const ConvertResult& r) {
    std::size_t size = sizeof(r) + r.targetSource.size() + r.spirv.size() * 4 + r.spirvDisassembly.size();
    for (const auto& b : r.reflection.resources)
        size += sizeof(b) + b.name.size() + b.instanceName.size() + b.imageDimension.size() +
                typeSize(b.type) + typeSize(b.sampledType) + membersSize(b.members);
    for (const auto* list : {&r.reflection.inputs, &r.reflection.outputs})
        for (const auto& v : *list)
            size += sizeof(v) + v.name.size() + v.semantic.size() + typeSize(v.type);
    for (const auto& e : r.reflection.entryPoints) {
        size += sizeof(e) + e.name.size();
        for (const auto& mode : e.executionModes)
            size += sizeof(mode) + mode.operands.size() * sizeof(std::uint32_t);
    }
    for (const auto& d : r.diagnostics)
        size += sizeof(d) + d.message.size() + d.file.size() + d.stageTag.size();
    return size;
}
void writeString(std::ostream& f, std::string_view s) {
    auto n = static_cast<std::uint64_t>(s.size());
    f.write(reinterpret_cast<const char*>(&n), 8);
    f.write(s.data(), static_cast<std::streamsize>(s.size()));
}
bool readString(std::istream& f, std::string& s) {
    std::uint64_t n = 0;
    f.read(reinterpret_cast<char*>(&n), 8);
    if (!f || n > 64 * 1024 * 1024)
        return false;
    s.resize(static_cast<std::size_t>(n));
    f.read(s.data(), static_cast<std::streamsize>(n));
    return !!f;
}
} // namespace
std::uint64_t XXH64(std::string_view s, std::uint64_t seed) noexcept {
    const char* b = s.data();
    std::size_t n = s.size(), i = 0;
    std::uint64_t h;
    if (n >= 32) {
        auto a = seed + p1 + p2, c = seed + p2, d = seed, e = seed - p1;
        do {
            a = round64(a, read64(b + i));
            c = round64(c, read64(b + i + 8));
            d = round64(d, read64(b + i + 16));
            e = round64(e, read64(b + i + 24));
            i += 32;
        } while (i + 32 <= n);
        h = std::rotl(a, 1) + std::rotl(c, 7) + std::rotl(d, 12) + std::rotl(e, 18);
        for (auto v : {a, c, d, e}) {
            h ^= round64(0, v);
            h = h * p1 + p4;
        }
    } else
        h = seed + p5;
    h += n;
    while (i + 8 <= n) {
        h ^= round64(0, read64(b + i));
        h = std::rotl(h, 27) * p1 + p4;
        i += 8;
    }
    if (i + 4 <= n) {
        h ^= static_cast<std::uint64_t>(read32(b + i)) * p1;
        h = std::rotl(h, 23) * p2 + p3;
        i += 4;
    }
    while (i < n) {
        h ^= static_cast<unsigned char>(b[i++]) * p5;
        h = std::rotl(h, 11) * p1;
    }
    h ^= h >> 33;
    h *= p2;
    h ^= h >> 29;
    h *= p3;
    h ^= h >> 32;
    return h;
}
std::string CanonicalKey(std::string_view source, const ConvertOptions& o, const SourceBundle& bundle) {
    std::string k = "CySC1.0:" CYSC_CACHE_BUILD_ID;
    append(k, source);
    append(k, bundle.fingerprint);
    append(k, o.entryPoint);
    append(k, o.sourceName);
    for (auto v :
         {static_cast<int>(o.sourceLanguage), static_cast<int>(o.targetLanguage), static_cast<int>(o.stage),
          static_cast<int>(o.glslTarget), static_cast<int>(o.hlslTarget), static_cast<int>(o.slangMode),
          static_cast<int>(o.optimization), static_cast<int>(o.matrixLayout),
          static_cast<int>(o.samplerPolicy), static_cast<int>(o.vulkanVersion), int(o.verifyOutput),
          int(o.emitReflection), int(o.emitSpirv), int(o.emitSpirvDisassembly), int(o.invertY), int(o.halfZ),
          int(o.autoMapOpenGLUniforms), int(o.preserveDebugNames)})
        append(k, std::to_string(v));
    for (const auto& d : o.defines) {
        append(k, d.name);
        append(k, d.value);
    }
    for (const auto& p : o.includePaths)
        append(k, p);
    return k;
}
struct HashCache::Impl {
    struct Value {
        std::string key;
        ConvertResult result;
        std::size_t size;
    };
    struct Shard {
        mutable std::shared_mutex mutex;
        std::list<Value> lru;
        std::unordered_map<std::string, std::list<Value>::iterator> map;
        std::size_t bytes = 0;
    };
    std::array<Shard, 16> shards;
    ConverterConfig config;
    std::size_t shardCount;
    std::atomic<std::uint64_t> hits{0}, misses{0}, diskWrites{0};
    std::mutex trimMutex;
    void memoryPut(const std::string& k, const ConvertResult& r) {
        auto size = resultSize(r) + k.size();
        const auto index = XXH64(k) % shardCount;
        auto& sh = shards[index];
        std::unique_lock lock(sh.mutex);
        const auto maxEntries = config.memoryCacheEntries / shardCount +
                                (index < config.memoryCacheEntries % shardCount ? 1 : 0),
                   maxBytes = config.memoryCacheBytes / shardCount +
                              (index < config.memoryCacheBytes % shardCount ? 1 : 0);
        if (!maxEntries || size > maxBytes || sh.map.contains(k))
            return;
        sh.lru.push_front({k, r, size});
        sh.map.emplace(k, sh.lru.begin());
        sh.bytes += size;
        while (sh.map.size() > maxEntries || sh.bytes > maxBytes) {
            auto& b = sh.lru.back();
            sh.bytes -= b.size;
            sh.map.erase(b.key);
            sh.lru.pop_back();
        }
    }
    // Keep the disk cache under diskCacheBytes, removing the least recently used entries first.
    // Hits refresh their file time, so the write time approximates recency.
    void trimDisk() {
        if (!config.diskCacheBytes)
            return;
        std::unique_lock lock(trimMutex, std::try_to_lock);
        if (!lock.owns_lock())
            return;
        struct Entry {
            std::filesystem::path path;
            std::filesystem::file_time_type time;
            std::uintmax_t size;
        };
        std::vector<Entry> entries;
        std::uintmax_t total = 0;
        std::error_code ec;
        const auto now = std::filesystem::file_time_type::clock::now();
        for (std::filesystem::directory_iterator i(config.diskCachePath, ec), end; !ec && i != end;
             i.increment(ec)) {
            std::error_code entryError;
            if (!i->is_regular_file(entryError))
                continue;
            const auto& path = i->path();
            const auto ext = path.extension();
            const auto time = i->last_write_time(entryError);
            const auto size = i->file_size(entryError);
            if (entryError)
                continue;
            // Temporary files abandoned by a crashed writer.
            if (ext == ".tmp") {
                if (now - time > std::chrono::hours(1))
                    std::filesystem::remove(path, entryError);
                continue;
            }
            if (ext != ".cysc" && ext != ".includes")
                continue;
            entries.push_back({path, time, size});
            total += size;
        }
        if (total <= config.diskCacheBytes)
            return;
        std::sort(entries.begin(), entries.end(),
                  [](const auto& a, const auto& b) { return a.time < b.time; });
        const auto target = config.diskCacheBytes - config.diskCacheBytes / 10;
        for (const auto& entry : entries) {
            if (total <= target)
                break;
            std::error_code removeError;
            if (std::filesystem::remove(entry.path, removeError))
                total -= entry.size;
        }
    }
    void afterDiskWrite() {
        if (diskWrites++ % 32 == 0)
            trimDisk();
    }
    explicit Impl(const ConverterConfig& c)
        : config(c), shardCount(c.memoryCacheEntries ? std::min<std::size_t>(16, c.memoryCacheEntries) : 16) {
    }
    std::filesystem::path diskPath(const std::string& k) const {
        return std::filesystem::path(config.diskCachePath) / (hex(XXH64(k)) + hex(XXH64(k, p3)) + ".cysc");
    }
    bool diskGet(const std::string& k, ConvertResult& r) {
        if (config.diskCachePath.empty())
            return false;
        std::ifstream f(diskPath(k), std::ios::binary);
        if (!f)
            return false;
        std::string key, src, spv, dis, diags;
        if (!readString(f, key) || key != k || !readString(f, src) || !readString(f, spv) || spv.size() % 4 ||
            !readString(f, dis) || !readString(f, diags))
            return false;
        std::uint64_t checksum = 0;
        f.read(reinterpret_cast<char*>(&checksum), 8);
        if (!f || checksum != XXH64(src + spv + dis + diags))
            return false;
        r = {};
        r.targetSource = std::move(src);
        r.spirv.resize(spv.size() / 4);
        std::memcpy(r.spirv.data(), spv.data(), spv.size());
        r.spirvDisassembly = std::move(dis);
        ConvertOptions o;
        o.vulkanVersion = VulkanVersion::V1_4;
        if (!ProcessSpirv(r.spirv, o, nullptr, r.diagnostics))
            return false;
        MetadataReader metadata(diags);
        metadata(r.reflection, r.diagnostics, r.stats.emissionBackend);
        if (!metadata.okay || HasErrors(r.diagnostics))
            return false;
        r.success = true;
        r.stats.spirvBytes = r.spirv.size() * 4;
        std::error_code ec;
        std::filesystem::last_write_time(diskPath(k), std::filesystem::file_time_type::clock::now(), ec);
        return true;
    }
    void diskPut(const std::string& k, const ConvertResult& r) {
        if (config.diskCachePath.empty())
            return;
        std::error_code ec;
        std::filesystem::create_directories(config.diskCachePath, ec);
        if (ec)
            return;
        auto path = diskPath(k);
        auto tmp = path;
        static std::atomic<std::uint64_t> nonce{0};
        tmp += "." + hex(XXH64(std::to_string(std::hash<std::thread::id>{}(std::this_thread::get_id())))) +
               "." + std::to_string(nonce++) + ".tmp";
        std::ofstream f(tmp, std::ios::binary | std::ios::trunc);
        if (!f)
            return;
        std::string spv(reinterpret_cast<const char*>(r.spirv.data()), r.spirv.size() * 4);
        MetadataWriter metadata;
        metadata(r.reflection, r.diagnostics, r.stats.emissionBackend);
        const auto diags = metadata.stream.str();
        writeString(f, k);
        writeString(f, r.targetSource);
        writeString(f, spv);
        writeString(f, r.spirvDisassembly);
        writeString(f, diags);
        auto checksum = XXH64(r.targetSource + spv + r.spirvDisassembly + diags);
        f.write(reinterpret_cast<const char*>(&checksum), 8);
        f.close();
        if (f)
            std::filesystem::rename(tmp, path, ec);
        if (ec || !f)
            std::filesystem::remove(tmp, ec);
        else
            afterDiskWrite();
    }
};
HashCache::HashCache(const ConverterConfig& c) : impl_(std::make_unique<Impl>(c)) {}
HashCache::~HashCache() = default;
bool HashCache::GetDependencies(const std::string& k, std::vector<IncludeRequest>& dependencies) {
    if (impl_->config.diskCachePath.empty())
        return false;
    try {
        auto path = impl_->diskPath(k);
        path.replace_extension(".includes");
        std::ifstream f(path, std::ios::binary);
        std::string key, data;
        std::uint64_t checksum = 0;
        if (!readString(f, key) || key != k || !readString(f, data))
            return false;
        f.read(reinterpret_cast<char*>(&checksum), 8);
        if (!f || checksum != XXH64(data))
            return false;
        MetadataReader metadata(data);
        std::vector<IncludeRequest> value;
        metadata(value);
        if (!metadata.okay)
            return false;
        dependencies = std::move(value);
        return true;
    } catch (const std::exception&) {
        return false;
    }
}
void HashCache::PutDependencies(const std::string& k, const std::vector<IncludeRequest>& dependencies) {
    if (impl_->config.diskCachePath.empty())
        return;
    try {
        std::error_code ec;
        std::filesystem::create_directories(impl_->config.diskCachePath, ec);
        if (ec)
            return;
        auto path = impl_->diskPath(k);
        path.replace_extension(".includes");
        auto tmp = path;
        static std::atomic<std::uint64_t> nonce{0};
        tmp += "." + hex(XXH64(std::to_string(std::hash<std::thread::id>{}(std::this_thread::get_id())))) +
               "." + std::to_string(nonce++) + ".tmp";
        MetadataWriter metadata;
        metadata(dependencies);
        auto data = metadata.stream.str();
        std::ofstream f(tmp, std::ios::binary | std::ios::trunc);
        if (!f)
            return;
        writeString(f, k);
        writeString(f, data);
        auto checksum = XXH64(data);
        f.write(reinterpret_cast<const char*>(&checksum), 8);
        f.close();
        if (f)
            std::filesystem::rename(tmp, path, ec);
        if (ec || !f)
            std::filesystem::remove(tmp, ec);
        else
            impl_->afterDiskWrite();
    } catch (const std::exception&) {
    }
}
bool HashCache::Get(const std::string& k, ConvertResult& r) {
    auto& sh = impl_->shards[XXH64(k) % impl_->shardCount];
    bool found = false;
    {
        std::shared_lock lock(sh.mutex);
        auto i = sh.map.find(k);
        if (i != sh.map.end()) {
            r = i->second->result;
            found = true;
        }
    }
    if (found) {
        // Updating recency is best-effort under contention; result copies use shared locks.
        std::unique_lock lock(sh.mutex, std::try_to_lock);
        if (lock.owns_lock())
            if (auto i = sh.map.find(k); i != sh.map.end())
                sh.lru.splice(sh.lru.begin(), sh.lru, i->second);
        ++impl_->hits;
        return true;
    }
    try {
        if (impl_->diskGet(k, r)) {
            // Promote to memory so later hits skip the file read and SPIR-V revalidation.
            impl_->memoryPut(k, r);
            r.stats.diskCacheHit = true;
            ++impl_->hits;
            return true;
        }
    } catch (const std::exception&) {
    }
    r = {}; // A damaged/obsolete disk entry is a miss, never a shader failure.
    ++impl_->misses;
    return false;
}
void HashCache::Put(const std::string& k, const ConvertResult& r) {
    if (!r.success)
        return;
    impl_->memoryPut(k, r);
    try {
        impl_->diskPut(k, r);
    } catch (const std::exception&) {
    }
}
void HashCache::Clear() {
    for (auto& sh : impl_->shards) {
        std::unique_lock lock(sh.mutex);
        sh.map.clear();
        sh.lru.clear();
        sh.bytes = 0;
    }
    impl_->hits = 0;
    impl_->misses = 0;
}
CacheStats HashCache::Stats() const {
    CacheStats r{impl_->hits.load(), impl_->misses.load(), 0, 0};
    for (const auto& sh : impl_->shards) {
        std::shared_lock lock(sh.mutex);
        r.entries += sh.map.size();
        r.bytes += sh.bytes;
    }
    return r;
}
} // namespace CyShaderConverter::detail
