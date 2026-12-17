#include "ApiContext.h"

#include "../core/Errors.h"
#include "../repositories/RecycleBin.h"

namespace {

// The recycle bin permission opens the page; each kind of record also needs its own management permission.
void requireKind(const AuthUser& user, const std::string& entity) {
    if (!user.can(RecycleBin::permissionFor(entity))) throw forbidden("You do not have permission to handle this kind of record.");
}

Json entryJson(const RecycleEntry& e) {
    Json j = Json::object();
    j["id"] = e.id;
    j["entity"] = e.entity;
    j["label"] = e.label;
    j["detail"] = e.detail;
    j["deleted_by"] = e.deletedBy;
    j["deleted_at"] = e.deletedAt;
    return j;
}

}  // namespace

void registerRecycleRoutes(Router& router, ApiContext& ctx) {
    addApi(router, ctx, "GET", "/api/recycle-bin", "recycle.manage",
           [](ApiContext& c, const AuthUser& user, HttpRequest&, HttpResponse& res) {
               Json arr = Json::array();
               for (const auto& e : RecycleBin(c.db).list())
                   if (user.can(RecycleBin::permissionFor(e.entity))) arr.push(entryJson(e));
               Json j = Json::object();
               j["items"] = arr;
               res.json(j);
           });

    addApi(router, ctx, "POST", "/api/recycle-bin/:id/restore", "recycle.manage",
           [](ApiContext& c, const AuthUser& user, HttpRequest& req, HttpResponse& res) {
               RecycleBin bin(c.db);
               requireKind(user, bin.get(idParam(req)).entity);
               bin.restore(idParam(req));
               Json j = Json::object();
               j["ok"] = true;
               res.json(j);
           });

    // deleting for good asks for the password again
    addApi(router, ctx, "DELETE", "/api/recycle-bin/:id", "recycle.manage",
           [](ApiContext& c, const AuthUser& user, HttpRequest& req, HttpResponse& res) {
               RecycleBin bin(c.db);
               requireKind(user, bin.get(idParam(req)).entity);
               c.credentials.confirmPin(user.id, requestBody(req).at("pin").str());
               bin.purge(idParam(req));
               Json j = Json::object();
               j["ok"] = true;
               res.json(j);
           });
}
