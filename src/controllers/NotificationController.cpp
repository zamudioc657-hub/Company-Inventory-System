#include "ApiContext.h"

#include "../core/Errors.h"
#include "../repositories/NotificationRepository.h"

void registerNotificationRoutes(Router& router, ApiContext& ctx) {
    // everyone works only with their own notifications
    addApi(router, ctx, "GET", "/api/notifications", kLoggedIn,
           [](ApiContext& c, const AuthUser& user, HttpRequest&, HttpResponse& res) {
               NotificationRepository repo(c.db);
               if (user.can("sales.create")) repo.addOverdueRentals(user.id);
               Json arr = Json::array();
               for (const auto& n : repo.list(user.id)) {
                   Json j = Json::object();
                   j["id"] = n.id;
                   j["kind"] = n.kind;
                   j["title"] = n.title;
                   j["link"] = n.link;
                   j["created_at"] = n.createdAt;
                   j["read"] = n.read;
                   arr.push(j);
               }
               Json j = Json::object();
               j["unread"] = repo.unread(user.id);
               j["items"] = arr;
               res.json(j);
           });
    addApi(router, ctx, "POST", "/api/notifications/:id/read", kLoggedIn,
           [](ApiContext& c, const AuthUser& user, HttpRequest& req, HttpResponse& res) {
               if (!NotificationRepository(c.db).markRead(user.id, idParam(req))) throw notFound("Notification not found.");
               Json j = Json::object();
               j["ok"] = true;
               res.json(j);
           });
    addApi(router, ctx, "POST", "/api/notifications/read-all", kLoggedIn,
           [](ApiContext& c, const AuthUser& user, HttpRequest&, HttpResponse& res) {
               NotificationRepository(c.db).markAllRead(user.id);
               Json j = Json::object();
               j["ok"] = true;
               res.json(j);
           });
}
