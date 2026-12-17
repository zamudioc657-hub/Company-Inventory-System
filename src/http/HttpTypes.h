#pragma once

#include <functional>
#include <map>
#include <string>
#include <vector>

#include "../core/Json.h"

struct HttpRequest {
    std::string method;
    std::string path;   // without query string, already url-decoded
    std::string query;  // raw query string
    std::string body;
    std::map<std::string, std::string> headers;  // lower-case names
    std::map<std::string, std::string> params;   // route parameters, e.g. :id
    std::map<std::string, std::string> cookies;

    std::string header(const std::string& name) const {
        auto it = headers.find(name);
        return it == headers.end() ? "" : it->second;
    }
    std::string queryValue(const std::string& key, const std::string& fallback = "") const;
};

struct HttpResponse {
    int status = 200;
    std::string contentType = "application/json; charset=utf-8";
    std::string body;
    std::vector<std::pair<std::string, std::string>> headers;

    void json(const Json& j, int code = 200) {
        status = code;
        contentType = "application/json; charset=utf-8";
        body = j.dump();
    }
    void error(int code, const std::string& message) {
        Json j = Json::object();
        j["error"] = message;
        json(j, code);
    }
    void addHeader(const std::string& name, const std::string& value) { headers.emplace_back(name, value); }
};

using HttpHandler = std::function<void(HttpRequest&, HttpResponse&)>;
