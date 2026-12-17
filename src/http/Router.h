#pragma once

#include <string>
#include <vector>

#include "HttpTypes.h"

// Matches "/api/products/:id" style patterns. First registered match wins.
class Router {
public:
    void add(const std::string& method, const std::string& pattern, HttpHandler handler);

    // Returns false when nothing matched. Sets 405 if the path exists for another method.
    bool dispatch(HttpRequest& req, HttpResponse& res) const;

private:
    struct Route {
        std::string method;
        std::vector<std::string> segments;
        HttpHandler handler;
    };
    std::vector<Route> routes_;
};
