#include "ApiContext.h"

#include "../core/Errors.h"

namespace {

template <typename T>
Json listJson(const char* key, const std::vector<T>& items) {
    Json arr = Json::array();
    for (const auto& i : items) arr.push(toJson(i));
    Json j = Json::object();
    j[key] = arr;
    return j;
}

}  // namespace

void registerRentalRoutes(Router& router, ApiContext& ctx) {
    addApi(router, ctx, "GET", "/api/services", "sales.create",
           [](ApiContext& c, const AuthUser&, HttpRequest&, HttpResponse& res) {
               res.json(listJson("services", c.rentalData.services()));
           });
    addApi(router, ctx, "POST", "/api/services", "inventory.manage",
           [](ApiContext& c, const AuthUser&, HttpRequest& req, HttpResponse& res) {
               res.json(toJson(c.rentalService.saveService(0, requestBody(req))), 201);
           });
    addApi(router, ctx, "PUT", "/api/services/:id", "inventory.manage",
           [](ApiContext& c, const AuthUser&, HttpRequest& req, HttpResponse& res) {
               res.json(toJson(c.rentalService.saveService(idParam(req), requestBody(req))));
           });

    addApi(router, ctx, "GET", "/api/rental-assets", "sales.create",
           [](ApiContext& c, const AuthUser&, HttpRequest&, HttpResponse& res) {
               res.json(listJson("assets", c.rentalData.assets()));
           });
    addApi(router, ctx, "POST", "/api/rental-assets", "inventory.manage",
           [](ApiContext& c, const AuthUser&, HttpRequest& req, HttpResponse& res) {
               res.json(toJson(c.rentalService.saveAsset(0, requestBody(req))), 201);
           });
    addApi(router, ctx, "PUT", "/api/rental-assets/:id", "inventory.manage",
           [](ApiContext& c, const AuthUser&, HttpRequest& req, HttpResponse& res) {
               res.json(toJson(c.rentalService.saveAsset(idParam(req), requestBody(req))));
           });

    // the list of everything customers brought, with who owns it
    addApi(router, ctx, "GET", "/api/customer-equipment", "sales.create",
           [](ApiContext& c, const AuthUser&, HttpRequest&, HttpResponse& res) {
               res.json(listJson("equipment", c.rentalData.allEquipment()));
           });
    addApi(router, ctx, "GET", "/api/members/:id/equipment", "sales.create",
           [](ApiContext& c, const AuthUser&, HttpRequest& req, HttpResponse& res) {
               res.json(listJson("equipment", c.rentalData.equipmentOf(idParam(req))));
           });
    addApi(router, ctx, "POST", "/api/members/:id/equipment", "sales.create",
           [](ApiContext& c, const AuthUser&, HttpRequest& req, HttpResponse& res) {
               res.json(toJson(c.rentalService.addEquipment(idParam(req), requestBody(req))), 201);
           });

    // deleting asks for the password again; the record goes to the Recycle Bin (not when it was sold or rented)
    addApi(router, ctx, "DELETE", "/api/services/:id", "inventory.manage",
           [](ApiContext& c, const AuthUser& user, HttpRequest& req, HttpResponse& res) {
               c.credentials.confirmPin(user.id, requestBody(req).at("pin").str());
               c.rentalService.removeService(idParam(req), user.id);
               Json j = Json::object();
               j["ok"] = true;
               res.json(j);
           });

    addApi(router, ctx, "DELETE", "/api/rental-assets/:id", "inventory.manage",
           [](ApiContext& c, const AuthUser& user, HttpRequest& req, HttpResponse& res) {
               c.credentials.confirmPin(user.id, requestBody(req).at("pin").str());
               c.rentalService.removeAsset(idParam(req), user.id);
               Json j = Json::object();
               j["ok"] = true;
               res.json(j);
           });

    addApi(router, ctx, "DELETE", "/api/customer-equipment/:id", "members.manage",
           [](ApiContext& c, const AuthUser& user, HttpRequest& req, HttpResponse& res) {
               c.credentials.confirmPin(user.id, requestBody(req).at("pin").str());
               c.rentalService.removeEquipment(idParam(req), user.id);
               Json j = Json::object();
               j["ok"] = true;
               res.json(j);
           });

    addApi(router, ctx, "PUT", "/api/customer-equipment/:id", "sales.create",
           [](ApiContext& c, const AuthUser&, HttpRequest& req, HttpResponse& res) {
               res.json(toJson(c.rentalService.updateEquipment(idParam(req), requestBody(req))));
           });

    addApi(router, ctx, "GET", "/api/rentals", "sales.create",
           [](ApiContext& c, const AuthUser&, HttpRequest& req, HttpResponse& res) {
               std::string status = req.queryValue("status");
               res.json(listJson("rentals", status == "damaged" ? c.rentalData.damaged() : c.rentalData.rentals(status == "out")));
           });
    addApi(router, ctx, "POST", "/api/rentals/:id/repaired", "inventory.manage",
           [](ApiContext& c, const AuthUser&, HttpRequest& req, HttpResponse& res) {
               res.json(toJson(c.rentalService.markRepaired(idParam(req))));
           });
    addApi(router, ctx, "POST", "/api/rentals/:id/return", "sales.create",
           [](ApiContext& c, const AuthUser& user, HttpRequest& req, HttpResponse& res) {
               res.json(toJson(c.rentalService.returnRental(idParam(req), user.id, requestBody(req))));
           });
}
