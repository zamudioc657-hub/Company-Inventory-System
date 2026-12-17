#include "ApiContext.h"

#include "../core/Errors.h"

void registerMemberRoutes(Router& router, ApiContext& ctx) {
    addApi(router, ctx, "GET", "/api/members", "members.view",
           [](ApiContext& c, const AuthUser& user, HttpRequest& req, HttpResponse& res) {
               bool details = user.can("members.manage");
               Json arr = Json::array();
               // type: members (default), "walkin" or "all"; walk-ins are the counter's business, so they need sales.create
               std::string type = req.queryValue("type", "member");
               if (type != "member" && !user.can("sales.create")) throw forbidden("You do not have permission to see walk-in customers.");
               for (const auto& m : c.memberService.list(req.queryValue("search"), req.queryValue("status"), type == "all" ? "" : type))
                   arr.push(toJson(m, details || m.customerType == "walkin"));
               Json j = Json::object();
               j["members"] = arr;
               res.json(j);
           });

    // Profile plus history. Transactions and purchases follow the same rule as the sales pages:
    // only people who may see every transaction get them.
    addApi(router, ctx, "GET", "/api/members/:id", "members.view",
           [](ApiContext& c, const AuthUser& user, HttpRequest& req, HttpResponse& res) {
               long long id = idParam(req);
               Member member = c.memberService.get(id);
               Json j = toJson(member, user.can("members.manage") || member.customerType == "walkin");

               if (user.can("members.manage")) {
                   Json events = Json::array();
                   for (const auto& e : c.memberData.membershipHistory(id)) {
                       Json item = Json::object();
                       item["event"] = e.event;
                       item["changed_at"] = e.changedAt;
                       item["changed_by"] = e.actorId;
                       item["actor"] = e.actor;
                       item["reason"] = e.reason;
                       events.push(item);
                   }
                   j["membership_history"] = events;
               }
               bool history = user.can("sales.view_all");
               Json txns = Json::array(), used = Json::array();
               if (history) {
                   for (const auto& s : c.memberService.transactions(id)) txns.push(toJson(s, false));
                   for (const auto& u : c.memberService.productsUsed(id)) used.push(toJson(u));
               }
               j["history_visible"] = history;
               j["transactions"] = txns;
               j["products_used"] = used;
               Json rented = Json::array();
               if (history)
                   for (const auto& r : c.rentalData.rentals(false, id)) rented.push(toJson(r));
               j["rentals"] = rented;
               res.json(j);
           });

    // Walk-in customers are registered at the counter, so selling staff may list and add them.
    addApi(router, ctx, "GET", "/api/walkins", "sales.create",
           [](ApiContext& c, const AuthUser&, HttpRequest& req, HttpResponse& res) {
               Json arr = Json::array();
               // counter staff check the presented ID and firearm papers, so they get the full record
               for (const auto& m : c.memberService.walkins(req.queryValue("search"), req.queryValue("status"), req.queryValue("kind", "all")))
                   arr.push(toJson(m, true));
               Json j = Json::object();
               j["walkins"] = arr;
               res.json(j);
           });

    addApi(router, ctx, "POST", "/api/walkins", "sales.create",
           [](ApiContext& c, const AuthUser& user, HttpRequest& req, HttpResponse& res) {
               res.json(toJson(c.memberService.createWalkin(c.imageBody(req, "walkins")), user.can("members.manage")), 201);
           });

    // Moves a customer to member or regular customer (never back to a new walk-in). Becoming a member is decided
    // by an admin or super admin: they only confirm, staff must type an admin's credentials. A member becoming a
    // regular customer again is for admin and super admin only, with a reason and the user's own 4-digit PIN.
    // The checks are made here, never trusted from the browser.
    addApi(router, ctx, "POST", "/api/customers/:id/type", "sales.create",
           [](ApiContext& c, const AuthUser& user, HttpRequest& req, HttpResponse& res) {
               Json body = requestBody(req);
               std::string kind = body.at("type").str();
               const bool isAdmin = user.roleCode == "admin" || user.roleCode == "super_admin";
               if (kind == "member") {
                   if (!isAdmin) c.auth.approver(body.at("approver_username").str(), body.at("approver_password").str());
               } else if (c.memberService.get(idParam(req)).customerType == "member") {
                   if (!isAdmin) throw forbidden("Only an admin or super admin can end a membership.");
                   c.credentials.confirmPin(user.id, body.at("pin").str());
               }
               res.json(toJson(c.memberService.changeType(idParam(req), kind, user.id, body.at("reason").str()), true));
           });
    addApi(router, ctx, "POST", "/api/walkins/uploads", "sales.create",
           [](ApiContext& c, const AuthUser&, HttpRequest& req, HttpResponse& res) {
               Json j = Json::object();
               j["path"] = c.uploadPreview(req, "walkins");
               res.json(j, 201);
           });

    addApi(router, ctx, "POST", "/api/members", "members.manage",
           [](ApiContext& c, const AuthUser& user, HttpRequest& req, HttpResponse& res) {
               res.json(toJson(c.memberService.create(user.id, c.imageBody(req, "members")), true), 201);
           });

    addApi(router, ctx, "PUT", "/api/members/:id", "members.manage",
           [](ApiContext& c, const AuthUser&, HttpRequest& req, HttpResponse& res) {
               res.json(toJson(c.memberService.update(idParam(req), c.imageBody(req, "members", idParam(req))), true));
           });

    addApi(router, ctx, "DELETE", "/api/members/:id", "members.manage",
           [](ApiContext& c, const AuthUser& user, HttpRequest& req, HttpResponse& res) {
               c.credentials.confirmPin(user.id, requestBody(req).at("pin").str());
               c.memberService.remove(idParam(req), user.id);
               Json j = Json::object();
               j["ok"] = true;
               res.json(j);
           });

    // Profile picture: same checks as product images (shared upload service).
    addApi(router, ctx, "POST", "/api/members/uploads", "members.manage",
           [](ApiContext& c, const AuthUser&, HttpRequest& req, HttpResponse& res) {
               Json j = Json::object();
               j["path"] = c.uploadPreview(req, "members");
               res.json(j, 201);
           });
}
