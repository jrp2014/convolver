// SPDX-License-Identifier: GPL-2.0-or-later
// REL-31: the Windows installer's reader of a copied bundle's moduleinfo.json,
// with the VST3 SDK's own parser, so the installer reads the file as hosts do.
//
//   convolver-moduleinfo-reader <moduleinfo.json> <processor class ID>
//
// Status 0, with the module's version on standard output: the file names
// that class, and its version is digits in parts separated by single dots
// (0.22.68, not 1..2, .1 or 1.). Status 1: it is module information that does
// not name that class (another product's). Status 2: anything else, a file that
// cannot be read or that the SDK rejects, or a missing or malformed version.
#include "public.sdk/source/vst/moduleinfo/moduleinfoparser.h"

#include <algorithm>
#include <cctype>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <iterator>
#include <string>
#include <string_view>

namespace {

bool well_formed(std::string_view version) {
    bool digits = false;
    for (char c : version) {
        if (c == '.') {
            if (!digits) {
                return false;
            }
            digits = false;
        } else if (std::isdigit(static_cast<unsigned char>(c)) != 0) {
            digits = true;
        } else {
            return false;
        }
    }
    return digits;
}

// Hosts read a class ID's hexadecimal digits in either case.
bool same_class(std::string_view a, std::string_view b) {
    return std::equal(a.begin(), a.end(), b.begin(), b.end(), [](char x, char y) {
        return std::toupper(static_cast<unsigned char>(x)) ==
               std::toupper(static_cast<unsigned char>(y));
    });
}

int read(const std::filesystem::path& path, std::string_view class_id) {
    std::ifstream file(path, std::ios::binary);
    if (!file) {
        return 2;
    }
    const std::string text{std::istreambuf_iterator<char>(file), std::istreambuf_iterator<char>()};
    if (file.bad()) {
        return 2;
    }
    const auto info = Steinberg::ModuleInfoLib::parseJson(text, nullptr);
    if (!info) {
        return 2;
    }
    if (std::none_of(info->classes.begin(), info->classes.end(),
                     [&](const auto& entry) { return same_class(entry.cid, class_id); })) {
        return 1;
    }
    if (!well_formed(info->version)) {
        return 2;
    }
    std::cout << info->version;
    return 0;
}

} // namespace

// The wide entry point on Windows, so a path outside the ANSI code page (an
// account's own folder, for one) arrives intact.
#ifdef _WIN32
int wmain(int argc, wchar_t** argv) {
#else
int main(int argc, char** argv) {
#endif
    if (argc != 3) {
        std::cerr << "usage: convolver-moduleinfo-reader <moduleinfo.json> <processor class ID>\n";
        return 2;
    }
    try {
        // A class ID is 32 hexadecimal digits, so the narrow form is exact.
        return read(std::filesystem::path(argv[1]), std::filesystem::path(argv[2]).string());
    } catch (const std::exception&) {
        return 2;
    }
}
