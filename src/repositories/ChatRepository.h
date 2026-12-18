#pragma once

#include <map>
#include <chrono>
#include <optional>
#include <string>
#include <vector>

#include "../db/Database.h"

// A conversation is named by one number ("peer"): 0 = the Everyone chat, > 0 = a private chat with that
// user, < 0 = the group chat with id -peer.
struct ChatMessage {
    long long id = 0, senderId = 0, recipientId = 0, groupId = 0;
    std::string senderName, senderPhoto, body, createdAt, editedAt;
    std::vector<std::string> images;  // file names in data/chat
    long long editCount = 0;
    bool system = false;  // "X changed the group name", shown in the middle of the chat
    bool pinned = false;
    long long replyTo = 0;  // the message this one answers
    std::string replySender, replyBody;
    bool forwarded = false, removed = false;  // removed = "remove for everyone"
};

struct ChatWindow {
    std::vector<ChatMessage> messages;
    bool older = false, newer = false;
};

// how far another participant has read a conversation
struct ChatReader {
    std::string name, readAt;
    long long lastReadId = 0, userId = 0;
    std::string photo;
};

struct ChatPeer {
    long long id = 0, unread = 0, lastId = 0, createdBy = 0;
    bool pinned = false, markedUnread = false, online = false;
    std::string lastSeen;
    std::string name, role, photo, lastBody, lastAt, description, email, phone;
};

// All queries take the signed-in user, so nobody can read a conversation they are not part of.
class ChatRepository {
public:
    explicit ChatRepository(Database& db) : db_(db) {}

    bool activeUser(long long id);
    // presence: online when seen in the last 90 seconds and not signed out
    void touch(long long userId, const std::string& now);
    void signedOut(long long userId, const std::string& now);
    std::vector<ChatPeer> users(long long exceptId);  // active users with presence
    std::optional<ChatPeer> profile(long long id);
    void updateProfile(long long userId, const std::string& fullName, const std::string& email, const std::string& phone, const std::string& description);
    void setPhoto(long long userId, const std::string& path);

    // Everyone chat: all users unless removed
    bool inEveryone(long long userId);
    void setInEveryone(long long userId, bool member);

    // user-made groups
    long long createGroup(const std::string& name, long long createdBy, const std::string& now);
    std::optional<ChatPeer> group(long long groupId);  // id is the negative peer number
    std::vector<ChatPeer> groupsOf(long long userId);
    bool inGroup(long long groupId, long long userId);
    std::vector<long long> groupMembers(long long groupId);
    void setGroupMember(long long groupId, long long userId, bool member);
    void setGroupName(long long groupId, const std::string& name);
    void setGroupPhoto(long long groupId, const std::string& path);

    ChatWindow window(long long me, long long peer, long long before, long long from);
    std::vector<ChatMessage> messages(long long me, long long peer, long long afterId);  // oldest first
    std::vector<ChatMessage> search(long long me, long long peer, const std::string& text);  // newest first
    std::vector<ChatMessage> pinned(long long me, long long peer);
    std::vector<ChatMessage> withImages(long long me, long long peer);
    std::optional<ChatMessage> findById(long long id);
    void setPinnedMessage(long long messageId, long long userId, bool pinned, const std::string& now);
    long long insert(long long sender, long long peer, const std::string& body, const std::vector<std::string>& images,
                     const std::string& now, bool system = false, long long replyTo = 0, bool forwarded = false);
    void removeForEveryone(long long id, const std::string& now);
    void hide(long long id, long long userId);  // "remove for you"
    bool isHidden(long long id, long long userId);
    void edit(long long id, const std::string& body, const std::string& now);
    std::vector<ChatReader> readers(long long me, long long peer);

    void markRead(long long me, long long peer, long long lastId);
    void refreshSeenAfterEdit(long long me, long long peer);
    long long unread(long long me, long long peer);
    long long latestId(long long me, long long peer);
    void fillListState(long long me, ChatPeer& c);  // last message, unread count, my pin/unread options
    void setPinned(long long me, long long peer, bool pinned);
    void setMarkedUnread(long long me, long long peer, bool unread);

    std::map<long long, std::string> nicknames(const std::string& convKey);  // user id -> nickname
    void setNickname(const std::string& convKey, long long userId, const std::string& nickname);  // "" removes
    std::string setting(const std::string& key);
    void setSetting(const std::string& key, const std::string& value, const std::string& now);

private:
    std::vector<ChatMessage> select(const std::string& where, const Params& params, const std::string& order);
    Database& db_;
    std::map<long long, std::chrono::steady_clock::time_point> lastTouch_;
};
