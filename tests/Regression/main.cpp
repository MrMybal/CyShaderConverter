#include "../Test.h"
using namespace CyShaderConverter;
int main(int argc, char** argv) {
    try {
        require(argc == 2, "Corpus file required");
        auto available = ShaderConverter::Backends();
        if (!(available.slang && available.glslang && available.spirvCross && available.spirvTools)) {
            std::cout << "Backend integration corpus unavailable in this modular build\n";
            return 0;
        }
        ShaderConverter c;
        std::string file = argv[1];
        auto source = corpus(file);
        ConvertOptions o;
        o.sourceLanguage = ShaderConverter::DetectLanguage(source, file);
        o.sourceName = file;
        o.targetLanguage = ShaderLanguage::Spirv;
        o.emitSpirv = true;
        o.hlslTarget = HlslShaderModel::SM6_6;
        auto original = c.Convert(source, o);
        success(original, "Source corpus " + file);
        for (auto target : {ShaderLanguage::Glsl, ShaderLanguage::Hlsl, ShaderLanguage::Slang}) {
            o.targetLanguage = target;
            auto converted = c.Convert(source, o);
            success(converted, file + " -> " + std::to_string(int(target)));
            ConvertOptions back = o;
            back.sourceLanguage = target;
            back.stage = original.reflection.entryPoints[0].stage;
            back.targetLanguage = ShaderLanguage::Spirv;
            back.sourceName = "roundtrip.shader";
            auto recompiled = c.Convert(converted.targetSource, back);
            success(recompiled, "Recompiled corpus " + file);
            std::string reason;
            require(original.reflection.InterfaceEquivalent(recompiled.reflection, &reason),
                    file + " interface mismatch target " + std::to_string(int(target)) + ": " + reason +
                        "\nSOURCE " + original.reflection.ToJson() + "\nOUTPUT " +
                        recompiled.reflection.ToJson() + "\n" + converted.targetSource);
        }
        std::cout << file << " verified interfaces PASS\n";
        return 0;
    } catch (const std::exception& e) {
        std::cerr << e.what() << '\n';
        return 1;
    }
}
