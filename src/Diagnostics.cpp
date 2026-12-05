#include "Internal.h"
#include "SlangSynthesizer/Lexer.h"
#include <algorithm>
#include <atomic>
#include <charconv>
#include <filesystem>
#include <functional>
#include <set>
#include <sstream>
#include <stdexcept>

namespace CyShaderConverter::detail {
void Error(std::vector<Diagnostic>& d, std::string m, std::string_view tag, const ConvertOptions& o) {
    d.push_back({DiagnosticSeverity::Error, std::move(m), o.sourceName, 0, 0, std::string(tag)});
}
bool HasErrors(const std::vector<Diagnostic>& d) {
    return std::any_of(d.begin(), d.end(),
                       [](const auto& a) { return a.severity == DiagnosticSeverity::Error; });
}
void ParseDiagnostics(std::string_view log, std::string_view tag, const ConvertOptions& o,
                      std::vector<Diagnostic>& d) {
    while (!log.empty()) {
        const auto end = log.find('\n');
        auto line = log.substr(0, end);
        if (end == std::string_view::npos)
            log = {};
        else
            log.remove_prefix(end + 1);
        if (line.empty() || line == "\r")
            continue;
        Diagnostic diag;
        diag.message = line;
        diag.file = o.sourceName;
        diag.stageTag = tag;
        auto severity = [](std::string_view header) {
            while (!header.empty() && (header.front() == ' ' || header.front() == '\t'))
                header.remove_prefix(1);
            if (header.starts_with("abort compilation: "))
                header.remove_prefix(19);
            if (header.starts_with("fatal "))
                header.remove_prefix(6);
            auto keyword = [&](std::string_view word) {
                return header.starts_with(word) &&
                       (header.size() == word.size() || header[word.size()] == '[' ||
                        header[word.size()] == ':' || header[word.size()] == ' ');
            };
            if (keyword("error") || keyword("ERROR"))
                return DiagnosticSeverity::Error;
            if (keyword("warning") || keyword("WARNING"))
                return DiagnosticSeverity::Warning;
            return DiagnosticSeverity::Note;
        };
        diag.severity = severity(line);
        // Slang: path(line[, column]): ... . glslang: ERROR: path:line[:column]: ...
        const auto locationEnd = line.find("):");
        auto paren = locationEnd == line.npos ? line.npos : line.rfind('(', locationEnd);
        if (paren != line.npos && paren + 1 < line.size() &&
            std::isdigit(static_cast<unsigned char>(line[paren + 1]))) {
            diag.file = line.substr(0, paren);
            const char* b = line.data() + paren + 1;
            auto r = std::from_chars(b, line.data() + line.size(), diag.line);
            if (r.ptr != line.data() + line.size() && *r.ptr == ',') {
                b = r.ptr + 1;
                while (b < line.data() + line.size() && *b == ' ')
                    ++b;
                std::from_chars(b, line.data() + line.size(), diag.column);
            }
            auto close = line.find("):", paren);
            if (diag.severity == DiagnosticSeverity::Note && close != line.npos)
                diag.severity = severity(line.substr(close + 2));
        } else {
            for (std::size_t p = 0; p + 1 < line.size(); ++p)
                if (line[p] == ':' && std::isdigit(static_cast<unsigned char>(line[p + 1]))) {
                    auto r = std::from_chars(line.data() + p + 1, line.data() + line.size(), diag.line);
                    if (r.ptr < line.data() + line.size() && *r.ptr == ':') {
                        auto start = line.starts_with("ERROR: ")     ? 7u
                                     : line.starts_with("WARNING: ") ? 9u
                                                                     : 0u;
                        diag.file = line.substr(start, p - start);
                        std::from_chars(r.ptr + 1, line.data() + line.size(), diag.column);
                        break;
                    }
                }
        }
        if (diag.severity == DiagnosticSeverity::Note && diag.line > 0) {
            for (auto i = d.rbegin(); i != d.rend(); ++i)
                if (i->severity != DiagnosticSeverity::Note) {
                    if (i->line == 0) {
                        i->line = diag.line;
                        i->column = diag.column;
                        i->file = diag.file;
                    }
                    break;
                }
        }
        d.push_back(std::move(diag));
    }
}
std::string_view StageName(ShaderStage s) {
    switch (s) {
    case ShaderStage::Vertex:
        return "vertex";
    case ShaderStage::Fragment:
        return "fragment";
    case ShaderStage::Compute:
        return "compute";
    case ShaderStage::Geometry:
        return "geometry";
    case ShaderStage::TessControl:
        return "hull";
    case ShaderStage::TessEvaluation:
        return "domain";
    case ShaderStage::Mesh:
        return "mesh";
    case ShaderStage::Task:
        return "amplification";
    case ShaderStage::RayGen:
        return "raygeneration";
    case ShaderStage::Intersection:
        return "intersection";
    case ShaderStage::AnyHit:
        return "anyhit";
    case ShaderStage::ClosestHit:
        return "closesthit";
    case ShaderStage::Miss:
        return "miss";
    case ShaderStage::Callable:
        return "callable";
    default:
        return "unknown";
    }
}
std::string LowerExtension(std::string_view filename) {
    auto ext = std::filesystem::path(filename).extension().string();
    for (auto& c : ext)
        c = static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
    return ext;
}
void ValidateDefines(const ConvertOptions& o) {
    for (const auto& d : o.defines) {
        const bool identifier =
            !d.name.empty() && (std::isalpha(static_cast<unsigned char>(d.name[0])) || d.name[0] == '_') &&
            std::all_of(d.name.begin(), d.name.end(),
                        [](char c) { return std::isalnum(static_cast<unsigned char>(c)) || c == '_'; });
        if (!identifier)
            throw std::runtime_error("Invalid macro name: '" + d.name + "'");
        if (d.value.find_first_of(std::string_view("\r\n\0", 3)) != std::string::npos)
            throw std::runtime_error("Macro value of '" + d.name + "' must be a single line");
    }
}
ShaderStage ResolveStage(std::string_view s, const ConvertOptions& o) {
    if (o.stage != ShaderStage::Auto)
        return o.stage;
    auto ext = LowerExtension(o.sourceName);
    if (ext == ".glsl" || ext == ".hlsl" || ext == ".slang")
        ext = LowerExtension(std::filesystem::path(o.sourceName).stem().string());
    for (const auto& [suffix, stage] : std::initializer_list<std::pair<std::string_view, ShaderStage>>{
             {".vert", ShaderStage::Vertex},
             {".frag", ShaderStage::Fragment},
             {".comp", ShaderStage::Compute},
             {".geom", ShaderStage::Geometry},
             {".tesc", ShaderStage::TessControl},
             {".tese", ShaderStage::TessEvaluation},
             {".mesh", ShaderStage::Mesh},
             {".task", ShaderStage::Task},
             {".rgen", ShaderStage::RayGen},
             {".rint", ShaderStage::Intersection},
             {".rahit", ShaderStage::AnyHit},
             {".rchit", ShaderStage::ClosestHit},
             {".rmiss", ShaderStage::Miss},
             {".rcall", ShaderStage::Callable}})
        if (ext == suffix)
            return stage;
    // Every stage name accepted by Slang/HLSL `[shader("...")]`, including aliases.
    static const std::initializer_list<std::pair<std::string_view, ShaderStage>> attributeNames = {
        {"\"vertex\"", ShaderStage::Vertex},
        {"\"fragment\"", ShaderStage::Fragment},
        {"\"pixel\"", ShaderStage::Fragment},
        {"\"compute\"", ShaderStage::Compute},
        {"\"geometry\"", ShaderStage::Geometry},
        {"\"hull\"", ShaderStage::TessControl},
        {"\"domain\"", ShaderStage::TessEvaluation},
        {"\"mesh\"", ShaderStage::Mesh},
        {"\"amplification\"", ShaderStage::Task},
        {"\"task\"", ShaderStage::Task},
        {"\"raygeneration\"", ShaderStage::RayGen},
        {"\"intersection\"", ShaderStage::Intersection},
        {"\"anyhit\"", ShaderStage::AnyHit},
        {"\"closesthit\"", ShaderStage::ClosestHit},
        {"\"miss\"", ShaderStage::Miss},
        {"\"callable\"", ShaderStage::Callable}};
    auto ts = Tokens(s);
    // Attribute order must not turn a mesh/task entry with numthreads into compute.
    // In a multi-entry module only attributes on the requested definition apply.
    for (std::size_t i = 0; i + 2 < ts.size(); ++i)
        if (ts[i].Text(s) == "shader") {
            const auto name = ts[i + 2].Text(s);
            bool selected = false;
            for (std::size_t j = i + 3; j + 1 < ts.size(); ++j) {
                auto word = ts[j].Text(s);
                if (word == "{" || word == ";" || word == "}")
                    break;
                selected |= word == o.entryPoint && ts[j + 1].Text(s) == "(";
            }
            if (selected)
                for (const auto& [quoted, stage] : attributeNames)
                    if (name == quoted)
                        return stage;
        }
    // Mesh/task shaders also declare numthreads/local_size: recognize them first.
    bool vertex = false, compute = false, geometry = false;
    for (std::size_t i = 0; i < ts.size(); ++i) {
        auto t = ts[i].Text(s);
        if (t == "outputtopology" || t == "SetMeshOutputCounts" || t == "SetMeshOutputsEXT")
            return ShaderStage::Mesh;
        if (t == "DispatchMesh" || t == "EmitMeshTasksEXT")
            return ShaderStage::Task;
        if (t == "numthreads" || t == "local_size_x")
            compute = true;
        if (t == "maxvertexcount")
            geometry = true;
        if (t == "gl_Position" || t == "SV_Position")
            vertex = true;
        if (!compute && !geometry && (t == "SV_Target" || t == "SV_Target0" || t == "gl_FragCoord"))
            return ShaderStage::Fragment;
    }
    if (compute)
        return ShaderStage::Compute;
    if (geometry)
        return ShaderStage::Geometry;
    return vertex ? ShaderStage::Vertex : ShaderStage::Auto;
}
} // namespace CyShaderConverter::detail
