// Copyright (C) 2026 Ruben
// SPDX-License-Identifier: AGPL-3.0-only

#pragma once

#include <filesystem>
#include <fstream>
#include <string>
#include <vector>

namespace gc::test {

/// The lines of a text file, without "\n" or "\r\n" terminators.
inline std::vector<std::string> readLines(const std::filesystem::path& file)
{
    std::ifstream in{file, std::ios::binary};
    std::vector<std::string> lines;
    for (std::string line; std::getline(in, line);) {
        if (line.ends_with('\r')) {
            line.pop_back();
        }
        lines.push_back(line);
    }
    return lines;
}

} // namespace gc::test
