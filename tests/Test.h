#pragma once
#include <CyShaderConverter/Converter.h>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <iterator>
#include <stdexcept>
inline void require(bool b, const std::string& msg) {
    if (!b)
        throw std::runtime_error(msg);
}
inline std::string corpus(const std::string& file) {
    std::ifstream f(std::filesystem::path(CYSC_CORPUS) / file, std::ios::binary);
    require(!!f, "Corpus not found: " + file);
    return {std::istreambuf_iterator<char>(f), {}};
}
inline void success(const CyShaderConverter::ConvertResult& r, const std::string& context) {
    if (r.success)
        return;
    std::string log = context;
    for (const auto& d : r.diagnostics)
        log += '\n' + d.stageTag + ": " + d.message;
    if (!r.targetSource.empty())
        log += "\nOUTPUT:\n" + r.targetSource;
    throw std::runtime_error(log);
}
