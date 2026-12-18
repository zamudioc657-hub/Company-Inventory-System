#pragma once

#include <string>
#include <vector>

#include "../config/AppConfig.h"
#include "../core/Json.h"
#include "../repositories/ChatRepository.h"
#include "AuthService.h"

// "peer": 0 = Everyone, > 0 = private chat with that user, < 0 = group chat -peer.
class ChatService {
public:
    static const int kEditMinutes = 15;  // like common messengers: a short window and a few edits
    static const int kMaxEdits = 5;
    static const size_t kMaxImages = 3;

    ChatService(ChatRepository& repo, const AppConfig& config) : repo_(repo), config_(config) {}

    // names are replaced by that conversation's nicknames; pinned first, then the newest
    std::vector<ChatPeer> conversations(const AuthUser& me);
    std::vector<ChatMessage> read(const AuthUser& me, long long peer, long long afterId);  // also marks them read
    ChatWindow window(const AuthUser& me, long long peer, long long before, long long from);
    void seen(const AuthUser& me, long long peer, long long id);
    long long send(const AuthUser& me, const Json& body);  // { to, body, images: [base64] }
    bool canEdit(const AuthUser& me, const ChatMessage& m) const;
    void edit(const AuthUser& me, long long id, const Json& body);
    std::vector<ChatReader> readers(const AuthUser& me, long long peer);
    std::string imagePath(const AuthUser& me, long long id, long long index = 0);
    long long unread(const AuthUser& me);
    void setState(const AuthUser& me, const Json& body);  // { with, action: pin | unpin | read | unread }

    std::vector<ChatMessage> search(const AuthUser& me, long long peer, const std::string& text);
    std::vector<ChatMessage> pinnedMessages(const AuthUser& me, long long peer);
    std::vector<ChatMessage> photos(const AuthUser& me, long long peer);
    void pinMessage(const AuthUser& me, const Json& body);  // { message_id, pinned }

    void removeMessage(const AuthUser& me, const Json& body);  // { message_id, scope: everyone | me }
    long long forward(const AuthUser& me, const Json& body);   // { message_id, to }
    void leave(const AuthUser& me, const Json& body);          // { with } (a group chat)

    // participants: id, real name in "role", nickname in "name" ("" if none)
    std::vector<ChatPeer> participants(const AuthUser& me, long long peer);
    void setNickname(const AuthUser& me, const Json& body);       // { with, user_id, nickname }
    long long createGroup(const AuthUser& me, const Json& body);  // { name, members: [ids] }, returns the peer number
    void updateGroup(const AuthUser& me, const Json& body);       // { with, name } or { with, photo }
    void setMembership(const AuthUser& me, const Json& body);     // { with, user_id, member }
    std::vector<ChatPeer> outsideGroup(const AuthUser& me, long long peer = 0);
    bool canRemoveMembers(const AuthUser& me, long long peer);

    ChatPeer profile(long long userId);
    void updateOwnProfile(const AuthUser& me, const Json& body);  // { full_name, email, phone, description }
    void setOwnPhoto(const AuthUser& me, const Json& body);       // { data: base64 } or { data: "" }

private:
    void checkPeer(const AuthUser& me, long long peer);
    long long conversationOf(const AuthUser& me, const ChatMessage& m);  // 404 unless "me" takes part
    ChatMessage visibleMessage(const AuthUser& me, long long id);        // 404 if not mine to see, or removed
    void applyNicknames(const AuthUser& me, long long peer, std::vector<ChatMessage>& list);
    static std::string convKey(long long me, long long peer);

    ChatRepository& repo_;
    const AppConfig& config_;
};
