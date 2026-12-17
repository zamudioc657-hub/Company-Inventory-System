// Runs the real repositories against MariaDB. These tests erase data: they
// refuse to start unless the database carries the marker table that
// run-integration-tests.ps1 creates in its throwaway server.
#define DOCTEST_CONFIG_IMPLEMENT
#include <doctest/doctest.h>

#include <mariadb/conncpp.hpp>

#include <atomic>
#include <chrono>
#include <cstdint>
#include <cstdlib>
#include <functional>
#include <iostream>
#include <memory>
#include <string>
#include <thread>
#include <vector>

#include "application/AuthenticationService.h"
#include "application/FirearmService.h"
#include "application/PasswordHasher.h"
#include "application/ServiceErrors.h"
#include "data/AssignmentRepository.h"
#include "data/CustomerRepository.h"
#include "data/DatabaseConnection.h"
#include "data/FirearmRepository.h"
#include "data/ProductRepository.h"
#include "data/RepositoryErrors.h"
#include "data/StockMovementRepository.h"
#include "data/UserRepository.h"

namespace
{
    std::string environment(const char* name)
    {
        char* value = nullptr;
        size_t size = 0;
        if (_dupenv_s(&value, &size, name) != 0 || !value)
            return {};
        std::string result(value);
        std::free(value);
        return result;
    }

    DatabaseConfig testConfig()
    {
        DatabaseConfig config;
        config.host = "127.0.0.1";
        config.port = static_cast<std::uint16_t>(
            std::stoi(environment("INVENTORY_TEST_DB_PORT")));
        config.database = "inventory_db";
        config.user = environment("INVENTORY_TEST_DB_USER");
        config.password = environment("INVENTORY_TEST_DB_PASSWORD");
        return config;
    }

    void execute(DatabaseConnection& db, const std::string& sql)
    {
        std::unique_ptr<sql::Statement> statement(db.get().createStatement());
        statement->execute(sql);
    }

    long long number(DatabaseConnection& db, const std::string& sql)
    {
        std::unique_ptr<sql::Statement> statement(db.get().createStatement());
        std::unique_ptr<sql::ResultSet> result(statement->executeQuery(sql));
        REQUIRE(result->next());
        return result->getInt64(1);
    }

    // One connection with empty business tables. Roles and permissions keep
    // what the migrations installed.
    struct Database
    {
        DatabaseConnection db{testConfig()};
        ProductRepository products{db};
        CustomerRepository customers{db};
        StockMovementRepository movements{db};
        AssignmentRepository assignments{db};
        UserRepository users{db};
        FirearmRepository firearms{db};

        Database()
        {
            execute(db, "SET FOREIGN_KEY_CHECKS = 0");
            for (const char* table :
                 {"stock_batch_allocations", "stock_batches",
                  "ammunition_details",
                  "firearm_issues", "firearm_events", "firearms",
                  "customer_payments", "customer_transactions", "customers",
                  "record_assignments", "stock_movements", "products",
                  "user_roles", "users"})
                execute(db, std::string("TRUNCATE TABLE ") + table);
            execute(db, "SET FOREIGN_KEY_CHECKS = 1");
        }

        int product(const std::string& sku, int quantity)
        {
            Product item;
            item.sku = sku;
            item.name = "Item " + sku;
            item.quantity = quantity;
            return products.create(item);
        }

        int user(const std::string& username, const std::string& role)
        {
            return users.createUser(username, "unused-hash", username, "",
                                    role);
        }

        long long stockCount(int productId, int staffId, int adminId)
        {
            NewAssignment request;
            request.productId = productId;
            request.assignedTo = staffId;
            request.assignedBy = adminId;
            request.type = assignment::kStockCount;
            return assignments.create(request).id;
        }

        long long quantity(int productId)
        {
            return number(db,
                          "SELECT quantity FROM products WHERE product_id = " +
                              std::to_string(productId));
        }

        long long movementCount()
        {
            return number(db, "SELECT COUNT(*) FROM stock_movements");
        }

        long long movementTotal()
        {
            return number(db,
                          "SELECT CAST(COALESCE(SUM(quantity_change), 0) "
                          "AS SIGNED) FROM stock_movements");
        }

        long long activeSuperAdmins()
        {
            return number(db,
                          "SELECT COUNT(*) FROM users u "
                          "JOIN user_roles ur ON ur.user_id = u.user_id "
                          "JOIN roles r ON r.role_id = ur.role_id "
                          "WHERE r.role_name = 'super_admin' "
                          "AND u.is_active = TRUE");
        }

        long long firearm(const std::string& assetId, int actorId)
        {
            Firearm item;
            item.assetId = assetId;
            item.manufacturer = "Acme";
            item.model = "Model A";
            item.serialNumber = "SN-" + assetId;
            item.caliber = "9mm";
            item.acquisitionDate = "2024-02-29";
            item.acquisitionSource = "Supplier invoice 102";
            item.ownership = "Company";
            item.registrationReference = "REG-1";
            item.storageLocation = "Safe 1";
            FirearmService service(firearms);
            return service.createFirearm(item, actorId).id;
        }

        std::string text(const std::string& sql)
        {
            std::unique_ptr<sql::Statement> statement(
                db.get().createStatement());
            std::unique_ptr<sql::ResultSet> result(
                statement->executeQuery(sql));
            REQUIRE(result->next());
            return std::string(result->getString(1).c_str());
        }

        std::string custody(long long firearmId)
        {
            return text("SELECT custody_status FROM firearms "
                        "WHERE firearm_id = " + std::to_string(firearmId));
        }

        std::string assetStatus(long long firearmId)
        {
            return text("SELECT asset_status FROM firearms "
                        "WHERE firearm_id = " + std::to_string(firearmId));
        }

        long long issueCount(long long firearmId)
        {
            return number(db, "SELECT COUNT(*) FROM firearm_issues "
                              "WHERE firearm_id = " + std::to_string(firearmId));
        }

        long long openIssueCount(long long firearmId)
        {
            return number(db, "SELECT COUNT(*) FROM firearm_issues "
                              "WHERE returned_at IS NULL AND firearm_id = " +
                                  std::to_string(firearmId));
        }

        long long eventCount(long long firearmId)
        {
            return number(db, "SELECT COUNT(*) FROM firearm_events "
                              "WHERE firearm_id = " + std::to_string(firearmId));
        }

        // The id of the issuance still waiting for its return.
        long long openIssueId(long long firearmId)
        {
            return number(db, "SELECT firearm_issue_id FROM firearm_issues "
                              "WHERE returned_at IS NULL AND firearm_id = " +
                                  std::to_string(firearmId));
        }
    };

    // Makes the given statement fail, to interrupt a transaction half way.
    class InjectedFailure
    {
    public:
        InjectedFailure(DatabaseConnection& db, const std::string& event,
                        const std::string& table)
            : m_db(db)
        {
            execute(m_db, "DROP TRIGGER IF EXISTS test_injected_failure");
            execute(m_db,
                    "CREATE TRIGGER test_injected_failure BEFORE " + event +
                        " ON " + table +
                        " FOR EACH ROW SIGNAL SQLSTATE '45000' "
                        "SET MESSAGE_TEXT = 'Injected failure'");
        }
        ~InjectedFailure()
        {
            try
            {
                execute(m_db, "DROP TRIGGER IF EXISTS test_injected_failure");
            }
            catch (...)
            {
            }
        }

    private:
        DatabaseConnection& m_db;
    };

    struct Outcome
    {
        int succeeded = 0;
        int rejected = 0;
    };

    // Runs the operation on several connections at once. The rows chosen by
    // lockSql stay locked until every worker has had time to queue behind
    // them, so the operations really do overlap.
    Outcome race(int workers, const std::string& lockSql,
                 const std::function<void(int, DatabaseConnection&)>& operation)
    {
        std::vector<std::unique_ptr<DatabaseConnection>> connections;
        for (int i = 0; i < workers; ++i)
        {
            connections.push_back(
                std::make_unique<DatabaseConnection>(testConfig()));
            connections.back()->connect();
        }

        DatabaseConnection gate(testConfig());
        if (!lockSql.empty())
        {
            gate.get().setAutoCommit(false);
            execute(gate, lockSql);
        }

        std::atomic<int> succeeded{0};
        std::atomic<int> rejected{0};
        std::vector<std::thread> threads;
        for (int i = 0; i < workers; ++i)
            threads.emplace_back([&, i]
            {
                try
                {
                    operation(i, *connections[i]);
                    ++succeeded;
                }
                catch (const std::exception&)
                {
                    ++rejected;
                }
            });

        if (!lockSql.empty())
        {
            std::this_thread::sleep_for(std::chrono::milliseconds(500));
            gate.get().commit();
        }
        for (std::thread& thread : threads)
            thread.join();
        return {succeeded.load(), rejected.load()};
    }

    std::string lockProductSql(int productId)
    {
        return "SELECT quantity FROM products WHERE product_id = " +
               std::to_string(productId) + " FOR UPDATE";
    }

    std::string lockFirearmSql(long long firearmId)
    {
        return "SELECT custody_status FROM firearms WHERE firearm_id = " +
               std::to_string(firearmId) + " FOR UPDATE";
    }
}

// ---- Concurrent stock movements ---------------------------------------

TEST_CASE("ammunition details persist independently from general products")
{
    Database data;
    Product ammunition;
    ammunition.sku = "AMMO-001";
    ammunition.name = "Practice round";
    ammunition.ammunition = AmmunitionDetails{
        "Example Arms", "9mm", "FMJ", "case", 50,
        "SUP-REF", "DOC-REF", "Cabinet A", "Class 1"};

    const int id = data.products.create(ammunition);
    auto stored = data.products.getById(id);
    REQUIRE(stored);
    REQUIRE(stored->ammunition);
    CHECK(stored->ammunition->caliber == "9mm");
    CHECK(stored->ammunition->unitsPerPackage == 50);
    CHECK(stored->ammunition->supplierReference == "SUP-REF");

    stored->ammunition->unitsPerPackage = 25;
    stored->expectedRevision = editRevision(*data.products.getById(id));
    data.products.update(*stored);
    CHECK(data.products.getById(id)->ammunition->unitsPerPackage == 25);

    const int ordinaryId = data.product("ORD-001", 0);
    CHECK_FALSE(data.products.getById(ordinaryId)->ammunition);
}

TEST_CASE("customer transactions and payments stay separate from inventory")
{
    Database database;
    const int staffId = database.user("customer-staff", "admin");
    const int productId = database.product("CUST-ITEM", 9);
    const long long stockBefore = database.quantity(productId);
    const long long movementsBefore = database.movementCount();

    Customer customer;
    customer.firstName = "Range";
    customer.lastName = "Customer";
    const Customer created =
        database.customers.createCustomer(customer, staffId);
    CHECK(created.id > 0);

    Customer verified = database.customers.updateVerification(
        created.id, "VERIFIED", "GOVERNMENT_ID", "CHECK-REF-1", staffId);
    CHECK(verified.verificationStatus == "VERIFIED");
    CHECK(verified.verifiedBy == "customer-staff");
    const Customer member = database.customers.updateMembership(
        created.id, "Annual", "ACTIVE", "2026-01-01", "2026-12-31",
        staffId);
    CHECK(member.membershipStatus == "ACTIVE");
    CHECK(member.membershipType == "Annual");

    CustomerTransaction service;
    service.customerId = created.id;
    service.type = "SERVICE";
    service.description = "Range service";
    service.amountCents = 3500;
    CustomerTransaction transaction =
        database.customers.createTransaction(service, staffId);
    CHECK(transaction.receiptNumber.size() == 10);
    CHECK(transaction.paymentStatus == "UNPAID");

    CustomerPayment payment;
    payment.transactionId = transaction.id;
    payment.type = "PAYMENT";
    payment.amountCents = 1500;
    payment.method = "CASH";
    payment.status = "PENDING";
    CustomerPayment pending =
        database.customers.recordPayment(payment, staffId);
    CHECK(pending.status == "PENDING");
    CHECK(database.customers.updatePaymentStatus(
              pending.id, "COMPLETED", staffId).status == "COMPLETED");

    payment.amountCents = 2000;
    payment.status = "COMPLETED";
    database.customers.recordPayment(payment, staffId);
    CHECK(database.customers.getTransactions(created.id).front().paymentStatus ==
          "PAID");

    CustomerPayment refund;
    refund.transactionId = transaction.id;
    refund.type = "REFUND";
    refund.amountCents = 1000;
    refund.method = "CASH";
    refund.status = "COMPLETED";
    database.customers.recordPayment(refund, staffId);
    CHECK(database.customers.getTransactions(created.id).front().paymentStatus ==
          "PARTIALLY_REFUNDED");
    CHECK_THROWS_AS(database.customers.updateTransactionStatus(
                        transaction.id, "CANCELLED", staffId),
                    ValidationError);

    refund.amountCents = 2500;
    database.customers.recordPayment(refund, staffId);
    CHECK(database.customers.getTransactions(created.id).front().paymentStatus ==
          "REFUNDED");
    CHECK(database.customers.updateTransactionStatus(
              transaction.id, "CANCELLED", staffId).status == "CANCELLED");

    CustomerTransaction cancelledService = service;
    CustomerTransaction cancelled =
        database.customers.createTransaction(cancelledService, staffId);
    payment.transactionId = cancelled.id;
    payment.amountCents = 1000;
    payment.status = "PENDING";
    database.customers.recordPayment(payment, staffId);
    CHECK(database.customers.updateTransactionStatus(
              cancelled.id, "CANCELLED", staffId).status == "CANCELLED");
    CHECK(database.customers.getPayments(cancelled.id).front().status == "VOID");

    CHECK(database.quantity(productId) == stockBefore);
    CHECK(database.movementCount() == movementsBefore);
}

TEST_CASE("simultaneous stock outs cannot overspend a product")
{
    Database data;
    const int id = data.product("RACE-OUT", 100);

    const Outcome outcome = race(
        20, lockProductSql(id), [&](int, DatabaseConnection& db)
        {
            StockMovementRepository(db).recordMovement(
                id, MovementType::StockOut, 10, "", "", {});
        });

    CHECK(outcome.succeeded == 10);
    CHECK(outcome.rejected == 10);
    CHECK(data.quantity(id) == 0);
    CHECK(data.movementCount() == 10);
}

TEST_CASE("simultaneous receipts and issues do not lose updates")
{
    Database data;
    const int id = data.product("RACE-MIX", 100);

    const Outcome outcome = race(
        16, lockProductSql(id), [&](int worker, DatabaseConnection& db)
        {
            StockMovementRepository(db).recordMovement(
                id,
                worker % 2 ? MovementType::StockOut : MovementType::StockIn,
                worker % 2 ? 3 : 5, "", "", {});
        });

    CHECK(outcome.succeeded == 16);
    CHECK(data.quantity(id) == 116);
    CHECK(data.movementTotal() == 16);
}

TEST_CASE("simultaneous issues cannot overdraw a tracked batch")
{
    Database data;
    const int id = data.product("RACE-BATCH", 0);
    StockBatchDetails batch;
    batch.batchNumber = "LOT-1";
    data.movements.recordMovement(id, MovementType::StockIn, 30, "", "",
                                  batch);

    const Outcome outcome = race(
        8, lockProductSql(id), [&](int, DatabaseConnection& db)
        {
            StockMovementRepository(db).recordMovement(
                id, MovementType::StockOut, 10, "", "", {});
        });

    CHECK(outcome.succeeded == 3);
    CHECK(data.quantity(id) == 0);
    CHECK(number(data.db,
                 "SELECT remaining_quantity FROM stock_batches") == 0);
}

// ---- Concurrent assignment completion ----------------------------------

TEST_CASE("an assignment completed many times at once is applied once")
{
    Database data;
    const int staff = data.user("counter", "staff");
    const int admin = data.user("manager", "admin");
    const int id = data.product("COUNT-ONCE", 100);
    const long long task = data.stockCount(id, staff, admin);

    const Outcome outcome = race(
        8, lockProductSql(id), [&](int, DatabaseConnection& db)
        { AssignmentRepository(db).complete(task, staff, 95, ""); });

    CHECK(outcome.succeeded == 1);
    CHECK(outcome.rejected == 7);
    CHECK(data.quantity(id) == 95);
    CHECK(data.movementCount() == 1);
}

TEST_CASE("two counts of one product completed together stay consistent")
{
    Database data;
    const int admin = data.user("manager", "admin");
    const int staff[] = {data.user("counter1", "staff"),
                         data.user("counter2", "staff")};
    const int id = data.product("COUNT-TWO", 100);
    const long long tasks[] = {data.stockCount(id, staff[0], admin),
                               data.stockCount(id, staff[1], admin)};

    const Outcome outcome = race(
        2, lockProductSql(id), [&](int worker, DatabaseConnection& db)
        {
            AssignmentRepository(db).complete(
                tasks[worker], staff[worker], worker ? 92 : 95, "");
        });

    CHECK(outcome.succeeded == 2);
    CHECK((data.quantity(id) == 92 || data.quantity(id) == 95));
    CHECK(100 + data.movementTotal() == data.quantity(id));
}

TEST_CASE("a stock count approved twice at once is adjusted once")
{
    Database data;
    const int staff = data.user("counter", "staff");
    const int admin = data.user("manager", "admin");
    const int id = data.product("APPROVE-ONCE", 100);
    const long long task = data.stockCount(id, staff, admin);
    data.assignments.complete(task, staff, 50, "");
    REQUIRE(data.quantity(id) == 100);

    const Outcome outcome = race(
        6, lockProductSql(id), [&](int, DatabaseConnection& db)
        { AssignmentRepository(db).reviewCount(task, admin, true, ""); });

    CHECK(outcome.succeeded == 1);
    CHECK(data.quantity(id) == 50);
    CHECK(data.movementCount() == 1);
}

// ---- Stale screens -----------------------------------------------------

TEST_CASE("two stock counts typed against the same figure apply once")
{
    Database data;
    const int id = data.product("STALE-SET", 100);

    const Outcome outcome = race(
        2, lockProductSql(id), [&](int worker, DatabaseConnection& db)
        {
            StockMovementRepository(db).recordMovement(
                id, MovementType::Adjustment, worker ? 80 : 90, "", "", {},
                100);
        });

    CHECK(outcome.succeeded == 1);
    CHECK(outcome.rejected == 1);
    CHECK(data.movementCount() == 1);
    CHECK(100 + data.movementTotal() == data.quantity(id));
}

TEST_CASE("a staff count cannot overwrite stock moved meanwhile")
{
    Database data;
    const int staff = data.user("counter", "staff");
    const int admin = data.user("manager", "admin");
    const int id = data.product("STALE-COUNT", 100);
    const long long task = data.stockCount(id, staff, admin);
    data.movements.recordMovement(id, MovementType::StockOut, 10, "", "", {});

    CHECK_THROWS_AS(data.assignments.complete(task, staff, 95, "", 100),
                    ConstraintViolation);
    CHECK(data.quantity(id) == 90);
    CHECK(data.assignments.findForUser(task, staff)->status ==
          assignment::kPending);
}

TEST_CASE("approving a count cannot erase later stock movements")
{
    Database data;
    const int staff = data.user("counter", "staff");
    const int admin = data.user("manager", "admin");
    const int id = data.product("STALE-APPROVE", 100);
    const long long task = data.stockCount(id, staff, admin);
    data.assignments.complete(task, staff, 50, "");
    data.movements.recordMovement(id, MovementType::StockOut, 10, "", "", {});

    CHECK_THROWS_AS(data.assignments.reviewCount(task, admin, true, ""),
                    ConstraintViolation);
    CHECK(data.quantity(id) == 90);
    CHECK_NOTHROW(data.assignments.reviewCount(task, admin, false, ""));
}

TEST_CASE("two edits of one product do not overwrite each other")
{
    Database data;
    const int id = data.product("STALE-EDIT", 5);
    const Product loaded = *data.products.getById(id);

    const Outcome outcome = race(
        2, lockProductSql(id), [&](int worker, DatabaseConnection& db)
        {
            Product change = loaded;
            change.name = worker ? "Second" : "First";
            change.expectedRevision = editRevision(loaded);
            ProductRepository(db).update(change);
        });

    CHECK(outcome.succeeded == 1);
    CHECK(outcome.rejected == 1);
    CHECK(data.db.get().getAutoCommit());
}

TEST_CASE("a lock wait timeout is reported as a retryable conflict")
{
    Database data;
    const int id = data.product("BUSY", 5);
    DatabaseConnection holder(testConfig());
    holder.get().setAutoCommit(false);
    execute(holder, lockProductSql(id));
    execute(data.db, "SET SESSION innodb_lock_wait_timeout = 1");

    CHECK_THROWS_WITH_AS(
        data.movements.recordMovement(id, MovementType::StockOut, 1, "", "",
                                      {}),
        "Another user was updating the same record. Nothing was saved; "
        "please try again.",
        ConstraintViolation);
    holder.get().rollback();
    CHECK(data.quantity(id) == 5);
}

// ---- Transaction rollback ----------------------------------------------

TEST_CASE("a failed movement insert rolls back the stock change")
{
    Database data;
    const int id = data.product("ROLL-MOVE", 100);
    {
        InjectedFailure failure(data.db, "INSERT", "stock_movements");
        CHECK_THROWS_AS(data.movements.recordMovement(
                            id, MovementType::StockIn, 20, "", "", {}),
                        DatabaseError);
    }
    CHECK(data.quantity(id) == 100);
    CHECK(data.movementCount() == 0);

    // The connection is back in autocommit mode and usable.
    CHECK(data.db.get().getAutoCommit());
    data.movements.recordMovement(id, MovementType::StockIn, 20, "", "", {});
    CHECK(data.quantity(id) == 120);
}

TEST_CASE("a failure in the last step of a batch issue undoes every step")
{
    Database data;
    const int id = data.product("ROLL-BATCH", 0);
    StockBatchDetails batch;
    batch.batchNumber = "LOT-1";
    data.movements.recordMovement(id, MovementType::StockIn, 30, "", "",
                                  batch);
    {
        InjectedFailure failure(data.db, "INSERT", "stock_batch_allocations");
        CHECK_THROWS_AS(data.movements.recordMovement(
                            id, MovementType::StockOut, 10, "", "", {}),
                        DatabaseError);
    }
    CHECK(data.quantity(id) == 30);
    CHECK(data.movementCount() == 1);
    CHECK(number(data.db,
                 "SELECT remaining_quantity FROM stock_batches") == 30);
}

TEST_CASE("a failed assignment close rolls back the count adjustment")
{
    Database data;
    const int staff = data.user("counter", "staff");
    const int admin = data.user("manager", "admin");
    const int id = data.product("ROLL-COUNT", 100);
    const long long task = data.stockCount(id, staff, admin);
    {
        InjectedFailure failure(data.db, "UPDATE", "record_assignments");
        CHECK_THROWS_AS(data.assignments.complete(task, staff, 95, ""),
                        DatabaseError);
    }
    CHECK(data.quantity(id) == 100);
    CHECK(data.movementCount() == 0);
    const auto assignment = data.assignments.findForUser(task, staff);
    REQUIRE(assignment);
    CHECK(assignment->status == assignment::kPending);
}

TEST_CASE("a failed role insert does not leave a user without a role")
{
    Database data;
    {
        InjectedFailure failure(data.db, "INSERT", "user_roles");
        CHECK_THROWS_AS(data.user("halfmade", "staff"), DatabaseError);
    }
    CHECK_FALSE(data.users.usernameExists("halfmade"));
}

TEST_CASE("an unknown permission keeps the role's previous grants")
{
    Database data;
    const auto before = data.users.listRolePermissions();
    CHECK_THROWS_AS(data.users.setRolePermissions(
                        "staff", {"products.view", "no.such.permission"}),
                    ConstraintViolation);
    CHECK(data.users.listRolePermissions() == before);
}

// ---- Duplicate product SKUs --------------------------------------------

TEST_CASE("the database rejects duplicate SKUs, ignoring letter case")
{
    Database data;
    data.product("SKU-001", 1);
    CHECK_THROWS_WITH_AS(data.product("SKU-001", 1),
                         "A product with this SKU already exists.",
                         ConstraintViolation);
    CHECK_THROWS_AS(data.product("sku-001", 1), ConstraintViolation);

    const int other = data.product("SKU-002", 1);
    Product change = *data.products.getById(other);
    change.sku = "SKU-001";
    CHECK_THROWS_AS(data.products.update(change), ConstraintViolation);
    CHECK(data.products.getById(other)->sku == "SKU-002");
}

TEST_CASE("simultaneous creation of one SKU produces a single product")
{
    Database data;
    const Outcome outcome = race(
        8, "", [](int, DatabaseConnection& db)
        {
            Product item;
            item.sku = "SKU-RACE";
            item.name = "Raced";
            ProductRepository(db).create(item);
        });

    CHECK(outcome.succeeded == 1);
    CHECK(number(data.db, "SELECT COUNT(*) FROM products") == 1);
}

// ---- Last active Super Admin -------------------------------------------

TEST_CASE("the last active Super Admin cannot be deactivated or demoted")
{
    Database data;
    const int only = data.user("root", "super_admin");
    const int spare = data.user("spare", "super_admin");
    data.users.deactivateUser(spare);  // inactive accounts do not count

    CHECK_THROWS_WITH_AS(data.users.deactivateUser(only),
                         "At least one active Super Admin is required.",
                         ConstraintViolation);
    for (const char* role : {"admin", "staff"})
        CHECK_THROWS_AS(data.users.setRole(only, role), ConstraintViolation);
    CHECK(data.activeSuperAdmins() == 1);
    CHECK(data.users.findById(only)->role == "super_admin");

    data.users.activateUser(spare);
    CHECK_NOTHROW(data.users.setRole(only, "admin"));
    CHECK(data.activeSuperAdmins() == 1);
}

TEST_CASE("two Super Admins removing each other leaves one")
{
    for (const bool demote : {false, true})
    {
        INFO("demote: " << demote);
        Database data;
        const int ids[] = {data.user("first", "super_admin"),
                           data.user("second", "super_admin")};

        const Outcome outcome = race(
            2,
            "SELECT user_id FROM users WHERE username IN ('first', 'second') "
            "FOR UPDATE",
            [&](int worker, DatabaseConnection& db)
            {
                UserRepository users(db);
                if (demote)
                    users.setRole(ids[worker], "staff");
                else
                    users.deactivateUser(ids[worker]);
            });

        CHECK(outcome.succeeded == 1);
        CHECK(outcome.rejected == 1);
        CHECK(data.activeSuperAdmins() == 1);
    }
}

// ---- Permission changes during active sessions --------------------------

TEST_CASE("database permission changes reach an open session")
{
    Database data;
    PasswordHasher hasher;
    const std::string password = "integration test password";
    const int id = data.users.createUser(
        "operator", hasher.hashPassword(password), "Operator", "", "staff");

    AuthenticationService authentication(data.users, hasher);
    const std::string token =
        authentication.login("operator", password).sessionToken;
    CHECK_NOTHROW(authentication.authorize(token, "complete_assignment"));
    CHECK_THROWS_AS(authentication.authorize(token, "get_users"),
                    ValidationError);

    // Changes made by an administrator on another connection.
    DatabaseConnection elsewhere(testConfig());
    UserRepository administrator(elsewhere);
    std::vector<std::string> original;
    for (const auto& [role, permissions] : administrator.listRolePermissions())
        if (role == "staff")
            original = permissions;
    REQUIRE_FALSE(original.empty());

    administrator.setRolePermissions("staff", {"account.profile.manage"});
    CHECK_THROWS_AS(authentication.authorize(token, "complete_assignment"),
                    ValidationError);
    administrator.setRolePermissions("staff", original);
    CHECK_NOTHROW(authentication.authorize(token, "complete_assignment"));

    administrator.setRole(id, "admin");
    CHECK_NOTHROW(authentication.authorize(token, "get_users"));

    administrator.deactivateUser(id);
    CHECK_THROWS_WITH_AS(authentication.authorize(token, "get_users"),
                         "Authentication required.", ValidationError);
}

// ---- Firearm issuance and return ---------------------------------------

TEST_CASE("firearm issuance and return follow the lifecycle rules")
{
    Database data;
    const int admin = data.user("armourer", "admin");
    FirearmService service(data.firearms);
    const long long id = data.firearm("FR-LIFE", admin);

    // Issue, then every way of leaving the issued state except a return.
    const Firearm issued =
        service.issueFirearm(id, "Range operator", "Range 2", "Issue", admin);
    CHECK(issued.custodyStatus == "ISSUED");
    CHECK(issued.currentCustodian == "Range operator");
    CHECK_THROWS_AS(service.issueFirearm(id, "Other", "Range 3", "", admin),
                    ValidationError);
    CHECK_THROWS_AS(service.transfer(id, "Owner", "REG", "Notes", admin),
                    ValidationError);
    CHECK_THROWS_AS(service.dispose(id, "DISP", "Notes", admin),
                    ValidationError);
    CHECK(data.issueCount(id) == 1);
    CHECK(data.assetStatus(id) == "ACTIVE");

    // An unknown issuance and a bad condition change nothing.
    CHECK_THROWS_AS(service.returnFirearm(987654, "GOOD", "", "Safe 1", admin),
                    NotFoundError);
    CHECK_THROWS_AS(service.returnFirearm(data.openIssueId(id), "BROKEN", "",
                                          "Safe 1", admin),
                    ValidationError);
    CHECK(data.custody(id) == "ISSUED");

    // A good return puts it back in storage; a second return is refused.
    const long long firstIssue = data.openIssueId(id);
    const Firearm back =
        service.returnFirearm(firstIssue, "GOOD", "Fine", "Safe 1", admin);
    CHECK(back.custodyStatus == "IN_STORAGE");
    CHECK(back.currentCustodian.empty());
    CHECK_THROWS_AS(service.returnFirearm(firstIssue, "DAMAGED", "", "Bench",
                                          admin),
                    ConstraintViolation);
    CHECK(data.custody(id) == "IN_STORAGE");
    CHECK(data.openIssueCount(id) == 0);

    // Reissue works; a damaged return then blocks the next issue.
    service.issueFirearm(id, "Second operator", "Range 4", "", admin);
    const Firearm damaged = service.returnFirearm(
        data.openIssueId(id), "DAMAGED", "Cracked", "Bench 3", admin);
    CHECK(damaged.custodyStatus == "IN_REPAIR");
    CHECK_THROWS_AS(service.issueFirearm(id, "Third", "Range 5", "", admin),
                    ValidationError);
    CHECK(data.issueCount(id) == 2);
    CHECK(data.openIssueCount(id) == 0);
}

TEST_CASE("a LOST firearm is not issued, and a recovered one stays LOST")
{
    Database data;
    const int admin = data.user("armourer", "admin");
    FirearmService service(data.firearms);
    const long long lostId = data.firearm("FR-LOST", admin);
    const long long disposedId = data.firearm("FR-DISP", admin);
    const long long repairId = data.firearm("FR-REPAIR", admin);

    service.recordStatus(lostId, "LOST", "Missing", admin);
    service.dispose(disposedId, "DISP-1", "Approved", admin);
    CHECK(data.assetStatus(disposedId) == "DISPOSED");
    CHECK(number(data.db,
                 "SELECT COUNT(*) FROM firearm_events WHERE event_type = "
                 "'DISPOSAL' AND firearm_id = " +
                     std::to_string(disposedId)) == 1);
    service.recordCustody(repairId, "IN_REPAIR", "", "Bench", "Repair", admin);
    for (const long long id : {lostId, disposedId, repairId})
    {
        CHECK_THROWS_AS(service.issueFirearm(id, "Operator", "Range", "", admin),
                        ValidationError);
        CHECK(data.issueCount(id) == 0);
    }

    // Lost while issued, then physically recovered and returned.
    const long long id = data.firearm("FR-RECOVER", admin);
    service.issueFirearm(id, "Operator", "Range 2", "", admin);
    service.recordStatus(id, "LOST", "Missing from range", admin);
    const Firearm returned = service.returnFirearm(
        data.openIssueId(id), "NEEDS_INSPECTION", "Found", "Locker", admin);

    CHECK(returned.status == "LOST");
    CHECK(data.assetStatus(id) == "LOST");
    CHECK(data.custody(id) == "IN_REPAIR");
    CHECK(data.openIssueCount(id) == 0);
    REQUIRE(returned.issues.size() == 1);
    CHECK(returned.issues.front().returnCondition == "NEEDS_INSPECTION");
    CHECK_THROWS_AS(service.issueFirearm(id, "Operator", "Range", "", admin),
                    ValidationError);
}

TEST_CASE("an out-of-service firearm is not issued until it is cleared")
{
    Database data;
    const int admin = data.user("armourer", "admin");
    const int inspector = data.user("inspector", "admin");
    FirearmService service(data.firearms);
    const long long id = data.firearm("FR-OOS", admin);

    // A failed inspection withdraws the firearm in the same transaction.
    const Firearm failed = service.recordInspection(
        id, "2024-05-01", "FAIL", "2099-05-01", "INS-1", "Cracked frame",
        inspector);
    CHECK(failed.status == "OUT_OF_SERVICE");
    CHECK(data.assetStatus(id) == "OUT_OF_SERVICE");
    CHECK(failed.lastInspectionDate == "2024-05-01");
    CHECK(failed.nextInspectionDue == "2099-05-01");
    CHECK(failed.lastInspectionResult == "FAIL");
    CHECK(failed.lastInspectedBy == "inspector");
    CHECK(failed.maintenanceStatus == "PENDING");
    CHECK_FALSE(failed.clearedForService);
    CHECK_THROWS_AS(service.issueFirearm(id, "Operator", "Range", "", admin),
                    ValidationError);
    // The repository enforces the same gate for callers that skip the service.
    CHECK_THROWS_AS(data.firearms.issueFirearm(id, "Operator", "Range", "", admin),
                    ConstraintViolation);
    CHECK(data.issueCount(id) == 0);

    // Clearance is refused until maintenance is done and inspection passes.
    CHECK_THROWS_AS(service.clearForService(id, "Too early", admin),
                    ValidationError);
    CHECK_THROWS_AS(data.firearms.clearForService(id, "Too early", admin),
                    ConstraintViolation);
    service.recordMaintenance(id, "2024-05-02", "COMPLETED", "WO-1",
                              "Frame replaced", admin);
    CHECK_THROWS_AS(data.firearms.clearForService(id, "No inspection", admin),
                    ConstraintViolation);
    service.recordInspection(id, "2024-05-03", "PASS", "2099-05-03", "INS-2",
                             "Passed", inspector);

    const Firearm cleared = service.clearForService(id, "Fit for use", admin);
    CHECK(cleared.status == "ACTIVE");
    CHECK(cleared.clearedForService);
    CHECK(cleared.clearedBy == "armourer");
    CHECK(cleared.maintenanceCompletedDate == "2024-05-02");
    CHECK(number(data.db,
                 "SELECT COUNT(*) FROM firearm_events WHERE event_type = "
                 "'CLEARANCE' AND firearm_id = " + std::to_string(id)) == 1);
    CHECK(service.issueFirearm(id, "Operator", "Range", "", admin)
              .custodyStatus == "ISSUED");
}

TEST_CASE("a damaged return and an overdue inspection both block issuance")
{
    Database data;
    const int admin = data.user("armourer", "admin");
    FirearmService service(data.firearms);

    const long long damagedId = data.firearm("FR-DMG", admin);
    service.issueFirearm(damagedId, "Operator", "Range", "", admin);
    const Firearm damaged = service.returnFirearm(
        data.openIssueId(damagedId), "DAMAGED", "Broken sight", "Bench", admin);
    CHECK(damaged.status == "OUT_OF_SERVICE");
    CHECK(damaged.maintenanceStatus == "PENDING");
    CHECK_FALSE(damaged.clearedForService);

    const long long overdueId = data.firearm("FR-LATE", admin);
    service.recordInspection(overdueId, "2020-01-01", "PASS", "2020-07-01", "",
                             "Routine", admin);
    CHECK(data.assetStatus(overdueId) == "ACTIVE");
    CHECK_THROWS_AS(
        service.issueFirearm(overdueId, "Operator", "Range", "", admin),
        ValidationError);
    CHECK_THROWS_AS(
        data.firearms.issueFirearm(overdueId, "Operator", "Range", "", admin),
        ConstraintViolation);
    service.recordInspection(overdueId, "2024-01-01", "PASS", "2099-01-01", "",
                             "Routine", admin);
    CHECK(service.issueFirearm(overdueId, "Operator", "Range", "", admin)
              .custodyStatus == "ISSUED");
}

// ---- Concurrent firearm operations --------------------------------------

TEST_CASE("simultaneous issues of one firearm succeed exactly once")
{
    Database data;
    const int admin = data.user("armourer", "admin");
    const long long id = data.firearm("FR-RACE-ISSUE", admin);

    const Outcome outcome = race(
        10, lockFirearmSql(id), [&](int worker, DatabaseConnection& db)
        {
            FirearmRepository repository(db);
            repository.issueFirearm(id, "Operator " + std::to_string(worker),
                                    "Range", "", admin);
        });

    CHECK(outcome.succeeded == 1);
    CHECK(outcome.rejected == 9);
    CHECK(data.issueCount(id) == 1);
    CHECK(data.openIssueCount(id) == 1);
    CHECK(data.custody(id) == "ISSUED");
    // One REGISTERED event plus one custody change.
    CHECK(data.eventCount(id) == 2);
}

TEST_CASE("simultaneous issues through the service succeed exactly once")
{
    Database data;
    const int admin = data.user("armourer", "admin");
    const long long id = data.firearm("FR-RACE-SERVICE", admin);

    const Outcome outcome = race(
        6, lockFirearmSql(id), [&](int worker, DatabaseConnection& db)
        {
            FirearmRepository repository(db);
            FirearmService(repository).issueFirearm(
                id, "Operator " + std::to_string(worker), "Range", "", admin);
        });

    CHECK(outcome.succeeded == 1);
    CHECK(data.openIssueCount(id) == 1);
    CHECK(data.issueCount(id) == 1);
}

TEST_CASE("one issuance returned many times at once is returned once")
{
    Database data;
    const int admin = data.user("armourer", "admin");
    const long long id = data.firearm("FR-RACE-RETURN", admin);
    data.firearms.issueFirearm(id, "Operator", "Range", "", admin);
    const long long issueId = data.openIssueId(id);

    const Outcome outcome = race(
        8, lockFirearmSql(id), [&](int worker, DatabaseConnection& db)
        {
            FirearmRepository(db).returnFirearm(
                issueId, worker % 2 ? "GOOD" : "DAMAGED", "", "Safe 1", admin);
        });

    CHECK(outcome.succeeded == 1);
    CHECK(outcome.rejected == 7);
    CHECK(data.openIssueCount(id) == 0);
    CHECK(data.issueCount(id) == 1);
    CHECK(data.custody(id) != "ISSUED");
    // REGISTERED, the issue and one return.
    CHECK(data.eventCount(id) == 3);
}

TEST_CASE("an issue racing a disposal never leaves a disposed firearm issued")
{
    Database data;
    const int admin = data.user("armourer", "admin");
    const long long id = data.firearm("FR-RACE-DISPOSE", admin);

    const Outcome outcome = race(
        2, lockFirearmSql(id), [&](int worker, DatabaseConnection& db)
        {
            FirearmRepository repository(db);
            if (worker == 0)
                repository.issueFirearm(id, "Operator", "Range", "", admin);
            else
                repository.dispose(id, "DISP-1", "Approved", admin);
        });

    CHECK(outcome.succeeded == 1);
    CHECK(outcome.rejected == 1);
    if (data.assetStatus(id) == "DISPOSED")
    {
        CHECK(data.issueCount(id) == 0);
        CHECK(data.custody(id) == "IN_STORAGE");
    }
    else
    {
        CHECK(data.assetStatus(id) == "ACTIVE");
        CHECK(data.custody(id) == "ISSUED");
        CHECK(data.openIssueCount(id) == 1);
    }
}

TEST_CASE("a return racing a transfer ends in one consistent state")
{
    Database data;
    const int admin = data.user("armourer", "admin");
    const long long id = data.firearm("FR-RACE-TRANSFER", admin);
    data.firearms.issueFirearm(id, "Operator", "Range", "", admin);
    const long long issueId = data.openIssueId(id);

    race(2, lockFirearmSql(id), [&](int worker, DatabaseConnection& db)
    {
        FirearmRepository repository(db);
        if (worker == 0)
            repository.returnFirearm(issueId, "GOOD", "", "Safe 1", admin);
        else
            repository.transfer(id, "New owner", "REG-2", "Approved", admin);
    });

    // Whichever runs first, a transfer never lands while the firearm is
    // still issued, and the issuance always ends up closed.
    CHECK(data.openIssueCount(id) == 0);
    CHECK(data.custody(id) == "IN_STORAGE");
}

// ---- Firearm schema safeguards ------------------------------------------

TEST_CASE("the database allows one open issuance per firearm")
{
    Database data;
    const int admin = data.user("armourer", "admin");
    const long long id = data.firearm("FR-TRIGGER", admin);
    const std::string insert =
        "INSERT INTO firearm_issues (firearm_id, issued_to, issued_by) "
        "VALUES (" + std::to_string(id) + ", 'Operator', " +
        std::to_string(admin) + ")";

    execute(data.db, insert);
    // The trigger marks the open row, and the unique key refuses a second.
    CHECK(number(data.db, "SELECT active_firearm_id FROM firearm_issues") == id);
    CHECK_THROWS_AS(execute(data.db, insert), sql::SQLException);
    CHECK(data.issueCount(id) == 1);

    // Closing the row clears the marker, which frees the firearm for another.
    execute(data.db,
            "UPDATE firearm_issues SET returned_at = CURRENT_TIMESTAMP, "
            "received_by = " + std::to_string(admin) +
                ", return_condition = 'GOOD'");
    CHECK(number(data.db,
                 "SELECT COUNT(*) FROM firearm_issues "
                 "WHERE active_firearm_id IS NOT NULL") == 0);
    CHECK_NOTHROW(execute(data.db, insert));
    CHECK(data.issueCount(id) == 2);

    // Reopening a closed row while another is open is refused as well.
    CHECK_THROWS_AS(execute(data.db,
                            "UPDATE firearm_issues SET returned_at = NULL "
                            "WHERE returned_at IS NOT NULL"),
                    sql::SQLException);
    CHECK(data.openIssueCount(id) == 1);
}

TEST_CASE("an issuance cannot refer to a missing firearm or user")
{
    Database data;
    const int admin = data.user("armourer", "admin");
    const long long id = data.firearm("FR-FK", admin);

    CHECK_THROWS_AS(data.firearms.issueFirearm(987654, "Operator", "Range", "",
                                               admin),
                    NotFoundError);
    // An unknown acting user fails the foreign key part way through.
    CHECK_THROWS_AS(data.firearms.issueFirearm(id, "Operator", "Range", "",
                                               admin + 1000),
                    ConstraintViolation);
    CHECK(data.issueCount(id) == 0);
    CHECK(data.custody(id) == "IN_STORAGE");
    CHECK(data.db.get().getAutoCommit());
}

// ---- Firearm transaction rollback ---------------------------------------

TEST_CASE("a failure after the issue row is written undoes the issue")
{
    Database data;
    const int admin = data.user("armourer", "admin");
    const long long id = data.firearm("FR-ROLL-ISSUE", admin);
    const long long eventsBefore = data.eventCount(id);

    {   // The issue row is inserted first; the custody update then fails.
        InjectedFailure failure(data.db, "UPDATE", "firearms");
        CHECK_THROWS_AS(data.firearms.issueFirearm(id, "Operator", "Range 2",
                                                   "", admin),
                        DatabaseError);
    }
    CHECK(data.issueCount(id) == 0);
    CHECK(data.custody(id) == "IN_STORAGE");
    CHECK(data.eventCount(id) == eventsBefore);
    CHECK(data.db.get().getAutoCommit());

    {   // The custody update succeeds; only the audit event fails.
        InjectedFailure failure(data.db, "INSERT", "firearm_events");
        CHECK_THROWS_AS(data.firearms.issueFirearm(id, "Operator", "Range 2",
                                                   "", admin),
                        DatabaseError);
    }
    CHECK(data.issueCount(id) == 0);
    CHECK(data.custody(id) == "IN_STORAGE");
    CHECK(number(data.db, "SELECT COUNT(*) FROM firearms "
                          "WHERE current_custodian <> ''") == 0);
    CHECK(data.eventCount(id) == eventsBefore);

    // The connection recovers and the same issue then works.
    CHECK_NOTHROW(data.firearms.issueFirearm(id, "Operator", "Range 2", "",
                                             admin));
    CHECK(data.custody(id) == "ISSUED");
    CHECK(data.openIssueCount(id) == 1);
}

TEST_CASE("a failure while returning leaves the firearm issued")
{
    Database data;
    const int admin = data.user("armourer", "admin");
    const long long id = data.firearm("FR-ROLL-RETURN", admin);
    data.firearms.issueFirearm(id, "Operator", "Range 2", "", admin);
    const long long issueId = data.openIssueId(id);
    const long long eventsBefore = data.eventCount(id);

    {   // The issuance is closed first; the firearm update then fails.
        InjectedFailure failure(data.db, "UPDATE", "firearms");
        CHECK_THROWS_AS(data.firearms.returnFirearm(issueId, "GOOD", "", "Safe 1",
                                                    admin),
                        DatabaseError);
    }
    CHECK(data.openIssueCount(id) == 1);
    CHECK(data.custody(id) == "ISSUED");
    CHECK(data.eventCount(id) == eventsBefore);

    {   // Both updates succeed; only the audit event fails.
        InjectedFailure failure(data.db, "INSERT", "firearm_events");
        CHECK_THROWS_AS(data.firearms.returnFirearm(issueId, "DAMAGED", "",
                                                    "Bench", admin),
                        DatabaseError);
    }
    CHECK(data.openIssueCount(id) == 1);
    CHECK(data.custody(id) == "ISSUED");
    CHECK(data.text("SELECT current_custodian FROM firearms "
                    "WHERE firearm_id = " + std::to_string(id)) == "Operator");
    CHECK(number(data.db,
                 "SELECT COUNT(*) FROM firearm_issues "
                 "WHERE return_condition IS NOT NULL") == 0);
    CHECK(data.eventCount(id) == eventsBefore);
    CHECK(data.db.get().getAutoCommit());

    // The issuance is still open, so the return can be done properly.
    CHECK(data.firearms.returnFirearm(issueId, "GOOD", "", "Safe 1", admin) ==
          id);
    CHECK(data.custody(id) == "IN_STORAGE");
}

TEST_CASE("a failed registration leaves no half-created firearm")
{
    Database data;
    const int admin = data.user("armourer", "admin");
    {
        InjectedFailure failure(data.db, "INSERT", "firearm_events");
        CHECK_THROWS_AS(data.firearm("FR-ROLL-NEW", admin), DatabaseError);
    }
    CHECK(number(data.db, "SELECT COUNT(*) FROM firearms") == 0);
    CHECK_NOTHROW(data.firearm("FR-ROLL-NEW", admin));
}

int main(int argc, char** argv)
{
    try
    {
        if (environment("INVENTORY_TEST_DB_PORT").empty())
            throw std::runtime_error("INVENTORY_TEST_DB_PORT is not set.");
        DatabaseConnection db(testConfig());
        std::unique_ptr<sql::Statement> statement(db.get().createStatement());
        std::unique_ptr<sql::ResultSet> marker(statement->executeQuery(
            "SELECT COUNT(*) FROM information_schema.tables "
            "WHERE table_schema = 'inventory_db' "
            "AND table_name = 'integration_test_database'"));
        if (!marker->next() || marker->getInt(1) != 1)
            throw std::runtime_error(
                "This database is not marked as a test database.");
    }
    catch (const std::exception& ex)
    {
        std::cerr << "Integration tests not run: " << ex.what()
                  << "\nUse tests/integration/run-integration-tests.ps1.\n";
        return 1;
    }
    return doctest::Context(argc, argv).run();
}
