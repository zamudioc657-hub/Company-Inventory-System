#include "UploadService.h"

#include "../core/Errors.h"
#include "../core/Util.h"

namespace uploads {

namespace {
const size_t kMaxImageBytes = 2 * 1024 * 1024;
}

std::string imageExtension(const std::string& data) {
    if (data.size() > 8 && data.compare(0, 8, "\x89PNG\r\n\x1a\n") == 0) return ".png";
    if (data.size() > 3 && static_cast<unsigned char>(data[0]) == 0xFF && static_cast<unsigned char>(data[1]) == 0xD8 &&
        static_cast<unsigned char>(data[2]) == 0xFF)
        return ".jpg";
    if (data.size() > 6 && data.compare(0, 4, "GIF8") == 0) return ".gif";
    if (data.size() > 12 && data.compare(0, 4, "RIFF") == 0 && data.compare(8, 4, "WEBP") == 0) return ".webp";
    return "";
}

std::string saveImage(const AppConfig& config, const std::string& base64Data) {
    std::string data = util::base64Decode(base64Data);
    if (data.empty()) throw badRequest("No image was received.");
    if (data.size() > kMaxImageBytes) throw badRequest("The image is larger than 2 MB.");
    std::string ext = imageExtension(data);
    if (ext.empty()) throw badRequest("Only PNG, JPG, GIF or WEBP images are accepted.");

    std::string name = util::randomHex(12) + ext;
    if (!util::writeFile(config.resolvePath("data/uploads/" + name), data))
        throw AppError(500, "The image could not be saved.");
    return "uploads/" + name;
}

bool pathOk(const std::string& p) {
    if (p.empty()) return true;
    if (p.find("..") != std::string::npos || p.find('\\') != std::string::npos) return false;
    return util::startsWith(p, "uploads/") || util::startsWith(p, "assets/");
}

}  // namespace uploads
