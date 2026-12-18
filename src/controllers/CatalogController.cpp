#include "ApiContext.h"

#include "../core/Errors.h"
#include "../core/Util.h"

void registerCatalogRoutes(Router& router, ApiContext& ctx) {
    // ---- categories ----
    addApi(router, ctx, "GET", "/api/categories", "categories.view",
           [](ApiContext& c, const AuthUser&, HttpRequest&, HttpResponse& res) {
               Json arr = Json::array();
               for (const auto& cat : c.catalogService.categories()) arr.push(toJson(cat));
               Json types = Json::array();
               for (const auto& t : CatalogService::inventoryTypes()) {
                   Json item = Json::object();
                   item["code"] = t.first;
                   item["label"] = t.second;
                   types.push(item);
               }
               Json j = Json::object();
               j["categories"] = arr;
               j["inventory_types"] = types;
               res.json(j);
           });

    addApi(router, ctx, "POST", "/api/categories", "categories.manage",
           [](ApiContext& c, const AuthUser&, HttpRequest& req, HttpResponse& res) {
               res.json(toJson(c.catalogService.createCategory(c.imageBody(req, "categories"))), 201);
           });

    // Category picture: same checks as product images (shared upload service).
    addApi(router, ctx, "POST", "/api/categories/uploads", "categories.manage",
           [](ApiContext& c, const AuthUser&, HttpRequest& req, HttpResponse& res) {
               Json j = Json::object();
               j["path"] = c.uploadPreview(req, "categories");
               res.json(j, 201);
           });

    addApi(router, ctx, "PUT", "/api/categories/:id", "categories.manage",
           [](ApiContext& c, const AuthUser&, HttpRequest& req, HttpResponse& res) {
               res.json(toJson(c.catalogService.updateCategory(idParam(req), c.imageBody(req, "categories", idParam(req)))));
           });

    addApi(router, ctx, "DELETE", "/api/categories/:id", "categories.manage",
           [](ApiContext& c, const AuthUser& user, HttpRequest& req, HttpResponse& res) {
               c.credentials.confirmPin(user.id, requestBody(req).at("pin").str());
               c.catalogService.deleteCategory(idParam(req), user.id);
               Json j = Json::object();
               j["ok"] = true;
               res.json(j);
           });

    // ---- subcategories (read through GET /api/categories) ----
    addApi(router, ctx, "POST", "/api/categories/:id/subcategories", "categories.manage",
           [](ApiContext& c, const AuthUser&, HttpRequest& req, HttpResponse& res) {
               res.json(toJson(c.catalogService.createSubcategory(idParam(req), requestBody(req))), 201);
           });

    addApi(router, ctx, "PUT", "/api/subcategories/:id", "categories.manage",
           [](ApiContext& c, const AuthUser&, HttpRequest& req, HttpResponse& res) {
               res.json(toJson(c.catalogService.updateSubcategory(idParam(req), requestBody(req))));
           });

    addApi(router, ctx, "DELETE", "/api/subcategories/:id", "categories.manage",
           [](ApiContext& c, const AuthUser& user, HttpRequest& req, HttpResponse& res) {
               c.credentials.confirmPin(user.id, requestBody(req).at("pin").str());
               c.catalogService.deleteSubcategory(idParam(req), user.id);
               Json j = Json::object();
               j["ok"] = true;
               res.json(j);
           });

    // ---- suppliers ----
    addApi(router, ctx, "GET", "/api/suppliers", "suppliers.view",
           [](ApiContext& c, const AuthUser&, HttpRequest& req, HttpResponse& res) {
               Json arr = Json::array();
               ListPage page;
               readPage(req, page);
               for (const auto& s : c.catalogService.suppliers(req.queryValue("search"), req.queryValue("status"), &page))
                   arr.push(toJson(s));
               Json j = Json::object();
               j["suppliers"] = arr;
               addPage(j, page);
               res.json(j);
           });

    addApi(router, ctx, "GET", "/api/suppliers/:id", "suppliers.view",
           [](ApiContext& c, const AuthUser& user, HttpRequest& req, HttpResponse& res) {
               long long id = idParam(req);
               Json j = toJson(c.catalogService.supplier(id));

               ProductFilter f;
               f.supplierId = id;
               f.status = "active";
               Json items = Json::array();
               for (const auto& p : c.inventory.list(f)) items.push(toJson(p, user.can("inventory.manage")));
               j["products"] = items;
               Json deliveries = Json::array();
               for (const auto& m : c.inventory.supplierDeliveries(id)) deliveries.push(toJson(m));
               j["deliveries"] = deliveries;
               res.json(j);
           });

    addApi(router, ctx, "POST", "/api/suppliers", "suppliers.manage",
           [](ApiContext& c, const AuthUser&, HttpRequest& req, HttpResponse& res) {
               res.json(toJson(c.catalogService.createSupplier(c.imageBody(req, "suppliers"))), 201);
           });

    // Supplier picture: same checks as product images (shared upload service).
    addApi(router, ctx, "POST", "/api/suppliers/uploads", "suppliers.manage",
           [](ApiContext& c, const AuthUser&, HttpRequest& req, HttpResponse& res) {
               Json j = Json::object();
               j["path"] = c.uploadPreview(req, "suppliers");
               res.json(j, 201);
           });

    addApi(router, ctx, "PUT", "/api/suppliers/:id", "suppliers.manage",
           [](ApiContext& c, const AuthUser&, HttpRequest& req, HttpResponse& res) {
               res.json(toJson(c.catalogService.updateSupplier(idParam(req), c.imageBody(req, "suppliers", idParam(req)))));
           });

    addApi(router, ctx, "DELETE", "/api/suppliers/:id", "suppliers.manage",
           [](ApiContext& c, const AuthUser& user, HttpRequest& req, HttpResponse& res) {
               c.credentials.confirmPin(user.id, requestBody(req).at("pin").str());
               c.catalogService.deleteSupplier(idParam(req), user.id);
               Json j = Json::object();
               j["ok"] = true;
               res.json(j);
           });
}
