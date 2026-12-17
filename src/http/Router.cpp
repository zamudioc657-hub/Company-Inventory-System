#include "Router.h"

#include "../core/Util.h"

std::string HttpRequest::queryValue(const std::string& key, const std::string& fallback) const {
    auto q = util::parseQuery(query);
    auto it = q.find(key);
    return it == q.end() ? fallback : it->second;
}

namespace {

std::vector<std::string> splitPath(const std::string& path) {
    std::vector<std::string> out;
    for (const auto& s : util::split(path, '/'))
        if (!s.empty()) out.push_back(s);
    return out;
}

}  // namespace

void Router::add(const std::string& method, const std::string& pattern, HttpHandler handler) {
    routes_.push_back({method, splitPath(pattern), std::move(handler)});
}

bool Router::dispatch(HttpRequest& req, HttpResponse& res) const {
    std::vector<std::string> parts = splitPath(req.path);
    bool pathMatched = false;

    for (const auto& route : routes_) {
        if (route.segments.size() != parts.size()) continue;

        std::map<std::string, std::string> params;
        bool ok = true;
        for (size_t i = 0; i < parts.size() && ok; ++i) {
            const std::string& seg = route.segments[i];
            if (!seg.empty() && seg[0] == ':') params[seg.substr(1)] = parts[i];
            else ok = seg == parts[i];
        }
        if (!ok) continue;

        pathMatched = true;
        if (route.method != req.method) continue;
        req.params = params;
        route.handler(req, res);
        return true;
    }

    if (pathMatched) {
        res.error(405, "Method not allowed.");
        return true;
    }
    return false;
}
