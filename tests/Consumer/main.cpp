// This translation unit intentionally includes every installed public header.
#include <CyShaderConverter/CApi.h>
#include <CyShaderConverter/Converter.h>
#include <CyShaderConverter/Export.h>
#include <CyShaderConverter/IncludeResolver.h>
#include <CyShaderConverter/Reflection.h>
#include <CyShaderConverter/Types.h>
#include <CyShaderConverter/Version.h>
#include <iostream>

int main() {
    namespace cysc = CyShaderConverter;
    cysc::ShaderConverter converter;
    cysc::ConvertOptions options;
    options.sourceLanguage = cysc::ShaderLanguage::Glsl;
    options.targetLanguage = cysc::ShaderLanguage::Slang;
    options.stage = cysc::ShaderStage::Fragment;
    const auto result = converter.Convert(
        "#version 460\nlayout(location=0)out vec4 color;void main(){color=vec4(0.5);}", options);
    if (!result.success) {
        for (const auto& diagnostic : result.diagnostics)
            std::cerr << diagnostic.message << '\n';
        return 1;
    }
    if (result.targetSource.find("shader(\"fragment\")") == std::string::npos || cysc_backend_mask() != 15)
        return 2;
    std::cout << "Installed " << CYSHADERCONVERTER_VERSION_STRING << " C++ and C APIs PASS\n";
    return 0;
}
