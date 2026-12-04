#include "../Internal.h"
#include "Edits.h"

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
    // Vulkan GLSL requires at least #version 140. Use 450 for an OpenGL legacy input.
    for (std::size_t i = 0; i + 2 < ts.size(); ++i)
        if (ts[i].Text(source) == "#" && ts[i + 1].Text(source) == "version") {
            auto version = ts[i + 2].Text(source);
            if (version < "450")
                edits.push_back({ts[i + 2].offset, End(ts[i + 2]), "450"});
            break;
        }
    if (fragColor) {
        auto at = source.find('\n');
        at = at == source.npos ? source.size() : at + 1;
        edits.push_back({at, at, "layout(location=0) out vec4 _cysc_fragColor;\n"});
    }
    return ApplyEdits(source, std::move(edits));
}
} // namespace CyShaderConverter::detail
