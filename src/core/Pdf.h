#pragma once

#include <string>
#include <vector>

// A very small PDF writer for plain text reports: A4, fixed-width font, as many pages as needed.
// Text is UTF-8; characters outside Latin-1 are printed as '?'.
namespace pdf {

struct Line {
    std::string text;
    bool bold = false;
};

constexpr size_t kColumns = 96;  // characters that fit on one line

std::string textDocument(const std::vector<Line>& lines);

}  // namespace pdf
