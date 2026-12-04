#include "../Test.h"
#include <chrono>
#include <numeric>
using namespace CyShaderConverter;
int main() {
    try {
        auto b = ShaderConverter::Backends();
        if (!(b.slang && b.glslang && b.spirvCross && b.spirvTools)) {
            std::cout << "Measurements require all backends\n";
            return 0;
        }
        ShaderConverter c;
        ConvertOptions o;
        o.sourceLanguage = ShaderLanguage::Glsl;
        o.targetLanguage = ShaderLanguage::Slang;
        o.stage = ShaderStage::Fragment;
        auto source = corpus("pbr.frag");
        auto cold = c.Convert(source, o);
        success(cold, "Cold PBR");
        std::vector<double> warm, hits;
        for (int i = 0; i < 20; ++i) {
            c.ClearCache();
            auto r = c.Convert(source, o);
            success(r, "Warm PBR");
            warm.push_back(r.stats.durationMicroseconds);
            auto hit = c.Convert(source, o);
            require(hit.stats.cacheHit, "Benchmark cache miss");
            hits.push_back(hit.stats.durationMicroseconds);
        }
        auto average = [](const auto& v) {
            return std::accumulate(v.begin(), v.end(), 0.0) / static_cast<double>(v.size());
        };
        std::cout << "cold_us=" << cold.stats.durationMicroseconds << " warm_us=" << average(warm)
                  << " cache_hit_us=" << average(hits) << '\n';
        std::vector<BatchItem> batch;
        for (int i = 0; i < 48; ++i)
            batch.push_back({source + "\n// distinct module " + std::to_string(i), o});
        for (auto threads : {1u, 8u})
            for (int run = 0; run < 2; ++run) {
                c.ClearCache();
                auto start = std::chrono::steady_clock::now();
                auto result = c.ConvertBatch(batch, threads);
                for (const auto& r : result)
                    success(r, "Throughput");
                auto seconds =
                    std::chrono::duration<double>(std::chrono::steady_clock::now() - start).count();
                std::cout << "batch_threads=" << threads << " worker_state=" << (run ? "warm" : "cold")
                          << " shaders_per_second=" << static_cast<double>(batch.size()) / seconds << '\n';
            }
        for (auto opt : {OptLevel::None, OptLevel::Size, OptLevel::Performance}) {
            o.optimization = opt;
            o.targetLanguage = ShaderLanguage::Spirv;
            auto r = c.Convert(source, o);
            success(r, "Optimization");
            std::cout << "opt=" << int(opt) << " spirv_bytes=" << r.stats.spirvBytes << '\n';
        }
        return 0;
    } catch (const std::exception& e) {
        std::cerr << e.what() << '\n';
        return 1;
    }
}
