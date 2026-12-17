#include <doctest/doctest.h>

#include "application/NotificationService.h"

namespace
{
    class FakeNotificationRepository : public INotificationRepository
    {
    public:
        std::vector<Notification> items;
        int lastUserId{};
        int dueSoonChecks{};
        long long lastNotificationId{};

        std::vector<Notification> listForUser(int userId, int) override
        {
            lastUserId = userId;
            return items;
        }

        int unreadCount(int userId) override
        {
            lastUserId = userId;
            return 3;
        }

        bool markRead(long long id, int userId) override
        {
            lastUserId = userId;
            lastNotificationId = id;
            return id == 10;
        }

        int markAllRead(int userId) override
        {
            lastUserId = userId;
            return 2;
        }

        void notifyUser(int, const std::string&, const std::string&,
                        const std::string&, const std::string&,
                        const std::string&, const std::string&) override
        {
        }

        void notifyRole(const std::string&, const std::string&,
                        const std::string&, const std::string&,
                        const std::string&, const std::string&,
                        const std::string&) override
        {
        }

        void createDueSoonNotifications() override
        {
            ++dueSoonChecks;
        }
    };
}

TEST_CASE("notification inbox is scoped to the authenticated user")
{
    FakeNotificationRepository repository;
    Notification item;
    item.id = 10;
    item.title = "New assignment";
    repository.items.push_back(item);
    NotificationService service(repository);
    User user;
    user.id = 42;

    const NotificationList list = service.list(user);
    REQUIRE(list.items.size() == 1);
    CHECK(list.items.front().id == 10);
    CHECK(list.unreadCount == 3);
    CHECK(repository.lastUserId == 42);
    CHECK(repository.dueSoonChecks == 1);
    CHECK(service.unreadCount(user) == 3);
    CHECK(repository.dueSoonChecks == 2);

    CHECK(service.markRead(user, 10));
    CHECK(repository.lastUserId == 42);
    CHECK(repository.lastNotificationId == 10);
    CHECK_FALSE(service.markRead(user, 11));
    CHECK(service.markAllRead(user) == 2);
}

TEST_CASE("notification operations require a valid authenticated user")
{
    FakeNotificationRepository repository;
    NotificationService service(repository);
    User anonymous;
    CHECK_THROWS(service.list(anonymous));

    User user;
    user.id = 42;
    CHECK_THROWS(service.markRead(user, 0));
}
