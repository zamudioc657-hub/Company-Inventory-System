#include "ApiContext.h"

#include <filesystem>

#include "../core/Errors.h"
#include "../core/Util.h"
#include "../services/UploadService.h"

namespace {

ProductFilter filterFromQuery(const HttpRequest& req, const AuthUser& user) {
    ProductFilter f;
    f.search = util::trim(req.queryValue("search"));
    f.categoryId = util::parseInt(req.queryValue("category_id"), 0);
    f.subcategoryId = util::parseInt(req.queryValue("subcategory_id"), 0);
    std::string type = req.queryValue("inventory_type");
    for (const auto& t : CatalogService::inventoryTypes())
        if (t.first == type) f.inventoryType = type;  // anything else is ignored
    f.supplierId = util::parseInt(req.queryValue("supplier_id"), 0);
    f.stock = req.queryValue("stock");
    f.sortBy = req.queryValue("sort", "name");
    f.descending = req.queryValue("dir") == "desc";

    // archived products are only for people who manage the inventory
    std::string status = req.queryValue("status", "active");
    f.status = user.can("inventory.manage") && (status == "archived" || status == "all") ? status : "active";
    return f;
}

}  // namespace

void registerInventoryRoutes(Router& router, ApiContext& ctx) {
    addApi(router, ctx, "GET", "/api/products", "inventory.view",
           [](ApiContext& c, const AuthUser& user, HttpRequest& req, HttpResponse& res) {
               bool cost = user.can("inventory.manage");
               Json arr = Json::array();
               for (const auto& p : c.inventory.list(filterFromQuery(req, user))) arr.push(toJson(p, cost));
               Json j = Json::object();
               j["count"] = static_cast<long long>(arr.size());
               j["products"] = arr;
               res.json(j);
           });

    addApi(router, ctx, "GET", "/api/products/:id", "inventory.view",
           [](ApiContext& c, const AuthUser& user, HttpRequest& req, HttpResponse& res) {
               long long id = idParam(req);
               bool manage = user.can("inventory.manage");
               Product p = c.inventory.get(id);
               if (p.status == "archived" && !manage) throw notFound("Product not found.");

               Json j = toJson(p, manage);
               if (manage || user.can("stock.adjust")) {
                   Json moves = Json::array();
                   for (const auto& m : c.inventory.movements(id)) moves.push(toJson(m));
                   j["movements"] = moves;
               }
               res.json(j);
           });

    addApi(router, ctx, "POST", "/api/products", "inventory.manage",
           [](ApiContext& c, const AuthUser& user, HttpRequest& req, HttpResponse& res) {
               res.json(toJson(c.inventory.create(user, requestBody(req)), true), 201);
           });

    addApi(router, ctx, "PUT", "/api/products/:id", "inventory.manage",
           [](ApiContext& c, const AuthUser& user, HttpRequest& req, HttpResponse& res) {
               res.json(toJson(c.inventory.update(user, idParam(req), requestBody(req)), true));
           });

    addApi(router, ctx, "DELETE", "/api/products/:id", "inventory.manage",
           [](ApiContext& c, const AuthUser& user, HttpRequest& req, HttpResponse& res) {
               c.credentials.confirmPin(user.id, requestBody(req).at("pin").str());
               bool deleted = c.inventory.remove(user, idParam(req));
               Json j = Json::object();
               j["deleted"] = deleted;
               j["archived"] = !deleted;
               j["message"] = deleted ? "Product deleted." : "This product has sales history, so it was archived instead of deleted.";
               res.json(j);
           });

    addApi(router, ctx, "POST", "/api/products/:id/archive", "inventory.manage",
           [](ApiContext& c, const AuthUser& user, HttpRequest& req, HttpResponse& res) {
               c.inventory.archive(user, idParam(req));
               res.json(toJson(c.inventory.get(idParam(req)), true));
           });

    addApi(router, ctx, "POST", "/api/products/:id/restore", "inventory.manage",
           [](ApiContext& c, const AuthUser& user, HttpRequest& req, HttpResponse& res) {
               c.inventory.restore(user, idParam(req));
               res.json(toJson(c.inventory.get(idParam(req)), true));
           });

    addApi(router, ctx, "POST", "/api/products/:id/adjust", "stock.adjust",
           [](ApiContext& c, const AuthUser& user, HttpRequest& req, HttpResponse& res) {
               res.json(toJson(c.inventory.adjustStock(user, idParam(req), requestBody(req)), user.can("inventory.manage")));
           });

    addApi(router, ctx, "GET", "/api/movements", "inventory.view",
           [](ApiContext& c, const AuthUser&, HttpRequest&, HttpResponse& res) {
               Json arr = Json::array();
               for (const auto& m : c.inventory.recentMovements()) arr.push(toJson(m));
               Json j = Json::object();
               j["movements"] = arr;
               res.json(j);
           });

    // Images come in as base64 inside JSON: { "data": "..." }
    addApi(router, ctx, "POST", "/api/uploads", "inventory.manage",
           [](ApiContext& c, const AuthUser&, HttpRequest& req, HttpResponse& res) {
               Json j = Json::object();
               j["path"] = uploads::saveImage(c.config, requestBody(req).at("data").str());
               res.json(j, 201);
           });
}
