#include "Pdf.h"

#include <algorithm>
#include <cstdio>

namespace pdf {
namespace {

const size_t kLinesPerPage = 68;

// UTF-8 to an escaped PDF string in Latin-1.
std::string literal(const std::string& in) {
    std::string out;
    size_t count = 0;
    for (size_t i = 0; i < in.size() && count < kColumns; ++count) {
        unsigned char c = static_cast<unsigned char>(in[i]);
        unsigned code = c;
        size_t len = c < 0x80 ? 1 : (c >> 5) == 6 ? 2 : (c >> 4) == 14 ? 3 : 4;
        if (len == 2 && i + 1 < in.size()) code = ((c & 0x1F) << 6) | (static_cast<unsigned char>(in[i + 1]) & 0x3F);
        else if (len > 2) code = 0x100;
        i += len;
        char ch = code < 0x20 ? ' ' : code > 0xFF ? '?' : static_cast<char>(code);
        if (ch == '(' || ch == ')' || ch == '\\') out += '\\';
        out += ch;
    }
    return out;
}

}  // namespace

std::string textDocument(const std::vector<Line>& lines) {
    size_t pages = std::max<size_t>(1, (lines.size() + kLinesPerPage - 1) / kLinesPerPage);

    // objects: 1 catalog, 2 page tree, 3 and 4 fonts, then a page and its content for each page
    std::vector<std::string> objects;
    objects.push_back("<< /Type /Catalog /Pages 2 0 R >>");
    std::string kids;
    for (size_t p = 0; p < pages; ++p) kids += std::to_string(5 + p * 2) + " 0 R ";
    objects.push_back("<< /Type /Pages /Count " + std::to_string(pages) + " /Kids [" + kids + "] >>");
    for (const char* font : {"Courier", "Courier-Bold"})
        objects.push_back(std::string("<< /Type /Font /Subtype /Type1 /Encoding /WinAnsiEncoding /BaseFont /") + font + " >>");

    for (size_t p = 0; p < pages; ++p) {
        std::string body = "BT 11 TL 40 802 Td\n";
        for (size_t i = p * kLinesPerPage; i < lines.size() && i < (p + 1) * kLinesPerPage; ++i)
            body += std::string(lines[i].bold ? "/F2" : "/F1") + " 8.5 Tf (" + literal(lines[i].text) + ") Tj T*\n";
        body += "/F1 7.5 Tf (Page " + std::to_string(p + 1) + " of " + std::to_string(pages) + ") Tj ET";
        objects.push_back(
            "<< /Type /Page /Parent 2 0 R /MediaBox [0 0 595 842] /Resources << /Font << /F1 3 0 R /F2 4 0 R >> >> "
            "/Contents " + std::to_string(6 + p * 2) + " 0 R >>");
        objects.push_back("<< /Length " + std::to_string(body.size()) + " >>\nstream\n" + body + "\nendstream");
    }

    std::string out = "%PDF-1.4\n";
    std::vector<size_t> offsets;
    for (size_t i = 0; i < objects.size(); ++i) {
        offsets.push_back(out.size());
        out += std::to_string(i + 1) + " 0 obj\n" + objects[i] + "\nendobj\n";
    }
    size_t xref = out.size();
    out += "xref\n0 " + std::to_string(objects.size() + 1) + "\n0000000000 65535 f \n";
    for (size_t offset : offsets) {
        char entry[24];
        std::snprintf(entry, sizeof(entry), "%010zu 00000 n \n", offset);
        out += entry;
    }
    out += "trailer\n<< /Size " + std::to_string(objects.size() + 1) + " /Root 1 0 R >>\nstartxref\n" +
           std::to_string(xref) + "\n%%EOF\n";
    return out;
}

}  // namespace pdf
