/*

# Projetos
    projectID       PK
    clientID	    FK -> Clientes.clientID
    projectName : string

# Clientes
    clientID	    PK
    clientName : string

# Funcionarios
    fID		        PK
    fName : string
    fCost : double

# Equipamento
    eqID		    PK
    eqName : string

# Entradas
    entryID		    PK
    projectID	    FK -> Projetos.projectID
    entryDate : ?
    entryObs : string
    entryCost : double

# Entrada-Atividade
    entryActivID	PK
    entryID		    FK -> Entradas.entryID
    entryActivDesc  : string
    entryActivQuant : double

# Entrada-Funcionario
    entryID		    PK/FK -> Entradas.entryID
    fID		        PK/FK -> Funcionarios.fID
    entryFDuration : double

# Entrada-Equipamento
    entryID		    PK/FK -> Entradas.entryID
    eqID		    PK/FK -> Equipamento.eqID
    entryEquipCusto : double

*/

#include "database.h"

#include <functional>

namespace { /* -- REVER MAIS TARDE -- */

bool executeInsert(sqlite3* db, const char* sql,
                   const std::function<int(sqlite3_stmt*)>& bindValues,
                   std::string* error) {
    if (db == nullptr) {
        if (error != nullptr) {
            *error = "Database connection is null.";
        }
        return false;
    }

    sqlite3_stmt* statement = nullptr;
    int result = sqlite3_prepare_v2(db, sql, -1, &statement, nullptr);
    if (result == SQLITE_OK) {
        result = bindValues(statement);
    }
    if (result == SQLITE_OK) {
        result = sqlite3_step(statement);
    }

    if (result != SQLITE_DONE) {
        if (error != nullptr) {
            *error = sqlite3_errmsg(db);
        }
        sqlite3_finalize(statement);
        return false;
    }

    sqlite3_finalize(statement);
    if (error != nullptr) {
        error->clear();
    }
    return true;
}

bool executeSql(sqlite3* db, const char* sql, std::string* error) {
    char* sqliteError = nullptr;
    const int result = sqlite3_exec(db, sql, nullptr, nullptr, &sqliteError);
    if (result != SQLITE_OK) {
        if (error != nullptr) {
            *error = sqliteError != nullptr ? sqliteError : sqlite3_errmsg(db);
        }
        sqlite3_free(sqliteError);
        return false;
    }
    sqlite3_free(sqliteError);
    return true;
}

bool markDeleted(sqlite3* db, const char* tableName, const char* idColumn,
                 models::Id id, bool& changed, std::string* error) {
    changed = false;
    if (db == nullptr) {
        if (error != nullptr) *error = "Database connection is null.";
        return false;
    }

    const std::string sql = "UPDATE \"" + std::string(tableName) +
                            "\" SET deleted = 1 WHERE \"" + idColumn +
                            "\" = ? AND deleted = 0";
    sqlite3_stmt* statement = nullptr;
    int result = sqlite3_prepare_v2(db, sql.c_str(), -1, &statement, nullptr);
    if (result == SQLITE_OK) result = sqlite3_bind_int64(statement, 1, id);
    if (result == SQLITE_OK) result = sqlite3_step(statement);
    if (result != SQLITE_DONE) {
        if (error != nullptr) *error = sqlite3_errmsg(db);
        sqlite3_finalize(statement);
        return false;
    }
    changed = sqlite3_changes(db) > 0;
    sqlite3_finalize(statement);
    if (error != nullptr) error->clear();
    return true;
}

bool hasActiveRecord(sqlite3* db, const char* tableName, const char* idColumn,
                     models::Id id, bool& exists, std::string* error) {
    exists = false;
    if (db == nullptr) {
        if (error != nullptr) *error = "Database connection is null.";
        return false;
    }
    const std::string sql = "SELECT 1 FROM \"" + std::string(tableName) +
                            "\" WHERE \"" + idColumn +
                            "\" = ? AND deleted = 0";
    sqlite3_stmt* statement = nullptr;
    int result = sqlite3_prepare_v2(db, sql.c_str(), -1, &statement, nullptr);
    if (result == SQLITE_OK) result = sqlite3_bind_int64(statement, 1, id);
    if (result == SQLITE_OK) result = sqlite3_step(statement);
    if (result == SQLITE_ROW) {
        exists = true;
    } else if (result != SQLITE_DONE) {
        if (error != nullptr) *error = sqlite3_errmsg(db);
        sqlite3_finalize(statement);
        return false;
    }
    sqlite3_finalize(statement);
    if (error != nullptr) error->clear();
    return true;
}

template <typename Row, typename MapRow>
bool readRows(sqlite3* db, const char* sql, std::vector<Row>& rows,
              MapRow mapRow, std::string* error) {
    rows.clear();
    if (db == nullptr) {
        if (error != nullptr) {
            *error = "Database connection is null.";
        }
        return false;
    }

    sqlite3_stmt* statement = nullptr;
    int result = sqlite3_prepare_v2(db, sql, -1, &statement, nullptr);
    while (result == SQLITE_OK) {
        result = sqlite3_step(statement);
        if (result == SQLITE_ROW) {
            rows.emplace_back(mapRow(statement));
            result = SQLITE_OK;
        }
    }

    if (result != SQLITE_DONE) {
        if (error != nullptr) {
            *error = sqlite3_errmsg(db);
        }
        rows.clear();
        sqlite3_finalize(statement);
        return false;
    }

    sqlite3_finalize(statement);
    if (error != nullptr) {
        error->clear();
    }
    return true;
}

bool getEmployeeCost(sqlite3* db, models::Id employeeID, double& cost,
                     std::string* error) {
    sqlite3_stmt* statement = nullptr;
    int result = sqlite3_prepare_v2(
        db, "SELECT fCost FROM Funcionarios WHERE fID = ? AND deleted = 0", -1, &statement,
        nullptr);
    if (result == SQLITE_OK) {
        result = sqlite3_bind_int64(statement, 1, employeeID);
    }
    if (result == SQLITE_OK) {
        result = sqlite3_step(statement);
    }

    if (result == SQLITE_ROW) {
        cost = sqlite3_column_double(statement, 0);
        sqlite3_finalize(statement);
        return true;
    }

    if (error != nullptr) {
        *error = result == SQLITE_DONE
                     ? "Employee with ID " + std::to_string(employeeID) +
                           " does not exist."
                     : sqlite3_errmsg(db);
    }
    sqlite3_finalize(statement);
    return false;
}

bool getEquipmentCosts(sqlite3* db, models::Id equipmentID, double& stoppedCost,
                       double& workingCost, std::string* error) {
    sqlite3_stmt* statement = nullptr;
    int result = sqlite3_prepare_v2(
        db, "SELECT eqCostParado, eqCostFuncionamento FROM Equipamento "
            "WHERE eqID = ? AND deleted = 0",
        -1, &statement, nullptr);
    if (result == SQLITE_OK) result = sqlite3_bind_int64(statement, 1, equipmentID);
    if (result == SQLITE_OK) result = sqlite3_step(statement);
    if (result == SQLITE_ROW) {
        stoppedCost = sqlite3_column_double(statement, 0);
        workingCost = sqlite3_column_double(statement, 1);
        sqlite3_finalize(statement);
        return true;
    }
    if (error != nullptr) {
        *error = result == SQLITE_DONE
                     ? "Equipment with ID " + std::to_string(equipmentID) +
                           " does not exist."
                     : sqlite3_errmsg(db);
    }
    sqlite3_finalize(statement);
    return false;
}

template <typename Row, typename MapRow>
bool readEntryRows(sqlite3* db, models::Id entryID, const char* sql,
                   std::vector<Row>& rows, MapRow mapRow,
                   std::string* error) {
    rows.clear();
    if (db == nullptr) {
        if (error != nullptr) {
            *error = "Database connection is null.";
        }
        return false;
    }

    sqlite3_stmt* statement = nullptr;
    int result = sqlite3_prepare_v2(db, sql, -1, &statement, nullptr);
    if (result == SQLITE_OK) {
        result = sqlite3_bind_int64(statement, 1, entryID);
    }
    while (result == SQLITE_OK && (result = sqlite3_step(statement)) == SQLITE_ROW) {
        rows.emplace_back(mapRow(statement, entryID));
        result = SQLITE_OK;
    }

    if (result != SQLITE_DONE) {
        if (error != nullptr) {
            *error = sqlite3_errmsg(db);
        }
        rows.clear();
        sqlite3_finalize(statement);
        return false;
    }

    sqlite3_finalize(statement);
    if (error != nullptr) {
        error->clear();
    }
    return true;
}

}  // namespace

bool addProject(sqlite3* db, const models::Project& project,
                std::string* error) {
    bool clientExists = false;
    if (!hasActiveRecord(db, "Clientes", "clientID", project.clientID,
                         clientExists, error)) {
        return false;
    }
    if (!clientExists) {
        if (error != nullptr) *error = "Client does not exist or is deleted.";
        return false;
    }
    return executeInsert(
        db,
        "INSERT INTO Projetos (clientID, projectName) VALUES (?, ?)",
        [&](sqlite3_stmt* statement) {
            int result = sqlite3_bind_int64(statement, 1, project.clientID);
            if (result == SQLITE_OK) {
                result = sqlite3_bind_text(statement, 2, project.projectName.c_str(),
                                           -1, SQLITE_TRANSIENT);
            }
            return result;
        },
        error);
}

bool addClient(sqlite3* db, const models::Client& client,
               std::string* error) {
    return executeInsert(
        db, "INSERT INTO Clientes (clientName) VALUES (?)",
        [&](sqlite3_stmt* statement) {
            return sqlite3_bind_text(statement, 1, client.clientName.c_str(), -1,
                                     SQLITE_TRANSIENT);
        },
        error);
}

bool addEmployee(sqlite3* db, const models::Employee& employee,
                 std::string* error) {
    return executeInsert(
        db, "INSERT INTO Funcionarios (fName, fCost) VALUES (?, ?)",
        [&](sqlite3_stmt* statement) {
            int result = sqlite3_bind_text(statement, 1, employee.fName.c_str(), -1,
                                           SQLITE_TRANSIENT);
            if (result == SQLITE_OK) {
                result = sqlite3_bind_double(statement, 2, employee.fCost);
            }
            return result;
        },
        error);
}

bool addEquipment(sqlite3* db, const models::Equipment& equipment,
                  std::string* error) {
    return executeInsert(
        db, "INSERT INTO Equipamento (eqName, eqCostParado, eqCostFuncionamento) "
            "VALUES (?, ?, ?)",
        [&](sqlite3_stmt* statement) {
            int result = sqlite3_bind_text(statement, 1, equipment.eqName.c_str(),
                                           -1, SQLITE_TRANSIENT);
            if (result == SQLITE_OK) {
                result = sqlite3_bind_double(statement, 2, equipment.eqCostParado);
            }
            if (result == SQLITE_OK) {
                result = sqlite3_bind_double(statement, 3,
                                             equipment.eqCostFuncionamento);
            }
            return result;
        },
        error);
}

bool markClientDeleted(sqlite3* db, models::Id clientID, bool& changed,
                       std::string* error) {
    return markDeleted(db, "Clientes", "clientID", clientID, changed, error);
}

bool markProjectDeleted(sqlite3* db, models::Id projectID, bool& changed,
                        std::string* error) {
    return markDeleted(db, "Projetos", "projectID", projectID, changed, error);
}

bool markEntryDeleted(sqlite3* db, models::Id entryID, bool& changed,
                      std::string* error) {
    changed = false;
    if (!executeSql(db, "SAVEPOINT delete_entry", error)) return false;
    if (!markDeleted(db, "Entradas", "entryID", entryID, changed, error)) {
        sqlite3_exec(db, "ROLLBACK TO SAVEPOINT delete_entry", nullptr, nullptr, nullptr);
        sqlite3_exec(db, "RELEASE SAVEPOINT delete_entry", nullptr, nullptr, nullptr);
        return false;
    }
    if (!changed) {
        sqlite3_exec(db, "RELEASE SAVEPOINT delete_entry", nullptr, nullptr, nullptr);
        return true;
    }

    const char* childUpdates[] = {
        "UPDATE \"Entrada-Atividade\" SET deleted = 1 WHERE entryID = ? AND deleted = 0",
        "UPDATE \"Entrada-Funcionario\" SET deleted = 1 WHERE entryID = ? AND deleted = 0",
        "UPDATE \"Entrada-Equipamento\" SET deleted = 1 WHERE entryID = ? AND deleted = 0"
    };
    for (const char* sql : childUpdates) {
        sqlite3_stmt* statement = nullptr;
        int result = sqlite3_prepare_v2(db, sql, -1, &statement, nullptr);
        if (result == SQLITE_OK) result = sqlite3_bind_int64(statement, 1, entryID);
        if (result == SQLITE_OK) result = sqlite3_step(statement);
        if (result != SQLITE_DONE) {
            if (error != nullptr) *error = sqlite3_errmsg(db);
            sqlite3_finalize(statement);
            sqlite3_exec(db, "ROLLBACK TO SAVEPOINT delete_entry", nullptr, nullptr, nullptr);
            sqlite3_exec(db, "RELEASE SAVEPOINT delete_entry", nullptr, nullptr, nullptr);
            changed = false;
            return false;
        }
        sqlite3_finalize(statement);
    }
    if (!executeSql(db, "RELEASE SAVEPOINT delete_entry", error)) {
        sqlite3_exec(db, "ROLLBACK TO SAVEPOINT delete_entry", nullptr, nullptr, nullptr);
        changed = false;
        return false;
    }
    if (error != nullptr) error->clear();
    return true;
}

bool markEmployeeDeleted(sqlite3* db, models::Id employeeID, bool& changed,
                         std::string* error) {
    return markDeleted(db, "Funcionarios", "fID", employeeID, changed, error);
}

bool markEquipmentDeleted(sqlite3* db, models::Id equipmentID, bool& changed,
                          std::string* error) {
    return markDeleted(db, "Equipamento", "eqID", equipmentID, changed, error);
}

bool createEntry(sqlite3* db, const models::Entry& entry,
                 models::Id* createdEntryID, std::string* error) {
    if (db == nullptr) {
        if (error != nullptr) {
            *error = "Database connection is null.";
        }
        return false;
    }

    if (!executeSql(db, "PRAGMA foreign_keys = ON", error)) {
        return false;
    }
    sqlite3_stmt* foreignKeysStatement = nullptr;
    int result = sqlite3_prepare_v2(db, "PRAGMA foreign_keys", -1,
                                    &foreignKeysStatement, nullptr);
    if (result == SQLITE_OK) {
        result = sqlite3_step(foreignKeysStatement);
    }
    const bool foreignKeysEnabled =
        result == SQLITE_ROW && sqlite3_column_int(foreignKeysStatement, 0) == 1;
    sqlite3_finalize(foreignKeysStatement);
    if (!foreignKeysEnabled) {
        if (error != nullptr) {
            *error = "Could not enable SQLite foreign-key enforcement.";
        }
        return false;
    }

    if (!executeSql(db, "SAVEPOINT create_entry", error)) {
        return false;
    }

    const auto fail = [&](const std::string& message) {
        if (error != nullptr) {
            *error = message;
        }
        sqlite3_exec(db, "ROLLBACK TO SAVEPOINT create_entry", nullptr, nullptr,
                     nullptr);
        sqlite3_exec(db, "RELEASE SAVEPOINT create_entry", nullptr, nullptr,
                     nullptr);
        return false;
    };

    bool projectExists = false;
    std::string referenceError;
    if (!hasActiveRecord(db, "Projetos", "projectID", entry.projectID,
                         projectExists, &referenceError)) {
        return fail(referenceError);
    }
    if (!projectExists) {
        return fail("Project does not exist or is deleted.");
    }

    std::vector<models::EntryEmployee> employees = entry.employees;
    for (auto& employee : employees) {
        double employeeCost = 0.0;
        std::string operationError;
        if (!getEmployeeCost(db, employee.fID, employeeCost, &operationError)) {
            return fail(operationError);
        }
        employee.entryFCost = employeeCost * employee.entryFDuration;
    }

    std::vector<models::EntryEquipment> equipment = entry.equipment;
    for (auto& item : equipment) {
        double stoppedRate = 0.0;
        double workingRate = 0.0;
        if (!getEquipmentCosts(db, item.eqID, stoppedRate, workingRate,
                               &referenceError)) {
            return fail(referenceError);
        }
        item.entryEqCostParado = item.entryEqDurationParado * stoppedRate;
        item.entryEqCostFuncionamento =
            item.entryEqDurationFuncionamento * workingRate;
    }

    std::string operationError;
    if (!executeInsert(
            db,
            "INSERT INTO Entradas (projectID, entryDate, entryObs) VALUES (?, ?, ?)",
            [&](sqlite3_stmt* statement) {
                int result = sqlite3_bind_int64(statement, 1, entry.projectID);
                if (result == SQLITE_OK) {
                    result = sqlite3_bind_text(statement, 2,
                                               entry.entryDate.c_str(), -1,
                                               SQLITE_TRANSIENT);
                }
                if (result == SQLITE_OK) {
                    result = entry.entryObs.has_value()
                                 ? sqlite3_bind_text(
                                       statement, 3,
                                       entry.entryObs->c_str(), -1,
                                       SQLITE_TRANSIENT)
                                 : sqlite3_bind_null(statement, 3);
                }
                return result;
            },
            &operationError)) {
        return fail(operationError);
    }

    const models::Id newEntryID = sqlite3_last_insert_rowid(db);
    for (const auto& activity : entry.activities) {
        if (!executeInsert(
                db,
                "INSERT INTO \"Entrada-Atividade\" "
                "(entryID, entryActivDesc, entryActivCost) VALUES (?, ?, ?)",
                [&](sqlite3_stmt* statement) {
                    int result = sqlite3_bind_int64(statement, 1, newEntryID);
                    if (result == SQLITE_OK) {
                        result = sqlite3_bind_text(
                            statement, 2, activity.entryActivDesc.c_str(), -1,
                            SQLITE_TRANSIENT);
                    }
                    if (result == SQLITE_OK) {
                        result = sqlite3_bind_double(
                            statement, 3, activity.entryActivCost);
                    }
                    return result;
                },
                &operationError)) {
            return fail(operationError);
        }
    }

    for (const auto& employee : employees) {
        if (!executeInsert(
                db,
                "INSERT INTO \"Entrada-Funcionario\" "
                "(entryID, fID, entryFDuration, entryFCost) VALUES (?, ?, ?, ?)",
                [&](sqlite3_stmt* statement) {
                    int result = sqlite3_bind_int64(statement, 1, newEntryID);
                    if (result == SQLITE_OK) {
                        result = sqlite3_bind_int64(statement, 2, employee.fID);
                    }
                    if (result == SQLITE_OK) {
                        result = sqlite3_bind_double(
                            statement, 3, employee.entryFDuration);
                    }
                    if (result == SQLITE_OK) {
                        result = sqlite3_bind_double(statement, 4, employee.entryFCost);
                    }
                    return result;
                },
                &operationError)) {
            return fail(operationError);
        }
    }

    for (const auto& equipmentItem : equipment) {
        if (!executeInsert(
                db,
                "INSERT INTO \"Entrada-Equipamento\" "
                "(entryID, eqID, entryEqDurationParado, "
                "entryEqDurationFuncionamento, entryEqCostParado, "
                "entryEqCostFuncionamento) VALUES (?, ?, ?, ?, ?, ?)",
                [&](sqlite3_stmt* statement) {
                    int result = sqlite3_bind_int64(statement, 1, newEntryID);
                    if (result == SQLITE_OK) {
                        result = sqlite3_bind_int64(statement, 2, equipmentItem.eqID);
                    }
                    if (result == SQLITE_OK) {
                        result = sqlite3_bind_double(statement, 3,
                            equipmentItem.entryEqDurationParado);
                    }
                    if (result == SQLITE_OK) {
                        result = sqlite3_bind_double(statement, 4,
                            equipmentItem.entryEqDurationFuncionamento);
                    }
                    if (result == SQLITE_OK) {
                        result = sqlite3_bind_double(statement, 5,
                            equipmentItem.entryEqCostParado);
                    }
                    if (result == SQLITE_OK) {
                        result = sqlite3_bind_double(statement, 6,
                            equipmentItem.entryEqCostFuncionamento);
                    }
                    return result;
                },
                &operationError)) {
            return fail(operationError);
        }
    }

    if (!executeSql(db, "RELEASE SAVEPOINT create_entry", &operationError)) {
        return fail(operationError);
    }
    if (createdEntryID != nullptr) {
        *createdEntryID = newEntryID;
    }
    if (error != nullptr) {
        error->clear();
    }
    return true;
}

bool getClients(sqlite3* db, std::vector<models::Client>& clients,
                                bool includeDeleted, std::string* error) {
    return readRows(
                db, includeDeleted
                                ? "SELECT clientID, clientName, deleted FROM Clientes "
                                    "ORDER BY clientName, clientID"
                                : "SELECT clientID, clientName, deleted FROM Clientes "
                                    "WHERE deleted = 0 ORDER BY clientName, clientID",
        clients, [](sqlite3_stmt* statement) {
            const auto* name = reinterpret_cast<const char*>(
                sqlite3_column_text(statement, 1));
                        models::Client client{sqlite3_column_int64(statement, 0),
                                                                    name != nullptr ? name : ""};
                        client.deleted = sqlite3_column_int(statement, 2) != 0;
                        return client;
        }, error);
}

bool getProjects(sqlite3* db, std::vector<models::Project>& projects,
                 bool includeDeleted, std::string* error) {
    const std::string sql =
        "SELECT p.projectID, p.clientID, p.projectName, p.deleted, "
        "COALESCE((SELECT SUM(a.entryActivCost) FROM Entradas e "
        "JOIN \"Entrada-Atividade\" a ON a.entryID=e.entryID "
        "WHERE e.projectID=p.projectID AND e.deleted=0 AND a.deleted=0),0) + "
        "COALESCE((SELECT SUM(f.entryFCost) FROM Entradas e "
        "JOIN \"Entrada-Funcionario\" f ON f.entryID=e.entryID "
        "WHERE e.projectID=p.projectID AND e.deleted=0 AND f.deleted=0),0) + "
        "COALESCE((SELECT SUM(q.entryEqCostParado+q.entryEqCostFuncionamento) "
        "FROM Entradas e JOIN \"Entrada-Equipamento\" q ON q.entryID=e.entryID "
        "WHERE e.projectID=p.projectID AND e.deleted=0 AND q.deleted=0),0) "
        "FROM Projetos p " +
        std::string(includeDeleted ? "" : "WHERE p.deleted=0 ") +
        "ORDER BY p.projectName, p.projectID";
    return readRows(
        db, sql.c_str(),
        projects, [](sqlite3_stmt* statement) {
            const auto* name = reinterpret_cast<const char*>(
                sqlite3_column_text(statement, 2));
                        models::Project project{sqlite3_column_int64(statement, 0),
                                                                        sqlite3_column_int64(statement, 1),
                                                                        name != nullptr ? name : ""};
                        project.deleted = sqlite3_column_int(statement, 3) != 0;
                        if (sqlite3_column_count(statement) > 4) {
                            project.totalCost = sqlite3_column_double(statement, 4);
                        }
                        return project;
        }, error);
}

bool getEmployees(sqlite3* db, std::vector<models::Employee>& employees,
                                    bool includeDeleted, std::string* error) {
    return readRows(
                db, includeDeleted
                                ? "SELECT fID, fName, fCost, deleted FROM Funcionarios "
                                    "ORDER BY fName, fID"
                                : "SELECT fID, fName, fCost, deleted FROM Funcionarios "
                                    "WHERE deleted = 0 ORDER BY fName, fID",
        employees, [](sqlite3_stmt* statement) {
            const auto* name = reinterpret_cast<const char*>(
                sqlite3_column_text(statement, 1));
                        models::Employee employee{sqlite3_column_int64(statement, 0),
                                                                            name != nullptr ? name : "",
                                                                            sqlite3_column_double(statement, 2)};
                        employee.deleted = sqlite3_column_int(statement, 3) != 0;
                        return employee;
        }, error);
}

bool getEquipment(sqlite3* db, std::vector<models::Equipment>& equipment,
                                    bool includeDeleted, std::string* error) {
    return readRows(
                db, includeDeleted
                                ? "SELECT eqID, eqName, deleted, eqCostParado, eqCostFuncionamento FROM Equipamento "
                                    "ORDER BY eqName, eqID"
                                : "SELECT eqID, eqName, deleted, eqCostParado, eqCostFuncionamento FROM Equipamento "
                                    "WHERE deleted = 0 ORDER BY eqName, eqID",
        equipment, [](sqlite3_stmt* statement) {
            const auto* name = reinterpret_cast<const char*>(
                sqlite3_column_text(statement, 1));
                        models::Equipment equipmentItem{sqlite3_column_int64(statement, 0),
                                                                                        name != nullptr ? name : ""};
                        equipmentItem.deleted = sqlite3_column_int(statement, 2) != 0;
                        equipmentItem.eqCostParado = sqlite3_column_double(statement, 3);
                        equipmentItem.eqCostFuncionamento = sqlite3_column_double(statement, 4);
                        return equipmentItem;
        }, error);
}

bool getEntryPage(sqlite3* db, models::Id offset, models::Id limit,
                  std::vector<models::EntrySummary>& entries,
                  models::Id& totalCount, std::string* error) {
    entries.clear();
    totalCount = 0;
    if (db == nullptr || offset < 0 || limit <= 0) {
        if (error != nullptr) {
            *error = db == nullptr ? "Database connection is null."
                                   : "Entry page bounds are invalid.";
        }
        return false;
    }

    sqlite3_stmt* statement = nullptr;
    int result = sqlite3_prepare_v2(
        db, "SELECT COUNT(*) FROM Entradas WHERE deleted = 0", -1, &statement, nullptr);
    if (result == SQLITE_OK) {
        result = sqlite3_step(statement);
    }
    if (result != SQLITE_ROW) {
        if (error != nullptr) *error = sqlite3_errmsg(db);
        sqlite3_finalize(statement);
        return false;
    }
    totalCount = sqlite3_column_int64(statement, 0);
    sqlite3_finalize(statement);

    result = sqlite3_prepare_v2(
        db,
        "SELECT e.entryID, e.entryDate, "
        "COALESCE((SELECT SUM(f.entryFCost) FROM \"Entrada-Funcionario\" f "
        "WHERE f.entryID=e.entryID AND f.deleted=0),0), "
        "COALESCE((SELECT SUM(a.entryActivCost) FROM \"Entrada-Atividade\" a "
        "WHERE a.entryID=e.entryID AND a.deleted=0),0), "
        "COALESCE((SELECT SUM(q.entryEqCostParado+q.entryEqCostFuncionamento) "
        "FROM \"Entrada-Equipamento\" q WHERE q.entryID=e.entryID AND q.deleted=0),0), "
        "p.projectName, c.clientName, e.entryObs "
        "FROM Entradas e "
        "JOIN Projetos p ON p.projectID = e.projectID "
        "JOIN Clientes c ON c.clientID = p.clientID WHERE e.deleted = 0 "
        "ORDER BY e.entryDate DESC, e.entryID DESC LIMIT ? OFFSET ?",
        -1, &statement, nullptr);
    if (result == SQLITE_OK) result = sqlite3_bind_int64(statement, 1, limit);
    if (result == SQLITE_OK) result = sqlite3_bind_int64(statement, 2, offset);

    while (result == SQLITE_OK) {
        result = sqlite3_step(statement);
        if (result == SQLITE_ROW) {
            const auto* entryDate = reinterpret_cast<const char*>(
                sqlite3_column_text(statement, 1));
            const auto* projectName = reinterpret_cast<const char*>(
                sqlite3_column_text(statement, 5));
            const auto* clientName = reinterpret_cast<const char*>(
                sqlite3_column_text(statement, 6));
            std::optional<std::string> entryObs;
            if (sqlite3_column_type(statement, 7) != SQLITE_NULL) {
                const auto* observation = reinterpret_cast<const char*>(
                    sqlite3_column_text(statement, 7));
                if (observation != nullptr) entryObs = observation;
            }
            entries.push_back({sqlite3_column_int64(statement, 0),
                               entryDate != nullptr ? entryDate : "",
                               sqlite3_column_double(statement, 2),
                               sqlite3_column_double(statement, 3),
                               sqlite3_column_double(statement, 4),
                               projectName != nullptr ? projectName : "",
                               clientName != nullptr ? clientName : "",
                               std::move(entryObs)});
            result = SQLITE_OK;
        }
    }

    if (result != SQLITE_DONE) {
        if (error != nullptr) *error = sqlite3_errmsg(db);
        entries.clear();
        sqlite3_finalize(statement);
        return false;
    }
    sqlite3_finalize(statement);
    if (error != nullptr) error->clear();
    return true;
}

bool getEntryActivities(sqlite3* db, models::Id entryID,
                        std::vector<models::EntryActivity>& activities,
                        std::string* error) {
    return readEntryRows(
        db, entryID,
        "SELECT entryActivID, entryActivDesc, entryActivCost "
        "FROM \"Entrada-Atividade\" WHERE entryID = ? AND deleted = 0 "
        "ORDER BY entryActivID",
        activities,
        [](sqlite3_stmt* statement, models::Id parentEntryID) {
            const auto* description = reinterpret_cast<const char*>(
                sqlite3_column_text(statement, 1));
            return models::EntryActivity{
                sqlite3_column_int64(statement, 0), parentEntryID,
                description != nullptr ? description : "",
                sqlite3_column_double(statement, 2)};
        },
        error);
}

bool getEntryEmployees(sqlite3* db, models::Id entryID,
                       std::vector<models::EntryEmployee>& employees,
                       std::string* error) {
    return readEntryRows(
        db, entryID,
        "SELECT fID, entryFDuration, entryFCost FROM \"Entrada-Funcionario\" "
        "WHERE entryID = ? AND deleted = 0 ORDER BY fID",
        employees,
        [](sqlite3_stmt* statement, models::Id parentEntryID) {
            models::EntryEmployee employee{
                parentEntryID, sqlite3_column_int64(statement, 0),
                sqlite3_column_double(statement, 1)};
            employee.entryFCost = sqlite3_column_double(statement, 2);
            return employee;
        },
        error);
}

bool getEntryEquipment(sqlite3* db, models::Id entryID,
                       std::vector<models::EntryEquipment>& equipment,
                       std::string* error) {
    return readEntryRows(
        db, entryID,
        "SELECT eqID, entryEqDurationParado, entryEqDurationFuncionamento, "
        "entryEqCostParado, entryEqCostFuncionamento "
        "FROM \"Entrada-Equipamento\" "
        "WHERE entryID = ? AND deleted = 0 ORDER BY eqID",
        equipment,
        [](sqlite3_stmt* statement, models::Id parentEntryID) {
            models::EntryEquipment equipmentItem{
                parentEntryID, sqlite3_column_int64(statement, 0),
                sqlite3_column_double(statement, 1),
                sqlite3_column_double(statement, 2)};
            equipmentItem.entryEqCostParado = sqlite3_column_double(statement, 3);
            equipmentItem.entryEqCostFuncionamento = sqlite3_column_double(statement, 4);
            return equipmentItem;
        },
        error);
}

bool entryExists(sqlite3* db, models::Id entryID, bool& exists,
                 std::string* error) {
    exists = false;
    if (db == nullptr) {
        if (error != nullptr) {
            *error = "Database connection is null.";
        }
        return false;
    }

    sqlite3_stmt* statement = nullptr;
    int result = sqlite3_prepare_v2(
        db, "SELECT 1 FROM Entradas WHERE entryID = ? AND deleted = 0", -1, &statement,
        nullptr);
    if (result == SQLITE_OK) {
        result = sqlite3_bind_int64(statement, 1, entryID);
    }
    if (result == SQLITE_OK) {
        result = sqlite3_step(statement);
    }

    if (result == SQLITE_ROW) {
        exists = true;
    } else if (result != SQLITE_DONE && error != nullptr) {
        *error = sqlite3_errmsg(db);
    }
    sqlite3_finalize(statement);
    if (result != SQLITE_ROW && result != SQLITE_DONE) {
        return false;
    }
    if (error != nullptr) {
        error->clear();
    }
    return true;
}