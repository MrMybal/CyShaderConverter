#include "../Internal.h"
#include "Edits.h"
#include <charconv>

namespace CyShaderConverter::detail {
std::string LiftGlsl(std::string_view source, const ConvertOptions& o) {
    auto ts = Tokens(source);
    std::vector<Edit> edits;
    bool fragColor = false;
    // glslang's Vulkan relaxed rules lift non-opaque uniforms into a named block.
    // Upgrade old spellings through tokens (comments, identifiers and literals remain intact).
    for (std::size_t i = 0; i < ts.size(); ++i) {
        const auto& t = ts[i];
        auto text = t.Text(source);
        if (text == "attribute")
            edits.push_back({t.offset, End(t), "in"});
        else if (text == "varying")
            edits.push_back({t.offset, End(t), o.stage == ShaderStage::Vertex ? "out" : "in"});
        else if ((text == "texture2D" || text == "textureCube") && i + 1 < ts.size() &&
                 ts[i + 1].Text(source) == "(")
            edits.push_back({t.offset, End(t), "texture"});
        else if (text == "gl_FragColor" && o.stage == ShaderStage::Fragment) {
            edits.push_back({t.offset, End(t), "_cysc_fragColor"});
            fragColor = true;
        }
    }
    // Vulkan GLSL requires at least #version 140. Use desktop 450 for an OpenGL legacy or a
    // GLSL ES input: ES precision qualifiers remain valid, and the `es` profile is dropped.
    std::size_t afterVersion = 0;
    for (std::size_t i = 0; i + 2 < ts.size(); ++i)
        if (ts[i].Text(source) == "#" && ts[i + 1].Text(source) == "version") {
            const auto text = ts[i + 2].Text(source);
            unsigned version = 0;
            std::from_chars(text.data(), text.data() + text.size(), version);
            const bool es = i + 3 < ts.size() && ts[i + 3].Text(source) == "es" &&
                            source.substr(End(ts[i + 2]), ts[i + 3].offset - End(ts[i + 2])).find('\n') ==
                                std::string_view::npos;
            if (es)
                edits.push_back({ts[i + 2].offset, End(ts[i + 3]), "450"});
            else if (version < 450)
                edits.push_back({ts[i + 2].offset, End(ts[i + 2]), "450"});
            auto line = source.find('\n', End(ts[i + 2]));
            afterVersion = line == source.npos ? source.size() : line + 1;
            break;
        }
    if (fragColor) {
        // Declarations must follow #version, which may itself follow comment lines.
        std::string declaration = "layout(location=0) out vec4 _cysc_fragColor;\n";
        if (afterVersion == source.size() && (source.empty() || source.back() != '\n'))
            declaration.insert(declaration.begin(), '\n');
        edits.push_back({afterVersion, afterVersion, std::move(declaration)});
    }
    return ApplyEdits(source, std::move(edits));
}
} // namespace CyShaderConverter::detail
