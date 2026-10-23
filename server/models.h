#pragma once

#include <cstdint>
#include <optional>
#include <string>
#include <vector>

namespace models {

using Id = std::int64_t;

struct Client {
    Id clientID = 0;
    std::string clientName;
    bool deleted = false;

    Client() = default;
    Client(Id clientID, std::string clientName);
};

struct Project {
    Id projectID = 0;
    Id clientID = 0;
    std::string projectName;
    bool deleted = false;
    double totalCost = 0.0;

    Project() = default;
    Project(Id projectID, Id clientID, std::string projectName);
};

struct Employee {
    Id fID = 0;
    std::string fName;
    double fCost = 0.0;
    bool deleted = false;

    Employee() = default;
    Employee(Id fID, std::string fName, double fCost);
};

struct Equipment {
    Id eqID = 0;
    std::string eqName;
    bool deleted = false;
    double eqCostParado = 0.0;
    double eqCostFuncionamento = 0.0;

    Equipment() = default;
    Equipment(Id eqID, std::string eqName);
};

struct EntrySummary {
    Id entryID = 0;
    std::string entryDate;
    double employeeCost = 0.0;
    double activityCost = 0.0;
    double equipmentCost = 0.0;
    std::string projectName;
    std::string clientName;
    std::optional<std::string> entryObs;
};

struct EntryActivity {
    Id entryActivID = 0;
    Id entryID = 0;
    std::string entryActivDesc;
    double entryActivCost = 0.0;

    EntryActivity() = default;
    EntryActivity(Id entryActivID, Id entryID, std::string entryActivDesc,
                  double entryActivCost);
};

struct EntryEmployee {
    Id entryID = 0;
    Id fID = 0;
    double entryFDuration = 0.0;
    double entryFCost = 0.0;

    EntryEmployee() = default;
    EntryEmployee(Id entryID, Id fID, double entryFDuration);
};

struct EntryEquipment {
    Id entryID = 0;
    Id eqID = 0;
    double entryEqDurationParado = 0.0;
    double entryEqDurationFuncionamento = 0.0;
    double entryEqCostParado = 0.0;
    double entryEqCostFuncionamento = 0.0;

    EntryEquipment() = default;
    EntryEquipment(Id entryID, Id eqID, double entryEqDurationParado,
                   double entryEqDurationFuncionamento);
};

struct Entry {
    Id entryID = 0;
    Id projectID = 0;
    std::string entryDate;
    std::optional<std::string> entryObs;
    std::vector<EntryActivity> activities;
    std::vector<EntryEmployee> employees;
    std::vector<EntryEquipment> equipment;

    Entry() = default;
        Entry(Id entryID, Id projectID, std::string entryDate,
            std::optional<std::string> entryObs,
          std::vector<EntryActivity> activities = {},
          std::vector<EntryEmployee> employees = {},
          std::vector<EntryEquipment> equipment = {});
};

}  // namespace models
