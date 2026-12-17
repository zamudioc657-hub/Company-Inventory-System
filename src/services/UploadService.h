#pragma once

#include <string>

#include "../config/AppConfig.h"

// The one place that accepts picture uploads (product images, member photos, later logos).
namespace uploads {

// ".png", ".jpg", ".gif" or ".webp" from the first bytes of the file, "" if it is not one of them.
// The file name and type sent by the browser are never trusted.
std::string imageExtension(const std::string& data);

// Decodes base64 picture data, checks size and type, stores it under a random name in
// data/uploads and returns the path to keep in the database ("uploads/<name>").
std::string saveImage(const AppConfig& config, const std::string& base64Data);

// A stored picture path must stay inside uploads/ (or the bundled assets/).
bool pathOk(const std::string& path);

}  // namespace uploads
