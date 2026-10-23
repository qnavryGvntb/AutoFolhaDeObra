#include <sqlite3.h>

#include <algorithm>
#include <array>
#include <filesystem>
#include <iostream>
#include <string>
#include <vector>

namespace {

struct Column {
	const char* name;
	const char* type;
	int notNull;
	int primaryKeyOrder;
};

struct ForeignKey {
	const char* from;
	const char* referencedTable;
	const char* to;
};

struct Table {
	const char* name;
	const char* createSql;
	std::vector<Column> columns;
	std::vector<ForeignKey> foreignKeys;
};

const std::array<Table, 8> tables = {{
	{"Clientes",
	 "CREATE TABLE IF NOT EXISTS Clientes ("
	 "clientID INTEGER PRIMARY KEY, clientName TEXT NOT NULL, "
	 "deleted INTEGER NOT NULL DEFAULT 0 CHECK (deleted IN (0, 1)))",
	 {{"clientID", "INTEGER", 0, 1}, {"clientName", "TEXT", 1, 0},
	  {"deleted", "INTEGER", 1, 0}},
	 {}},
	{"Projetos",
	 "CREATE TABLE IF NOT EXISTS Projetos ("
	 "projectID INTEGER PRIMARY KEY, clientID INTEGER NOT NULL, "
	 "projectName TEXT NOT NULL, "
	 "deleted INTEGER NOT NULL DEFAULT 0 CHECK (deleted IN (0, 1)), "
	 "FOREIGN KEY (clientID) REFERENCES Clientes(clientID))",
	 {{"projectID", "INTEGER", 0, 1}, {"clientID", "INTEGER", 1, 0},
	  {"projectName", "TEXT", 1, 0}, {"deleted", "INTEGER", 1, 0}},
	 {{"clientID", "Clientes", "clientID"}}},
	{"Funcionarios",
	 "CREATE TABLE IF NOT EXISTS Funcionarios ("
	 "fID INTEGER PRIMARY KEY, fName TEXT NOT NULL, fCost REAL NOT NULL, "
	 "deleted INTEGER NOT NULL DEFAULT 0 CHECK (deleted IN (0, 1)))",
	 {{"fID", "INTEGER", 0, 1}, {"fName", "TEXT", 1, 0},
	  {"fCost", "REAL", 1, 0}, {"deleted", "INTEGER", 1, 0}},
	 {}},
	{"Equipamento",
	 "CREATE TABLE IF NOT EXISTS Equipamento ("
	 "eqID INTEGER PRIMARY KEY, eqName TEXT NOT NULL, "
	 "deleted INTEGER NOT NULL DEFAULT 0 CHECK (deleted IN (0, 1)), "
	 "eqCostParado REAL NOT NULL DEFAULT 0 CHECK (eqCostParado >= 0), "
	 "eqCostFuncionamento REAL NOT NULL DEFAULT 0 CHECK (eqCostFuncionamento >= 0))",
	 {{"eqID", "INTEGER", 0, 1}, {"eqName", "TEXT", 1, 0},
	  {"deleted", "INTEGER", 1, 0}, {"eqCostParado", "REAL", 1, 0},
	  {"eqCostFuncionamento", "REAL", 1, 0}},
	 {}},
	{"Entradas",
	 "CREATE TABLE IF NOT EXISTS Entradas ("
	 "entryID INTEGER PRIMARY KEY, projectID INTEGER NOT NULL, "
	 "entryDate TEXT NOT NULL, entryObs TEXT, "
	 "deleted INTEGER NOT NULL DEFAULT 0 CHECK (deleted IN (0, 1)), "
	 "FOREIGN KEY (projectID) REFERENCES Projetos(projectID))",
	 {{"entryID", "INTEGER", 0, 1}, {"projectID", "INTEGER", 1, 0},
	  {"entryDate", "TEXT", 1, 0}, {"entryObs", "TEXT", 0, 0},
	  {"deleted", "INTEGER", 1, 0}},
	 {{"projectID", "Projetos", "projectID"}}},
	{"Entrada-Atividade",
	 "CREATE TABLE IF NOT EXISTS \"Entrada-Atividade\" ("
	 "entryActivID INTEGER PRIMARY KEY, entryID INTEGER NOT NULL, "
	 "entryActivDesc TEXT NOT NULL, entryActivCost REAL NOT NULL, "
	 "deleted INTEGER NOT NULL DEFAULT 0 CHECK (deleted IN (0, 1)), "
	 "FOREIGN KEY (entryID) REFERENCES Entradas(entryID))",
	 {{"entryActivID", "INTEGER", 0, 1}, {"entryID", "INTEGER", 1, 0},
	  {"entryActivDesc", "TEXT", 1, 0}, {"entryActivCost", "REAL", 1, 0},
	  {"deleted", "INTEGER", 1, 0}},
	 {{"entryID", "Entradas", "entryID"}}},
	{"Entrada-Funcionario",
	 "CREATE TABLE IF NOT EXISTS \"Entrada-Funcionario\" ("
	 "entryID INTEGER NOT NULL, fID INTEGER NOT NULL, "
	 "entryFDuration REAL NOT NULL, "
	 "deleted INTEGER NOT NULL DEFAULT 0 CHECK (deleted IN (0, 1)), "
	 "entryFCost REAL NOT NULL DEFAULT 0 CHECK (entryFCost >= 0), "
	 "PRIMARY KEY (entryID, fID), "
	 "FOREIGN KEY (entryID) REFERENCES Entradas(entryID), "
	 "FOREIGN KEY (fID) REFERENCES Funcionarios(fID))",
	 {{"entryID", "INTEGER", 1, 1}, {"fID", "INTEGER", 1, 2},
	  {"entryFDuration", "REAL", 1, 0}, {"deleted", "INTEGER", 1, 0},
	  {"entryFCost", "REAL", 1, 0}},
	 {{"entryID", "Entradas", "entryID"}, {"fID", "Funcionarios", "fID"}}},
	{"Entrada-Equipamento",
	 "CREATE TABLE IF NOT EXISTS \"Entrada-Equipamento\" ("
	 "entryID INTEGER NOT NULL, eqID INTEGER NOT NULL, "
	 "entryEqCostFuncionamento REAL NOT NULL DEFAULT 0 "
	 "CHECK (entryEqCostFuncionamento >= 0), "
	 "deleted INTEGER NOT NULL DEFAULT 0 CHECK (deleted IN (0, 1)), "
	 "entryEqDurationParado REAL NOT NULL DEFAULT 0 "
	 "CHECK (entryEqDurationParado >= 0), "
	 "entryEqDurationFuncionamento REAL NOT NULL DEFAULT 0 "
	 "CHECK (entryEqDurationFuncionamento >= 0), "
	 "entryEqCostParado REAL NOT NULL DEFAULT 0 CHECK (entryEqCostParado >= 0), "
	 "PRIMARY KEY (entryID, eqID), "
	 "FOREIGN KEY (entryID) REFERENCES Entradas(entryID), "
	 "FOREIGN KEY (eqID) REFERENCES Equipamento(eqID))",
	 {{"entryID", "INTEGER", 1, 1}, {"eqID", "INTEGER", 1, 2},
	  {"entryEqCostFuncionamento", "REAL", 1, 0}, {"deleted", "INTEGER", 1, 0},
	  {"entryEqDurationParado", "REAL", 1, 0},
	  {"entryEqDurationFuncionamento", "REAL", 1, 0},
	  {"entryEqCostParado", "REAL", 1, 0}},
	 {{"entryID", "Entradas", "entryID"}, {"eqID", "Equipamento", "eqID"}}},
}};

std::string quoteIdentifier(const char* identifier) {
	std::string quoted = "\"";
	for (const char* character = identifier; *character != '\0'; ++character) {
		if (*character == '"') {
			quoted += '"';
		}
		quoted += *character;
	}
	quoted += '"';
	return quoted;
}

bool validateTable(sqlite3* db, const Table& table, std::string& error) {
	const std::string tableName = quoteIdentifier(table.name);
	const std::string columnSql = "PRAGMA table_info(" + tableName + ")";
	sqlite3_stmt* statement = nullptr;
	int result = sqlite3_prepare_v2(db, columnSql.c_str(), -1, &statement, nullptr);
	if (result != SQLITE_OK) {
		error = sqlite3_errmsg(db);
		return false;
	}

	std::size_t columnIndex = 0;
	while ((result = sqlite3_step(statement)) == SQLITE_ROW) {
		if (columnIndex >= table.columns.size()) {
			error = std::string("Table ") + table.name + " has unexpected columns.";
			sqlite3_finalize(statement);
			return false;
		}

		const auto& expected = table.columns[columnIndex];
		const auto* name = reinterpret_cast<const char*>(sqlite3_column_text(statement, 1));
		const auto* type = reinterpret_cast<const char*>(sqlite3_column_text(statement, 2));
		const int notNull = sqlite3_column_int(statement, 3);
		const int primaryKeyOrder = sqlite3_column_int(statement, 5);
		if (name == nullptr || type == nullptr || expected.name != std::string(name) ||
			expected.type != std::string(type) ||
			expected.notNull != notNull ||
			expected.primaryKeyOrder != primaryKeyOrder) {
			error = std::string("Table ") + table.name +
					" has an unexpected column definition at position " +
					std::to_string(columnIndex + 1) + ".";
			sqlite3_finalize(statement);
			return false;
		}
		++columnIndex;
	}

	sqlite3_finalize(statement);
	if (result != SQLITE_DONE) {
		error = sqlite3_errmsg(db);
		return false;
	}
	if (columnIndex != table.columns.size()) {
		error = std::string("Table ") + table.name + " is missing one or more columns.";
		return false;
	}

	const std::string foreignKeySql = "PRAGMA foreign_key_list(" + tableName + ")";
	statement = nullptr;
	result = sqlite3_prepare_v2(db, foreignKeySql.c_str(), -1, &statement, nullptr);
	if (result != SQLITE_OK) {
		error = sqlite3_errmsg(db);
		return false;
	}

	using ForeignKeyInfo = std::tuple<std::string, std::string, std::string>;
	std::vector<ForeignKeyInfo> actualKeys;
	while ((result = sqlite3_step(statement)) == SQLITE_ROW) {
		const auto* referencedTable = reinterpret_cast<const char*>(sqlite3_column_text(statement, 2));
		const auto* from = reinterpret_cast<const char*>(sqlite3_column_text(statement, 3));
		const auto* to = reinterpret_cast<const char*>(sqlite3_column_text(statement, 4));
		if (referencedTable == nullptr || from == nullptr || to == nullptr) {
			error = std::string("Table ") + table.name + " has an invalid foreign key.";
			sqlite3_finalize(statement);
			return false;
		}
		actualKeys.emplace_back(from, referencedTable, to);
	}
	sqlite3_finalize(statement);
	if (result != SQLITE_DONE) {
		error = sqlite3_errmsg(db);
		return false;
	}

	std::vector<ForeignKeyInfo> expectedKeys;
	for (const auto& key : table.foreignKeys) {
		expectedKeys.emplace_back(key.from, key.referencedTable, key.to);
	}
	std::sort(actualKeys.begin(), actualKeys.end());
	std::sort(expectedKeys.begin(), expectedKeys.end());
	if (actualKeys != expectedKeys) {
		error = std::string("Table ") + table.name +
				" has missing or unexpected foreign keys.";
		return false;
	}
	return true;
}

bool initializeDatabase(const std::string& databasePath, std::string& error) {
	sqlite3* db = nullptr;
	int result = sqlite3_open(databasePath.c_str(), &db);
	if (result != SQLITE_OK) {
		error = db != nullptr ? sqlite3_errmsg(db) : "Could not open the database.";
		if (db != nullptr) {
			sqlite3_close(db);
		}
		return false;
	}

	char* sqliteError = nullptr;
	result = sqlite3_exec(db, "PRAGMA foreign_keys = ON; BEGIN TRANSACTION;",
						  nullptr, nullptr, &sqliteError);
	if (result != SQLITE_OK) {
		error = sqliteError != nullptr ? sqliteError : sqlite3_errmsg(db);
		sqlite3_free(sqliteError);
		sqlite3_close(db);
		return false;
	}

	for (const auto& table : tables) {
		result = sqlite3_exec(db, table.createSql, nullptr, nullptr, &sqliteError);
		if (result != SQLITE_OK) {
			error = sqliteError != nullptr ? sqliteError : sqlite3_errmsg(db);
			sqlite3_free(sqliteError);
			sqlite3_exec(db, "ROLLBACK;", nullptr, nullptr, nullptr);
			sqlite3_close(db);
			return false;
		}
	}

	for (const auto& table : tables) {
		if (!validateTable(db, table, error)) {
			sqlite3_exec(db, "ROLLBACK;", nullptr, nullptr, nullptr);
			sqlite3_close(db);
			return false;
		}
	}

	result = sqlite3_exec(db, "COMMIT;", nullptr, nullptr, &sqliteError);
	if (result != SQLITE_OK) {
		error = sqliteError != nullptr ? sqliteError : sqlite3_errmsg(db);
		sqlite3_free(sqliteError);
		sqlite3_exec(db, "ROLLBACK;", nullptr, nullptr, nullptr);
		sqlite3_close(db);
		return false;
	}

	sqlite3_close(db);
	return true;
}

}  // namespace

int main(int argc, char* argv[]) {
	if (argc > 2) {
		std::cerr << "Usage: setup [database-path]\n";
		return 2;
	}

	const std::string databasePath = argc == 2 ? argv[1] : "data/app.db";
	try {
		const std::filesystem::path parent =
			std::filesystem::path(databasePath).parent_path();
		if (!parent.empty()) {
			std::filesystem::create_directories(parent);
		}
	} catch (const std::filesystem::filesystem_error& exception) {
		std::cerr << "Could not create the database directory: "
				  << exception.what() << '\n';
		return 1;
	}

	const bool databaseAlreadyExisted = std::filesystem::exists(databasePath);
	std::string error;
	if (!initializeDatabase(databasePath, error)) {
		std::cerr << "Database setup failed: " << error << '\n';
		return 1;
	}

	std::cout << (databaseAlreadyExisted ? "Database checked and schema verified: "
										 : "Database created with empty tables: ")
			  << databasePath << '\n';
	return 0;
}
