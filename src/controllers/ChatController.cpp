#include "ApiContext.h"

#include "../core/Errors.h"
#include "../services/Validation.h"
#include "../core/Util.h"
#include "../repositories/ActivityRepository.h"

namespace {

// negative numbers name group chats, so the sign is read here
long long peerOf(const HttpRequest& req) {
    const auto v = req.queryValue("with", "0");
    if (!v.empty() && v.front() == '-') {
        const auto group = validate::unsignedDecimal(v.substr(1), "chat group");
        if (!group) throw badRequest("Invalid chat group.");
        return -group;
    }
    return validate::unsignedDecimal(v, "chat recipient");
}

Json ok() {
    Json j = Json::object();
    j["ok"] = true;
    return j;
}

Json messageJson(ApiContext& c, const AuthUser& user, const ChatMessage& m) {
    Json j = Json::object();
    j["id"] = m.id;
    j["sender_id"] = m.senderId;
    j["system"] = m.system;
    j["pinned"] = m.pinned;
    j["sender"] = m.senderName;
    j["sender_photo"] = m.senderPhoto;
    j["body"] = m.body;
    j["created_at"] = m.createdAt;
    j["images"] = static_cast<long long>(m.images.size());
    j["edited"] = !m.editedAt.empty();
    j["edited_at"] = m.editedAt;
    j["can_edit"] = c.chat.canEdit(user, m);
    j["reply_to"] = m.replyTo;
    j["reply_sender"] = m.replySender;
    j["reply_body"] = m.replyBody;
    j["forwarded"] = m.forwarded;
    j["removed"] = m.removed;
    return j;
}

Json messageList(ApiContext& c, const AuthUser& user, const std::vector<ChatMessage>& list) {
    Json arr = Json::array();
    for (const auto& m : list) arr.push(messageJson(c, user, m));
    Json j = Json::object();
    j["messages"] = arr;
    return j;
}

}  // namespace

void registerChatRoutes(Router& router, ApiContext& ctx) {
    addApi(router, ctx, "GET", "/api/chat/conversations", "chat.use",
           [](ApiContext& c, const AuthUser& user, HttpRequest&, HttpResponse& res) {
               Json arr = Json::array();
               for (const auto& p : c.chat.conversations(user)) {
                   Json j = Json::object();
                   j["id"] = p.id;
                   j["name"] = p.name;
                   j["role"] = p.role;
                   j["photo"] = p.photo;
                   j["last_message"] = p.lastBody;
                   j["last_at"] = p.lastAt;
                   j["phone"] = p.phone;
                   j["unread"] = p.unread;
                   j["online"] = p.online;
                   j["last_seen"] = p.lastSeen;
                   j["pinned"] = p.pinned;
                   j["marked_unread"] = p.markedUnread;
                   arr.push(j);
               }
               Json j = Json::object();
               j["conversations"] = arr;
               res.json(j);
           });

    addApi(router, ctx, "GET", "/api/chat/messages", "chat.use",
           [](ApiContext& c, const AuthUser& user, HttpRequest& req, HttpResponse& res) {
               long long peer = peerOf(req);
               const auto query = util::parseQuery(req.query);
               Json j;
               if (query.count("window") || query.count("before") || query.count("from")) {
                   if (req.queryValue("window") != "1" || query.count("after") ||
                       (query.count("before") && query.count("from")))
                       throw badRequest("Invalid chat window.");
                   const auto before = validate::unsignedDecimal(req.queryValue("before", "0"), "earlier cursor");
                   const auto from = validate::unsignedDecimal(req.queryValue("from", "0"), "message cursor");
                   if ((query.count("before") && !before) || (query.count("from") && !from))
                       throw badRequest("Message IDs must be positive.");
                   auto page = c.chat.window(user, peer, before, from);
                   j = messageList(c, user, page.messages);
                   j["has_older"] = page.older;
                   j["has_newer"] = page.newer;
               } else {
                   const auto after = validate::unsignedDecimal(req.queryValue("after", "0"), "message cursor");
                   j = messageList(c, user, c.chat.read(user, peer, after));
               }
               Json reads = Json::array();
               for (const auto& r : c.chat.readers(user, peer)) {
                   Json x = Json::object();
                   x["name"] = r.name;
                   x["last_read_id"] = r.lastReadId;
                   x["read_at"] = r.readAt;
                   x["user_id"] = r.userId;
                   x["photo"] = r.photo;
                   reads.push(x);
               }
               j["reads"] = reads;
               res.json(j);
           });
    addApi(router, ctx, "POST", "/api/chat/messages/:id/seen", "chat.use",
           [](ApiContext& c, const AuthUser& user, HttpRequest& req, HttpResponse& res) {
               c.chat.seen(user, peerOf(req), idParam(req));
               res.json(ok());
           });
    addApi(router, ctx, "POST", "/api/chat/messages", "chat.use",
           [](ApiContext& c, const AuthUser& user, HttpRequest& req, HttpResponse& res) {
               Json j = Json::object();
               j["id"] = c.chat.send(user, requestBody(req));
               res.json(j, 201);
           });
    addApi(router, ctx, "PUT", "/api/chat/messages/:id", "chat.use",
           [](ApiContext& c, const AuthUser& user, HttpRequest& req, HttpResponse& res) {
               c.chat.edit(user, idParam(req), requestBody(req));
               res.json(ok());
           });
    addApi(router, ctx, "GET", "/api/chat/messages/:id/image", "chat.use",
           [](ApiContext& c, const AuthUser& user, HttpRequest& req, HttpResponse& res) {
               std::string path = c.chat.imagePath(user, idParam(req), validate::unsignedDecimal(req.queryValue("n", "0"), "image index"));
               bool found = false;
               std::string data = util::readFile(path, &found);
               if (!found) throw notFound("The stored picture is missing.");
               res.status = 200;
               res.contentType = util::mimeType(path);
               res.body = std::move(data);
               res.addHeader("X-Content-Type-Options", "nosniff");
           });

    // search, pinned messages and shared photos of one conversation
    addApi(router, ctx, "GET", "/api/chat/search", "chat.use",
           [](ApiContext& c, const AuthUser& user, HttpRequest& req, HttpResponse& res) {
               res.json(messageList(c, user, c.chat.search(user, peerOf(req), req.queryValue("q"))));
           });
    addApi(router, ctx, "GET", "/api/chat/pins", "chat.use",
           [](ApiContext& c, const AuthUser& user, HttpRequest& req, HttpResponse& res) {
               res.json(messageList(c, user, c.chat.pinnedMessages(user, peerOf(req))));
           });
    addApi(router, ctx, "POST", "/api/chat/pins", "chat.use",
           [](ApiContext& c, const AuthUser& user, HttpRequest& req, HttpResponse& res) {
               c.chat.pinMessage(user, requestBody(req));
               res.json(ok());
           });
    addApi(router, ctx, "GET", "/api/chat/photos", "chat.use",
           [](ApiContext& c, const AuthUser& user, HttpRequest& req, HttpResponse& res) {
               res.json(messageList(c, user, c.chat.photos(user, peerOf(req))));
           });

    // groups, members and nicknames
    addApi(router, ctx, "POST", "/api/chat/groups", "chat.use",
           [](ApiContext& c, const AuthUser& user, HttpRequest& req, HttpResponse& res) {
               Json j = Json::object();
               j["id"] = c.chat.createGroup(user, requestBody(req));
               res.json(j, 201);
           });
    addApi(router, ctx, "GET", "/api/chat/participants", "chat.use",
           [](ApiContext& c, const AuthUser& user, HttpRequest& req, HttpResponse& res) {
               long long peer = peerOf(req);
               Json arr = Json::array();
               for (const auto& p : c.chat.participants(user, peer)) {
                   Json j = Json::object();
                   j["id"] = p.id;
                   j["real_name"] = p.role;
                   j["online"] = p.online;
                   j["last_seen"] = p.lastSeen;
                   j["nickname"] = p.name;
                   j["photo"] = p.photo;
                   arr.push(j);
               }
               Json j = Json::object();
               j["participants"] = arr;
               j["can_remove"] = c.chat.canRemoveMembers(user, peer);
               res.json(j);
           });
    addApi(router, ctx, "POST", "/api/chat/nickname", "chat.use",
           [](ApiContext& c, const AuthUser& user, HttpRequest& req, HttpResponse& res) {
               c.chat.setNickname(user, requestBody(req));
               res.json(ok());
           });
    addApi(router, ctx, "POST", "/api/chat/group", "chat.use",
           [](ApiContext& c, const AuthUser& user, HttpRequest& req, HttpResponse& res) {
               c.chat.updateGroup(user, requestBody(req));
               res.json(ok());
           });
    addApi(router, ctx, "GET", "/api/chat/outside", "chat.use",
           [](ApiContext& c, const AuthUser& user, HttpRequest& req, HttpResponse& res) {
               Json arr = Json::array();
               for (const auto& p : c.chat.outsideGroup(user, peerOf(req))) {
                   Json j = Json::object();
                   j["id"] = p.id;
                   j["name"] = p.name;
                   j["role"] = p.role;
                   arr.push(j);
               }
               Json j = Json::object();
               j["users"] = arr;
               res.json(j);
           });
    addApi(router, ctx, "POST", "/api/chat/members", "chat.use",
           [](ApiContext& c, const AuthUser& user, HttpRequest& req, HttpResponse& res) {
               c.chat.setMembership(user, requestBody(req));
               res.json(ok());
           });

    addApi(router, ctx, "POST", "/api/chat/remove", "chat.use",
           [](ApiContext& c, const AuthUser& user, HttpRequest& req, HttpResponse& res) {
               c.chat.removeMessage(user, requestBody(req));
               res.json(ok());
           });
    addApi(router, ctx, "POST", "/api/chat/forward", "chat.use",
           [](ApiContext& c, const AuthUser& user, HttpRequest& req, HttpResponse& res) {
               c.chat.forward(user, requestBody(req));
               res.json(ok(), 201);
           });
    addApi(router, ctx, "POST", "/api/chat/leave", "chat.use",
           [](ApiContext& c, const AuthUser& user, HttpRequest& req, HttpResponse& res) {
               c.chat.leave(user, requestBody(req));
               res.json(ok());
           });
    addApi(router, ctx, "POST", "/api/chat/state", "chat.use",
           [](ApiContext& c, const AuthUser& user, HttpRequest& req, HttpResponse& res) {
               c.chat.setState(user, requestBody(req));
               res.json(ok());
           });
    addApi(router, ctx, "GET", "/api/chat/unread", "chat.use",
           [](ApiContext& c, const AuthUser& user, HttpRequest&, HttpResponse& res) {
               Json j = Json::object();
               j["unread"] = c.chat.unread(user);
               res.json(j);
           });

    // a user's public card; anyone signed in may see name, role and picture
    addApi(router, ctx, "GET", "/api/profiles/:id", kLoggedIn,
           [](ApiContext& c, const AuthUser& user, HttpRequest& req, HttpResponse& res) {
               ChatPeer p = c.chat.profile(idParam(req));
               Json j = Json::object();
               j["id"] = p.id;
               j["name"] = p.name;
               j["role"] = p.role;
               j["photo"] = p.photo;
               j["description"] = p.description;
               j["online"] = p.online;
               j["last_seen"] = p.lastSeen;
               j["joined_at"] = ActivityRepository(c.db).joinedAt(p.id);  // everyone may see since when
               // the address is only for the person themself and for those who manage accounts
               if (p.id == user.id || user.can("users.view")) j["email"] = p.email;
               j["phone"] = p.phone;  // colleagues may call each other for emergencies and urgent work
               res.json(j);
           });
    // your own record, or anyone's with users.records
    addApi(router, ctx, "GET", "/api/profiles/:id/records", kLoggedIn,
           [](ApiContext& c, const AuthUser& user, HttpRequest& req, HttpResponse& res) {
               if (idParam(req) != user.id && !user.can("users.records"))
                   throw forbidden("You can only see your own record.");
               c.chat.profile(idParam(req));  // 404 for unknown users
               AccountRecord a = ActivityRepository(c.db).record(idParam(req));
               Json days = Json::array();
               for (const auto& d : a.attendance) {
                   Json j = Json::object();
                   j["date"] = d.date;
                   j["first_in"] = d.firstIn;
                   j["last_out"] = d.lastOut;
                   j["sign_ins"] = d.signIns;
                   days.push(j);
               }
               Json j = Json::object();
               j["username"] = a.username;
               j["email"] = a.email;
               j["status"] = a.status;
               j["created_at"] = a.createdAt;
               j["last_login"] = a.lastLogin;
               j["sales"] = a.sales;
               j["sales_total"] = util::fromCents(a.salesCents);
               j["voids"] = a.voids;
               j["reports"] = a.reports;
               j["late_reports"] = a.lateReports;
               j["rejected_reports"] = a.rejectedReports;
               j["attendance"] = days;
               Json recent = Json::array();
               for (const auto& e : a.recent) {
                   Json x = Json::object();
                   x["at"] = e.at;
                   x["kind"] = e.kind;
                   x["text"] = e.text;
                   x["link"] = e.link;
                   recent.push(x);
               }
               j["recent"] = recent;
               res.json(j);
           });
    addApi(router, ctx, "PUT", "/api/me/profile", kLoggedIn,
           [](ApiContext& c, const AuthUser& user, HttpRequest& req, HttpResponse& res) {
               c.chat.updateOwnProfile(user, requestBody(req));
               res.json(ok());
           });
    addApi(router, ctx, "POST", "/api/me/photo", kLoggedIn,
           [](ApiContext& c, const AuthUser& user, HttpRequest& req, HttpResponse& res) {
               c.chat.setOwnPhoto(user, requestBody(req));
               res.json(ok());
           });
}
