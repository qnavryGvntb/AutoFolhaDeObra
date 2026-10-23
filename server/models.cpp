#include "models.h"

#include <utility>

namespace models {

Client::Client(Id clientID, std::string clientName)
    : clientID(clientID), clientName(std::move(clientName)) {}

Project::Project(Id projectID, Id clientID, std::string projectName)
    : projectID(projectID), clientID(clientID),
      projectName(std::move(projectName)) {}

Employee::Employee(Id fID, std::string fName, double fCost)
    : fID(fID), fName(std::move(fName)), fCost(fCost) {}

Equipment::Equipment(Id eqID, std::string eqName)
    : eqID(eqID), eqName(std::move(eqName)) {}

EntryActivity::EntryActivity(Id entryActivID, Id entryID,
                             std::string entryActivDesc,
                                                         double entryActivCost)
    : entryActivID(entryActivID), entryID(entryID),
      entryActivDesc(std::move(entryActivDesc)),
            entryActivCost(entryActivCost) {}

EntryEmployee::EntryEmployee(Id entryID, Id fID, double entryFDuration)
    : entryID(entryID), fID(fID), entryFDuration(entryFDuration) {}

EntryEquipment::EntryEquipment(Id entryID, Id eqID,
                                                             double entryEqDurationParado,
                                                             double entryEqDurationFuncionamento)
        : entryID(entryID), eqID(eqID),
            entryEqDurationParado(entryEqDurationParado),
            entryEqDurationFuncionamento(entryEqDurationFuncionamento) {}

Entry::Entry(Id entryID, Id projectID, std::string entryDate,
                         std::optional<std::string> entryObs,
             std::vector<EntryActivity> activities,
             std::vector<EntryEmployee> employees,
             std::vector<EntryEquipment> equipment)
    : entryID(entryID), projectID(projectID),
      entryDate(std::move(entryDate)), entryObs(std::move(entryObs)),
            activities(std::move(activities)),
      employees(std::move(employees)), equipment(std::move(equipment)) {}

}  // namespace models
