#include <doctest/doctest.h>

#include <map>
#include <string>

#include "application/ServiceErrors.h"
#include "application/FirearmService.h"

namespace
{
    class FakeFirearmRepository : public IFirearmRepository
    {
    public:
        std::map<long long, Firearm> firearms;
        int creates = 0;
        int updates = 0;
        long long nextId = 1;
        long long nextIssueId = 1;

        std::vector<Firearm> getAll() override
        {
            std::vector<Firearm> result;
            for (const auto& [id, firearm] : firearms)
                result.push_back(firearm);
            return result;
        }

        Firearm getById(long long id) override
        {
            const auto found = firearms.find(id);
            if (found == firearms.end())
                throw NotFoundError("Firearm not found.");
            return found->second;
        }

        long long create(const Firearm& firearm, int) override
        {
            ++creates;
            Firearm stored = firearm;
            stored.id = nextId++;
            firearms.emplace(stored.id, stored);
            addEvent(stored.id, "REGISTERED", {}, stored.assetId, {});
            return stored.id;
        }

        void update(const Firearm& firearm, int) override
        {
            ++updates;
            firearms.at(firearm.id) = firearm;
            addEvent(firearm.id, "DETAILS_UPDATED", {}, {}, {});
        }

        void recordCustody(long long id, const std::string& status,
                           const std::string& custodian,
                           const std::string& location,
                           const std::string& notes, int) override
        {
            Firearm& firearm = firearms.at(id);
            firearm.custodyStatus = status;
            firearm.currentCustodian = custodian;
            firearm.storageLocation = location;
            addEvent(id, "CUSTODY_CHANGED", {}, status, notes);
        }

        void recordStatus(long long id, const std::string& status,
                          const std::string& notes, int) override
        {
            Firearm& firearm = firearms.at(id);
            if (status == "ACTIVE" &&
                (firearm.status == "OUT_OF_SERVICE" ||
                 !firearm.clearedForService))
                throw ConstraintViolation(
                    "An out-of-service firearm can only return to service "
                    "through a recorded clearance.");
            if (status == "OUT_OF_SERVICE")
            {
                firearm.clearedForService = false;
                firearm.reinspectionRequired = true;
            }
            firearm.status = status;
            addEvent(id, "STATUS_CHANGED", {}, status, notes);
        }

        // These fakes mirror the SQL rules of FirearmRepository.
        void recordInspection(long long id, const std::string& date,
                              const std::string& result,
                              const std::string& nextDue, const std::string&,
                              const std::string& notes, int actor) override
        {
            Firearm& firearm = firearms.at(id);
            const bool passed = result == "PASS";
            firearm.lastInspectionDate = date;
            firearm.nextInspectionDue = nextDue;
            firearm.lastInspectionResult = result;
            firearm.lastInspectedBy = "User " + std::to_string(actor);
            firearm.reinspectionRequired = !passed;
            if (!passed)
            {
                firearm.clearedForService = false;
                if (firearm.status == "ACTIVE")
                    firearm.status = "OUT_OF_SERVICE";
                if (firearm.maintenanceStatus == "NONE" ||
                    firearm.maintenanceStatus == "COMPLETED")
                    firearm.maintenanceStatus = "PENDING";
            }
            addEvent(id, "INSPECTION", {}, date, notes);
        }

        void recordMaintenance(long long id, const std::string& date,
                               const std::string& maintenanceStatus,
                               const std::string&, const std::string& notes,
                               int) override
        {
            Firearm& firearm = firearms.at(id);
            const bool completed = maintenanceStatus == "COMPLETED";
            if (!completed)
            {
                if (firearm.status == "ACTIVE")
                    firearm.status = "OUT_OF_SERVICE";
                firearm.clearedForService = false;
            }
            if (!completed || firearm.status != "ACTIVE" ||
                !firearm.clearedForService)
                firearm.reinspectionRequired = true;
            if (completed)
                firearm.maintenanceCompletedDate = date;
            firearm.maintenanceStatus = maintenanceStatus;
            addEvent(id, "MAINTENANCE", {}, date, notes);
        }

        void clearForService(long long id, const std::string& notes,
                             int actor) override
        {
            Firearm& firearm = firearms.at(id);
            firearm.status = "ACTIVE";
            firearm.clearedForService = true;
            firearm.reinspectionRequired = false;
            firearm.clearedBy = "User " + std::to_string(actor);
            firearm.clearedAt = "2024-01-01 12:00:00";
            addEvent(id, "CLEARANCE", "OUT_OF_SERVICE", "ACTIVE", notes);
        }

        void transfer(long long id, const std::string& owner,
                      const std::string&, const std::string& notes,
                      int) override
        {
            Firearm& firearm = firearms.at(id);
            firearm.ownership = owner;
            firearm.status = "TRANSFERRED";
            addEvent(id, "TRANSFER", {}, owner, notes);
        }

        void dispose(long long id, const std::string&, const std::string& notes,
                     int) override
        {
            Firearm& firearm = firearms.at(id);
            firearm.status = "DISPOSED";
            addEvent(id, "DISPOSAL", {}, "DISPOSED", notes);
        }

        void issueFirearm(long long firearmId, const std::string& issuedTo,
                          const std::string& location, const std::string& remarks,
                          int) override
        {
            Firearm& firearm = firearms.at(firearmId);
            firearm.custodyStatus = "ISSUED";
            firearm.currentCustodian = issuedTo;
            firearm.storageLocation = location;
            FirearmIssue issue;
            issue.id = nextIssueId++;
            issue.firearmId = firearmId;
            issue.issuedTo = issuedTo;
            issue.issuedAt = "2024-01-01 10:00:00";
            issue.issueRemarks = remarks;
            firearm.issues.push_back(std::move(issue));
            addEvent(firearmId, "CUSTODY_CHANGED", "IN_STORAGE", "ISSUED", remarks);
        }

        long long returnFirearm(long long issueId, const std::string& condition,
                                const std::string& remarks, const std::string& location,
                                int) override
        {
            // Find the firearm that has this issue
            for (auto& [id, firearm] : firearms)
            {
                for (auto& issue : firearm.issues)
                {
                    if (issue.id == issueId)
                    {
                        if (!issue.returnedAt.empty())
                        {
                            throw ConstraintViolation(
                                "This issuance has already been returned."
                            );
                        }
                        issue.returnedAt = "2024-01-01 12:00:00";
                        issue.returnCondition = condition;
                        issue.returnRemarks = remarks;
                        firearm.custodyStatus = (condition == "GOOD") ? "IN_STORAGE" : "IN_REPAIR";
                        if (condition != "GOOD")
                        {
                            if (firearm.status == "ACTIVE")
                                firearm.status = "OUT_OF_SERVICE";
                            firearm.clearedForService = false;
                            firearm.reinspectionRequired = true;
                            if (condition == "DAMAGED" &&
                                (firearm.maintenanceStatus == "NONE" ||
                                 firearm.maintenanceStatus == "COMPLETED"))
                                firearm.maintenanceStatus = "PENDING";
                        }
                        firearm.currentCustodian.clear();
                        firearm.storageLocation = location;
                        addEvent(id, "CUSTODY_CHANGED", "ISSUED",
                                 firearm.custodyStatus, remarks);
                        return id;
                    }
                }
            }
            throw NotFoundError("Firearm issuance record not found.");
        }

    private:
        void addEvent(long long id, const std::string& type,
                      const std::string& previous, const std::string& next,
                      const std::string& notes)
        {
            firearms.at(id).events.push_back(
                FirearmEvent{0, type, previous, next, {}, notes, "Admin", {}});
        }
    };

    Firearm validFirearm()
    {
        Firearm firearm;
        firearm.assetId = "FR-001";
        firearm.manufacturer = "Acme";
        firearm.model = "Model A";
        firearm.serialNumber = "SERIAL-001";
        firearm.caliber = "9mm";
        firearm.acquisitionDate = "2024-02-29";
        firearm.acquisitionSource = "Supplier invoice 102";
        firearm.ownership = "Company";
        firearm.registrationReference = "REG-1";
        firearm.storageLocation = "Safe 1";
        return firearm;
    }
}

TEST_CASE("firearm registration requires an individually identifiable record")
{
    FakeFirearmRepository repository;
    FirearmService service(repository);
    Firearm first = service.createFirearm(validFirearm(), 4);
    CHECK(first.id == 1);
    CHECK(first.serialNumber == "SERIAL-001");
    CHECK(first.events.size() == 1);
    CHECK(first.events.front().type == "REGISTERED");

    Firearm invalid = validFirearm();
    invalid.serialNumber.clear();
    CHECK_THROWS_AS(service.createFirearm(invalid, 4), ValidationError);
    CHECK(repository.creates == 1);
}

TEST_CASE("firearm dates and restricted lifecycle actions are validated")
{
    FakeFirearmRepository repository;
    FirearmService service(repository);
    Firearm invalid = validFirearm();
    invalid.acquisitionDate = "2025-02-29";
    CHECK_THROWS_AS(service.createFirearm(invalid, 4), ValidationError);
    CHECK(repository.creates == 0);

    const Firearm firearm = service.createFirearm(validFirearm(), 4);
    const Firearm disposed =
        service.dispose(firearm.id, "DISP-1", "Approved disposal", 4);
    CHECK(disposed.status == "DISPOSED");
    CHECK_THROWS_AS(
        service.recordStatus(firearm.id, "ACTIVE", "Reopen", 4),
        ValidationError);
    CHECK_THROWS_AS(
        service.updateFirearm(disposed, 4),
        ValidationError);
}

TEST_CASE("firearm custody changes reject direct issuance")
{
    FakeFirearmRepository repository;
    FirearmService service(repository);
    Firearm firearm = service.createFirearm(validFirearm(), 4);
    CHECK_THROWS_AS(
        service.recordCustody(
            firearm.id,
            "ISSUED",
            "Range operator",
            "Range 2",
            "Authorized issue",
            4),
        ValidationError);
    CHECK(service.getFirearm(firearm.id).custodyStatus == "IN_STORAGE");
}

TEST_CASE("firearm issuance records the recipient and switches custody to issued")
{
    FakeFirearmRepository repository;
    FirearmService service(repository);
    Firearm firearm = service.createFirearm(validFirearm(), 4);
    CHECK(firearm.custodyStatus == "IN_STORAGE");

    Firearm issued = service.issueFirearm(firearm.id, "Range operator",
                                          "Range 2", "Authorized issue", 4);
    CHECK(issued.custodyStatus == "ISSUED");
    CHECK(issued.currentCustodian == "Range operator");
    CHECK(issued.storageLocation == "Range 2");
    REQUIRE(issued.issues.size() == 1);
    CHECK(issued.issues.front().issuedTo == "Range operator");
    CHECK(issued.issues.front().issueRemarks == "Authorized issue");
    CHECK(issued.issues.front().returnedAt.empty());
    REQUIRE(issued.events.size() == 2);
    CHECK(issued.events.back().type == "CUSTODY_CHANGED");
}

TEST_CASE("firearm return updates the issuance record and restores custody")
{
    FakeFirearmRepository repository;
    FirearmService service(repository);
    Firearm firearm = service.createFirearm(validFirearm(), 4);
    firearm = service.issueFirearm(firearm.id, "Range operator",
                                   "Range 2", "Authorized issue", 4);
    const long long issueId = firearm.issues.front().id;

    Firearm returned =
        service.returnFirearm(issueId, "GOOD", "Back in good order", "Safe 1", 4);
    CHECK(returned.custodyStatus == "IN_STORAGE");
    CHECK(returned.currentCustodian.empty());
    CHECK(returned.storageLocation == "Safe 1");
    REQUIRE(returned.issues.size() == 1);
    CHECK_FALSE(returned.issues.front().returnedAt.empty());
    CHECK(returned.issues.front().returnCondition == "GOOD");
    CHECK(returned.issues.front().returnRemarks == "Back in good order");
}

TEST_CASE("firearm return in non-good condition moves custody to repair")
{
    FakeFirearmRepository repository;
    FirearmService service(repository);
    Firearm firearm = service.createFirearm(validFirearm(), 4);
    firearm = service.issueFirearm(firearm.id, "Range operator",
                                   "Range 2", "Authorized issue", 4);
    const long long issueId = firearm.issues.front().id;

    Firearm returned =
        service.returnFirearm(issueId, "DAMAGED", "Needs repair", "Bench 3", 4);
    CHECK(returned.custodyStatus == "IN_REPAIR");
    CHECK(returned.currentCustodian.empty());
    CHECK(returned.issues.front().returnCondition == "DAMAGED");
    CHECK(returned.issues.front().returnRemarks == "Needs repair");
}

TEST_CASE("firearm marked lost can be returned and remains lost until explicitly restored")
{
    FakeFirearmRepository repository;
    FirearmService service(repository);
    Firearm firearm = service.createFirearm(validFirearm(), 4);
    firearm = service.issueFirearm(firearm.id, "Range operator",
                                   "Range 2", "Authorized issue", 4);
    const long long issueId = firearm.issues.front().id;

    // Administrator marks the issued firearm as LOST
    Firearm lostFirearm = service.recordStatus(firearm.id, "LOST", "Reported missing", 4);
    CHECK(lostFirearm.status == "LOST");
    CHECK(lostFirearm.custodyStatus == "ISSUED"); // Still issued to the custodian

    // Firearm is recovered and returned - return should succeed even though status is LOST
    Firearm returned = service.returnFirearm(issueId, "NEEDS_INSPECTION", "Recovered firearm", "Evidence locker", 4);
    CHECK(returned.status == "LOST"); // Status remains LOST after return
    CHECK(returned.custodyStatus == "IN_REPAIR"); // Custody changes based on return condition
    CHECK(returned.currentCustodian.empty());
    CHECK(returned.storageLocation == "Evidence locker");
    REQUIRE(returned.issues.size() == 1);
    CHECK_FALSE(returned.issues.front().returnedAt.empty());
    CHECK(returned.issues.front().returnCondition == "NEEDS_INSPECTION");

    // It came back needing inspection, so marking it ACTIVE cannot skip the
    // clearance: it lands OUT_OF_SERVICE until inspected and cleared.
    Firearm restored = service.recordStatus(returned.id, "ACTIVE", "Verified functional after recovery", 4);
    CHECK(restored.status == "OUT_OF_SERVICE");
    CHECK_FALSE(restored.clearedForService);
    CHECK(restored.custodyStatus == "IN_REPAIR"); // Custody unchanged
}

TEST_CASE("ownership changes must use the dedicated transfer record")
{
    FakeFirearmRepository repository;
    FirearmService service(repository);
    Firearm firearm = service.createFirearm(validFirearm(), 4);
    firearm.ownership = "Different owner";
    CHECK_THROWS_WITH_AS(
        service.updateFirearm(firearm, 4),
        "Use the firearm transfer action to change ownership.",
        ValidationError);
    CHECK(repository.updates == 0);

    const Firearm transferred =
        service.transfer(firearm.id, "Different owner", "REG-2",
                        "Approved transfer", 4);
    CHECK(transferred.status == "TRANSFERRED");
    CHECK(transferred.ownership == "Different owner");
    CHECK(transferred.events.back().type == "TRANSFER");
}

TEST_CASE("issued firearms cannot be transferred or disposed until returned")
{
    FakeFirearmRepository repository;
    FirearmService service(repository);
    Firearm firearm = service.createFirearm(validFirearm(), 4);
    firearm = service.issueFirearm(firearm.id, "Range operator",
                                   "Range 2", "Authorized issue", 4);
    REQUIRE(firearm.custodyStatus == "ISSUED");

    CHECK_THROWS_WITH_AS(
        service.transfer(firearm.id, "Different owner", "REG-2",
                         "Approved transfer", 4),
        "An issued firearm cannot be transferred or disposed. "
        "Record its return first.",
        ValidationError);
    CHECK_THROWS_WITH_AS(
        service.dispose(firearm.id, "DISP-1", "Approved disposal", 4),
        "An issued firearm cannot be transferred or disposed. "
        "Record its return first.",
        ValidationError);

    const Firearm stillIssued = service.getFirearm(firearm.id);
    CHECK(stillIssued.status == "ACTIVE");
    CHECK(stillIssued.custodyStatus == "ISSUED");
    CHECK(stillIssued.ownership == "Company");

    const long long issueId = firearm.issues.front().id;
    service.returnFirearm(issueId, "GOOD", "Back in good order", "Safe 1", 4);
    const Firearm transferred =
        service.transfer(firearm.id, "Different owner", "REG-2",
                         "Approved transfer", 4);
    CHECK(transferred.status == "TRANSFERRED");
}

// ---- Issuance and return lifecycle: rejected paths ------------------------

namespace
{
    // A registered firearm plus the service and repository that hold it.
    struct Lifecycle
    {
        FakeFirearmRepository repository;
        FirearmService service{repository};
        Firearm firearm;

        Lifecycle() { firearm = service.createFirearm(validFirearm(), 4); }

        Firearm issue()
        {
            return service.issueFirearm(firearm.id, "Range operator", "Range 2",
                                        "Authorized issue", 4);
        }

        // Issues the firearm and returns it in the given condition.
        Firearm issueAndReturn(const std::string& condition)
        {
            const Firearm issued = issue();
            return service.returnFirearm(issued.issues.front().id, condition,
                                         "Returned", "Safe 1", 4);
        }

        // Asserts the stored record was left exactly as it was.
        void requireUnchanged(const Firearm& before)
        {
            const Firearm after = service.getFirearm(before.id);
            CHECK(after.status == before.status);
            CHECK(after.custodyStatus == before.custodyStatus);
            CHECK(after.currentCustodian == before.currentCustodian);
            CHECK(after.storageLocation == before.storageLocation);
            CHECK(after.issues.size() == before.issues.size());
            CHECK(after.events.size() == before.events.size());
        }
    };
}

TEST_CASE("an already issued firearm cannot be issued again")
{
    Lifecycle lifecycle;
    const Firearm issued = lifecycle.issue();

    CHECK_THROWS_WITH_AS(
        lifecycle.service.issueFirearm(issued.id, "Someone else", "Range 3",
                                       "Second issue", 4),
        "Only firearms in storage can be issued.", ValidationError);
    lifecycle.requireUnchanged(issued);
    CHECK(lifecycle.service.getFirearm(issued.id).currentCustodian ==
          "Range operator");
}

TEST_CASE("a firearm under repair cannot be issued")
{
    Lifecycle lifecycle;
    const Firearm inRepair = lifecycle.service.recordCustody(
        lifecycle.firearm.id, "IN_REPAIR", "", "Bench 3", "Sent for repair", 4);
    REQUIRE(inRepair.custodyStatus == "IN_REPAIR");

    CHECK_THROWS_WITH_AS(
        lifecycle.service.issueFirearm(inRepair.id, "Range operator", "Range 2",
                                       "", 4),
        "Only firearms in storage can be issued.", ValidationError);
    lifecycle.requireUnchanged(inRepair);
}

TEST_CASE("a firearm in transit cannot be issued")
{
    Lifecycle lifecycle;
    const Firearm inTransit = lifecycle.service.recordCustody(
        lifecycle.firearm.id, "IN_TRANSIT", "Courier", "Depot", "Moving", 4);

    CHECK_THROWS_AS(
        lifecycle.service.issueFirearm(inTransit.id, "Range operator",
                                       "Range 2", "", 4),
        ValidationError);
    lifecycle.requireUnchanged(inTransit);
}

TEST_CASE("a LOST firearm cannot be issued")
{
    Lifecycle lifecycle;
    const Firearm lost = lifecycle.service.recordStatus(
        lifecycle.firearm.id, "LOST", "Reported missing", 4);
    REQUIRE(lost.status == "LOST");

    CHECK_THROWS_WITH_AS(
        lifecycle.service.issueFirearm(lost.id, "Range operator", "Range 2",
                                       "", 4),
        "Only active firearms can be issued.", ValidationError);
    lifecycle.requireUnchanged(lost);
}

TEST_CASE("a disposed firearm cannot be issued")
{
    Lifecycle lifecycle;
    const Firearm disposed = lifecycle.service.dispose(
        lifecycle.firearm.id, "DISP-1", "Approved disposal", 4);
    REQUIRE(disposed.status == "DISPOSED");

    CHECK_THROWS_WITH_AS(
        lifecycle.service.issueFirearm(disposed.id, "Range operator",
                                       "Range 2", "", 4),
        "Only active firearms can be issued.", ValidationError);
    lifecycle.requireUnchanged(disposed);
}

TEST_CASE("a transferred firearm cannot be issued")
{
    Lifecycle lifecycle;
    const Firearm transferred = lifecycle.service.transfer(
        lifecycle.firearm.id, "Different owner", "REG-2", "Approved transfer",
        4);

    CHECK_THROWS_AS(
        lifecycle.service.issueFirearm(transferred.id, "Range operator",
                                       "Range 2", "", 4),
        ValidationError);
    lifecycle.requireUnchanged(transferred);
}

TEST_CASE("issuing rejects bad input and unknown firearms")
{
    Lifecycle lifecycle;
    CHECK_THROWS_AS(lifecycle.service.issueFirearm(
                        lifecycle.firearm.id, "  ", "Range 2", "", 4),
                    ValidationError);
    CHECK_THROWS_AS(lifecycle.service.issueFirearm(
                        lifecycle.firearm.id, "Operator", "  ", "", 4),
                    ValidationError);
    CHECK_THROWS_AS(lifecycle.service.issueFirearm(
                        lifecycle.firearm.id, "Operator", "Range 2", "", 0),
                    ValidationError);
    CHECK_THROWS_AS(lifecycle.service.issueFirearm(0, "Operator", "Range 2",
                                                   "", 4),
                    ValidationError);
    CHECK_THROWS_AS(lifecycle.service.issueFirearm(999, "Operator", "Range 2",
                                                   "", 4),
                    NotFoundError);
    CHECK(lifecycle.service.getFirearm(lifecycle.firearm.id).issues.empty());
}

TEST_CASE("returning an unknown issuance is rejected")
{
    Lifecycle lifecycle;
    const Firearm issued = lifecycle.issue();

    CHECK_THROWS_AS(
        lifecycle.service.returnFirearm(9999, "GOOD", "", "Safe 1", 4),
        NotFoundError);
    CHECK_THROWS_AS(
        lifecycle.service.returnFirearm(0, "GOOD", "", "Safe 1", 4),
        ValidationError);
    CHECK_THROWS_AS(
        lifecycle.service.returnFirearm(-5, "GOOD", "", "Safe 1", 4),
        ValidationError);
    lifecycle.requireUnchanged(issued);
}

TEST_CASE("the same issuance cannot be returned twice")
{
    Lifecycle lifecycle;
    const Firearm issued = lifecycle.issue();
    const long long issueId = issued.issues.front().id;
    const Firearm returned =
        lifecycle.service.returnFirearm(issueId, "GOOD", "First", "Safe 1", 4);
    REQUIRE(returned.custodyStatus == "IN_STORAGE");

    CHECK_THROWS_WITH_AS(
        lifecycle.service.returnFirearm(issueId, "DAMAGED", "Second", "Bench 3",
                                        4),
        "This issuance has already been returned.", ConstraintViolation);

    // The first return stands: the second attempt changed nothing.
    lifecycle.requireUnchanged(returned);
    const Firearm after = lifecycle.service.getFirearm(returned.id);
    CHECK(after.issues.front().returnCondition == "GOOD");
    CHECK(after.issues.front().returnRemarks == "First");
}

TEST_CASE("a return with an invalid condition is rejected")
{
    Lifecycle lifecycle;
    const Firearm issued = lifecycle.issue();
    const long long issueId = issued.issues.front().id;

    for (const char* condition :
         {"", "   ", "good", "BROKEN", "IN_REPAIR", "GOOD; DROP TABLE"})
    {
        INFO("condition: '" << condition << "'");
        CHECK_THROWS_WITH_AS(
            lifecycle.service.returnFirearm(issueId, condition, "", "Safe 1", 4),
            "Return condition is invalid.", ValidationError);
    }
    CHECK_THROWS_AS(
        lifecycle.service.returnFirearm(issueId, "GOOD", "", "  ", 4),
        ValidationError);
    CHECK_THROWS_AS(
        lifecycle.service.returnFirearm(issueId, "GOOD", "", "Safe 1", 0),
        ValidationError);

    // Still issued, so a valid return afterwards works.
    lifecycle.requireUnchanged(issued);
    CHECK(lifecycle.service.getFirearm(issued.id).issues.front()
              .returnedAt.empty());
    CHECK(lifecycle.service.returnFirearm(issueId, "GOOD", "", "Safe 1", 4)
              .custodyStatus == "IN_STORAGE");
}

TEST_CASE("an issued firearm cannot be transferred")
{
    Lifecycle lifecycle;
    const Firearm issued = lifecycle.issue();

    CHECK_THROWS_WITH_AS(
        lifecycle.service.transfer(issued.id, "Different owner", "REG-2",
                                   "Approved transfer", 4),
        "An issued firearm cannot be transferred or disposed. "
        "Record its return first.",
        ValidationError);
    lifecycle.requireUnchanged(issued);
    CHECK(lifecycle.service.getFirearm(issued.id).ownership == "Company");
}

TEST_CASE("an issued firearm cannot be disposed")
{
    Lifecycle lifecycle;
    const Firearm issued = lifecycle.issue();

    CHECK_THROWS_WITH_AS(
        lifecycle.service.dispose(issued.id, "DISP-1", "Approved disposal", 4),
        "An issued firearm cannot be transferred or disposed. "
        "Record its return first.",
        ValidationError);
    lifecycle.requireUnchanged(issued);
    CHECK(lifecycle.service.getFirearm(issued.id).status == "ACTIVE");
}

TEST_CASE("an issued firearm cannot leave issued custody by a direct change")
{
    Lifecycle lifecycle;
    const Firearm issued = lifecycle.issue();

    CHECK_THROWS_AS(
        lifecycle.service.recordCustody(issued.id, "IN_STORAGE", "", "Safe 1",
                                        "Skip the return", 4),
        ValidationError);
    lifecycle.requireUnchanged(issued);
}

// ---- Issuance and return lifecycle: accepted paths ------------------------

TEST_CASE("a LOST firearm that is physically recovered is returned and stays LOST")
{
    for (const char* condition : {"GOOD", "DAMAGED", "NEEDS_INSPECTION"})
    {
        INFO("return condition: " << condition);
        Lifecycle lifecycle;
        const Firearm issued = lifecycle.issue();
        lifecycle.service.recordStatus(issued.id, "LOST", "Reported missing", 4);

        const Firearm returned = lifecycle.service.returnFirearm(
            issued.issues.front().id, condition, "Recovered", "Evidence locker",
            4);

        CHECK(returned.status == "LOST");
        CHECK(returned.currentCustodian.empty());
        CHECK(returned.storageLocation == "Evidence locker");
        REQUIRE(returned.issues.size() == 1);
        CHECK_FALSE(returned.issues.front().returnedAt.empty());
        CHECK(returned.issues.front().returnCondition == condition);
        CHECK(returned.events.back().type == "CUSTODY_CHANGED");

        // Recovery alone does not make it issuable again.
        CHECK_THROWS_AS(
            lifecycle.service.issueFirearm(returned.id, "Range operator",
                                           "Range 2", "", 4),
            ValidationError);
    }
}

TEST_CASE("a successfully returned firearm can be issued again")
{
    Lifecycle lifecycle;
    const Firearm returned = lifecycle.issueAndReturn("GOOD");
    REQUIRE(returned.custodyStatus == "IN_STORAGE");

    const Firearm reissued = lifecycle.service.issueFirearm(
        returned.id, "Second operator", "Range 4", "Second issue", 4);

    CHECK(reissued.custodyStatus == "ISSUED");
    CHECK(reissued.currentCustodian == "Second operator");
    CHECK(reissued.storageLocation == "Range 4");
    // Issuances are kept as a history: one closed, one open.
    REQUIRE(reissued.issues.size() == 2);
    long long openId = 0;
    int open = 0;
    int closed = 0;
    for (const FirearmIssue& issue : reissued.issues)
    {
        if (issue.returnedAt.empty())
        {
            ++open;
            openId = issue.id;
        }
        else
            ++closed;
    }
    CHECK(open == 1);
    CHECK(closed == 1);
    CHECK(openId != returned.issues.front().id);

    // The first issuance is closed for good; only the new one can be returned.
    CHECK_THROWS_AS(
        lifecycle.service.returnFirearm(returned.issues.front().id, "GOOD", "",
                                        "Safe 1", 4),
        ConstraintViolation);
    CHECK(lifecycle.service.returnFirearm(openId, "GOOD", "", "Safe 1", 4)
              .custodyStatus == "IN_STORAGE");
}

TEST_CASE("a damaged firearm cannot be issued again until it is back in storage")
{
    Lifecycle lifecycle;
    const Firearm damaged = lifecycle.issueAndReturn("DAMAGED");
    REQUIRE(damaged.custodyStatus == "IN_REPAIR");

    CHECK_THROWS_WITH_AS(
        lifecycle.service.issueFirearm(damaged.id, "Range operator", "Range 2",
                                       "", 4),
        "This firearm is out of service and cannot be issued until an "
        "authorized user records its clearance.",
        ValidationError);
    lifecycle.requireUnchanged(damaged);

    // After repair it goes back to storage through an ordinary custody change,
    // but a damaged return took it out of service: it still needs clearance.
    lifecycle.service.recordCustody(damaged.id, "IN_STORAGE", "", "Safe 1",
                                    "Repaired", 4);
    CHECK_THROWS_AS(lifecycle.service.issueFirearm(
                        damaged.id, "Range operator", "Range 2", "", 4),
                    ValidationError);
    lifecycle.service.recordMaintenance(damaged.id, "2024-03-01", "COMPLETED",
                                        "", "Repaired", 4);
    lifecycle.service.recordInspection(damaged.id, "2024-03-02", "PASS", "", "",
                                       "Function test passed", 4);
    lifecycle.service.clearForService(damaged.id, "Cleared by armorer", 4);
    CHECK(lifecycle.service
              .issueFirearm(damaged.id, "Range operator", "Range 2", "", 4)
              .custodyStatus == "ISSUED");
}

TEST_CASE("a firearm returned for inspection cannot be issued until cleared")
{
    Lifecycle lifecycle;
    const Firearm returned = lifecycle.issueAndReturn("NEEDS_INSPECTION");
    REQUIRE(returned.custodyStatus == "IN_REPAIR");
    CHECK_THROWS_AS(
        lifecycle.service.issueFirearm(returned.id, "Range operator", "Range 2",
                                       "", 4),
        ValidationError);
}

// ---- Inspection, maintenance and out-of-service controls -------------------

TEST_CASE("a new firearm is cleared for service with no inspection on file")
{
    Lifecycle lifecycle;
    const Firearm firearm = lifecycle.firearm;
    CHECK(firearm.status == "ACTIVE");
    CHECK(firearm.clearedForService);
    CHECK(firearm.maintenanceStatus == "NONE");
    CHECK(firearm.lastInspectionDate.empty());
}

TEST_CASE("a passing inspection records the schedule and keeps the firearm in service")
{
    Lifecycle lifecycle;
    const Firearm inspected = lifecycle.service.recordInspection(
        lifecycle.firearm.id, "2024-05-01", "PASS", "2099-05-01", "INS-1",
        "All good", 9);
    CHECK(inspected.status == "ACTIVE");
    CHECK(inspected.clearedForService);
    CHECK(inspected.lastInspectionDate == "2024-05-01");
    CHECK(inspected.nextInspectionDue == "2099-05-01");
    CHECK(inspected.lastInspectionResult == "PASS");
    CHECK(inspected.lastInspectedBy == "User 9");
    CHECK(lifecycle.service
              .issueFirearm(inspected.id, "Range operator", "Range 2", "", 4)
              .custodyStatus == "ISSUED");
}

TEST_CASE("inspection input is validated")
{
    Lifecycle lifecycle;
    const long long id = lifecycle.firearm.id;
    CHECK_THROWS_AS(lifecycle.service.recordInspection(
                        id, "2024-05-01", "MAYBE", "", "", "Notes", 4),
                    ValidationError);
    CHECK_THROWS_AS(lifecycle.service.recordInspection(
                        id, "2024-05-01", "pass", "", "", "Notes", 4),
                    ValidationError);
    CHECK_THROWS_AS(lifecycle.service.recordInspection(
                        id, "2024-05-01", "PASS", "2024-13-01", "", "Notes", 4),
                    ValidationError);
    CHECK_THROWS_AS(lifecycle.service.recordInspection(
                        id, "2024-05-01", "PASS", "2024-04-30", "", "Notes", 4),
                    ValidationError);
    CHECK_THROWS_AS(lifecycle.service.recordInspection(
                        id, "2024-05-01", "PASS", "", "", "  ", 4),
                    ValidationError);
    CHECK(lifecycle.service.getFirearm(id).lastInspectionDate.empty());
}

TEST_CASE("a failed inspection takes an active firearm out of service")
{
    for (const char* result : {"FAIL", "NEEDS_MAINTENANCE"})
    {
        INFO("result: " << result);
        Lifecycle lifecycle;
        const Firearm failed = lifecycle.service.recordInspection(
            lifecycle.firearm.id, "2024-05-01", result, "", "INS-2",
            "Cracked slide", 4);
        CHECK(failed.status == "OUT_OF_SERVICE");
        CHECK_FALSE(failed.clearedForService);
        CHECK(failed.maintenanceStatus == "PENDING");

        CHECK_THROWS_WITH_AS(
            lifecycle.service.issueFirearm(failed.id, "Range operator",
                                           "Range 2", "", 4),
            "This firearm is out of service and cannot be issued until an "
            "authorized user records its clearance.",
            ValidationError);
        CHECK(lifecycle.service.getFirearm(failed.id).custodyStatus ==
              "IN_STORAGE");
    }
}

TEST_CASE("an out-of-service firearm cannot be set ACTIVE directly")
{
    Lifecycle lifecycle;
    lifecycle.service.recordStatus(lifecycle.firearm.id, "OUT_OF_SERVICE",
                                   "Suspected defect", 4);
    CHECK_THROWS_AS(lifecycle.service.recordStatus(lifecycle.firearm.id,
                                                   "ACTIVE", "Reopen", 4),
                    ValidationError);
    CHECK(lifecycle.service.getFirearm(lifecycle.firearm.id).status ==
          "OUT_OF_SERVICE");
    // A reason is mandatory when withdrawing a firearm.
    Lifecycle other;
    CHECK_THROWS_AS(other.service.recordStatus(other.firearm.id,
                                               "OUT_OF_SERVICE", "", 4),
                    ValidationError);
}

TEST_CASE("clearance needs completed maintenance and a passing re-inspection")
{
    Lifecycle lifecycle;
    const long long id = lifecycle.firearm.id;
    lifecycle.service.recordInspection(id, "2024-05-01", "FAIL", "", "",
                                       "Worn barrel", 4);

    // Open maintenance blocks clearance.
    CHECK_THROWS_AS(lifecycle.service.clearForService(id, "Cleared", 4),
                    ValidationError);
    lifecycle.service.recordMaintenance(id, "2024-05-02", "IN_PROGRESS", "",
                                        "Barrel replacement started", 4);
    CHECK_THROWS_AS(lifecycle.service.clearForService(id, "Cleared", 4),
                    ValidationError);

    // Completed maintenance alone is not enough: it must pass inspection.
    const Firearm repaired = lifecycle.service.recordMaintenance(
        id, "2024-05-03", "COMPLETED", "WO-7", "Barrel replaced", 4);
    CHECK(repaired.maintenanceStatus == "COMPLETED");
    CHECK(repaired.maintenanceCompletedDate == "2024-05-03");
    CHECK(repaired.status == "OUT_OF_SERVICE");
    CHECK_THROWS_WITH_AS(
        lifecycle.service.clearForService(id, "Cleared", 4),
        "A passing inspection must be recorded before the firearm can be "
        "cleared.",
        ValidationError);

    // A failing re-inspection keeps it withheld.
    lifecycle.service.recordInspection(id, "2024-05-04", "FAIL", "", "",
                                       "Still misfeeds", 4);
    CHECK_THROWS_AS(lifecycle.service.clearForService(id, "Cleared", 4),
                    ValidationError);

    lifecycle.service.recordMaintenance(id, "2024-05-05", "COMPLETED", "",
                                        "Feed ramp adjusted", 4);
    lifecycle.service.recordInspection(id, "2024-05-06", "PASS", "2099-01-01",
                                       "", "Function test passed", 4);
    CHECK_THROWS_AS(lifecycle.service.clearForService(id, "  ", 4),
                    ValidationError);

    const Firearm cleared =
        lifecycle.service.clearForService(id, "Cleared by armorer", 11);
    CHECK(cleared.status == "ACTIVE");
    CHECK(cleared.clearedForService);
    CHECK_FALSE(cleared.reinspectionRequired);
    CHECK(cleared.clearedBy == "User 11");
    CHECK(cleared.events.back().type == "CLEARANCE");
    CHECK(lifecycle.service
              .issueFirearm(id, "Range operator", "Range 2", "", 4)
              .custodyStatus == "ISSUED");
}

TEST_CASE("only an out-of-service firearm can be cleared")
{
    Lifecycle lifecycle;
    CHECK_THROWS_AS(
        lifecycle.service.clearForService(lifecycle.firearm.id, "Cleared", 4),
        ValidationError);
    CHECK_THROWS_AS(lifecycle.service.clearForService(0, "Cleared", 4),
                    ValidationError);
    CHECK_THROWS_AS(
        lifecycle.service.clearForService(lifecycle.firearm.id, "Cleared", 0),
        ValidationError);
    CHECK_THROWS_AS(lifecycle.service.clearForService(999, "Cleared", 4),
                    NotFoundError);
}

TEST_CASE("open maintenance withdraws an active firearm from service")
{
    Lifecycle lifecycle;
    const Firearm pending = lifecycle.service.recordMaintenance(
        lifecycle.firearm.id, "2024-06-01", "PENDING", "WO-1",
        "Scheduled overhaul", 4);
    CHECK(pending.status == "OUT_OF_SERVICE");
    CHECK_FALSE(pending.clearedForService);
    CHECK_THROWS_AS(lifecycle.service.issueFirearm(
                        pending.id, "Range operator", "Range 2", "", 4),
                    ValidationError);
    CHECK_THROWS_AS(lifecycle.service.recordMaintenance(
                        pending.id, "2024-06-01", "DONE", "", "Notes", 4),
                    ValidationError);
}

TEST_CASE("completing maintenance on a firearm in service changes nothing else")
{
    Lifecycle lifecycle;
    const Firearm done = lifecycle.service.recordMaintenance(
        lifecycle.firearm.id, "2024-06-01", "COMPLETED", "WO-2", "Cleaned", 4);
    CHECK(done.status == "ACTIVE");
    CHECK(done.clearedForService);
    CHECK_FALSE(done.reinspectionRequired);
    CHECK(done.maintenanceCompletedDate == "2024-06-01");
}

TEST_CASE("an overdue inspection blocks issuance until a new inspection passes")
{
    Lifecycle lifecycle;
    const long long id = lifecycle.firearm.id;
    lifecycle.service.recordInspection(id, "2020-01-01", "PASS", "2020-07-01",
                                       "", "Routine", 4);
    CHECK_THROWS_WITH_AS(
        lifecycle.service.issueFirearm(id, "Range operator", "Range 2", "", 4),
        "The scheduled inspection for this firearm is overdue. "
        "Record a passing inspection before issuing.",
        ValidationError);

    lifecycle.service.recordInspection(id, "2024-01-01", "PASS", "2099-01-01",
                                       "", "Routine", 4);
    CHECK(lifecycle.service
              .issueFirearm(id, "Range operator", "Range 2", "", 4)
              .custodyStatus == "ISSUED");
}

TEST_CASE("a firearm returned as needing inspection is out of service until cleared")
{
    Lifecycle lifecycle;
    const Firearm returned = lifecycle.issueAndReturn("NEEDS_INSPECTION");
    CHECK(returned.status == "OUT_OF_SERVICE");
    CHECK_FALSE(returned.clearedForService);
    CHECK(returned.reinspectionRequired);

    lifecycle.service.recordCustody(returned.id, "IN_STORAGE", "", "Safe 1",
                                    "Inspected on site", 4);
    CHECK_THROWS_AS(lifecycle.service.issueFirearm(
                        returned.id, "Range operator", "Range 2", "", 4),
                    ValidationError);
    lifecycle.service.recordInspection(returned.id, "2024-07-01", "PASS", "",
                                       "", "No fault found", 4);
    lifecycle.service.clearForService(returned.id, "Cleared", 4);
    CHECK(lifecycle.service
              .issueFirearm(returned.id, "Range operator", "Range 2", "", 4)
              .custodyStatus == "ISSUED");
}

TEST_CASE("a firearm returned in good condition stays in service")
{
    Lifecycle lifecycle;
    const Firearm returned = lifecycle.issueAndReturn("GOOD");
    CHECK(returned.status == "ACTIVE");
    CHECK(returned.clearedForService);
}

TEST_CASE("an out-of-service firearm can still be moved to repair or disposed")
{
    Lifecycle lifecycle;
    const long long id = lifecycle.firearm.id;
    lifecycle.service.recordInspection(id, "2024-05-01", "FAIL", "", "",
                                       "Beyond repair", 4);
    CHECK(lifecycle.service
              .recordCustody(id, "IN_REPAIR", "", "Bench 3", "To workshop", 4)
              .custodyStatus == "IN_REPAIR");
    CHECK(lifecycle.service.dispose(id, "DISP-9", "Beyond repair", 4).status ==
          "DISPOSED");
}
