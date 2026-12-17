#include "database.h"

#include <httplib.h>
#include <nlohmann/json.hpp>
#include <sqlite3.h>

#ifdef _WIN32
#include <windows.h>
#else
#include <unistd.h>
#endif

#include <algorithm>
#include <charconv>
#include <cctype>
#include <cmath>
#include <csignal>
#include <chrono>
#include <cstdlib>
#include <ctime>
#include <filesystem>
#include <iomanip>
#include <iostream>
#include <limits>
#include <memory>
#include <regex>
#include <sstream>
#include <stdexcept>
#include <string>
#include <vector>

namespace {

using Json = nlohmann::json;
constexpr models::Id entryPageSize = 10;

class ApiError : public std::runtime_error {
public:
	ApiError(int status, std::string code, std::string message)
		: std::runtime_error(std::move(message)), status(status),
		  code(std::move(code)) {}

	int status;
	std::string code;
};

httplib::Server* activeServer = nullptr;

void stopServer(int) {
	if (activeServer != nullptr) {
		activeServer->stop();
	}
}

void addCorsHeaders(httplib::Response& response) {
	response.set_header("Access-Control-Allow-Origin", "*");
	response.set_header("Access-Control-Allow-Methods",
					 "GET, POST, DELETE, OPTIONS");
	response.set_header("Access-Control-Allow-Headers", "Content-Type");
}

void sendSuccess(httplib::Response& response, int status, Json data) {
	addCorsHeaders(response);
	response.status = status;
	response.set_content(Json{{"data", std::move(data)}, {"error", nullptr}}.dump(),
						 "application/json; charset=utf-8");
}

void sendError(httplib::Response& response, int status, const std::string& code,
			   const std::string& message) {
	addCorsHeaders(response);
	response.status = status;
	response.set_content(
		Json{{"data", nullptr},
			 {"error", {{"code", code}, {"message", message}}}}
			.dump(),
		"application/json; charset=utf-8");
}

Json parseJsonBody(const httplib::Request& request) {
	const std::string contentType = request.get_header_value("Content-Type");
	std::string mediaType = contentType.substr(0, contentType.find(';'));
	const auto first = mediaType.find_first_not_of(" \t");
	const auto last = mediaType.find_last_not_of(" \t");
	if (first == std::string::npos) {
		mediaType.clear();
	} else {
		mediaType = mediaType.substr(first, last - first + 1);
	}
	std::transform(mediaType.begin(), mediaType.end(), mediaType.begin(),
				   [](unsigned char character) {
					   return static_cast<char>(std::tolower(character));
				   });
	if (mediaType != "application/json") {
		throw ApiError(415, "UNSUPPORTED_MEDIA_TYPE",
					   "Content-Type must be application/json.");
	}
	if (request.body.empty()) {
		throw ApiError(400, "INVALID_JSON", "Request body must contain JSON.");
	}

	Json body;
	try {
		body = Json::parse(request.body);
	} catch (const Json::parse_error&) {
		throw ApiError(400, "INVALID_JSON", "Request body contains invalid JSON.");
	}
	if (!body.is_object()) {
		throw ApiError(400, "INVALID_BODY",
					   "The top-level JSON value must be an object.");
	}
	return body;
}

const Json& requiredField(const Json& object, const char* name) {
	const auto field = object.find(name);
	if (field == object.end()) {
		throw ApiError(400, "MISSING_FIELD",
					   std::string("Required field is missing: ") + name + ".");
	}
	return *field;
}

models::Id requiredId(const Json& object, const char* name) {
	const Json& value = requiredField(object, name);
	if (!value.is_number_integer()) {
		throw ApiError(400, "INVALID_FIELD",
					   std::string(name) + " must be an integer.");
	}
	try {
		const models::Id id = value.get<models::Id>();
		if (id <= 0) {
			throw ApiError(400, "INVALID_FIELD",
						   std::string(name) + " must be greater than zero.");
		}
		return id;
	} catch (const Json::out_of_range&) {
		throw ApiError(400, "INVALID_FIELD",
					   std::string(name) + " is outside the supported range.");
	}
}

std::string requiredString(const Json& object, const char* name) {
	const Json& value = requiredField(object, name);
	if (!value.is_string()) {
		throw ApiError(400, "INVALID_FIELD",
					   std::string(name) + " must be a string.");
	}
	const std::string text = value.get<std::string>();
	if (text.empty()) {
		throw ApiError(400, "INVALID_FIELD",
					   std::string(name) + " must not be empty.");
	}
	return text;
}

double requiredNumber(const Json& object, const char* name) {
	const Json& value = requiredField(object, name);
	if (!value.is_number()) {
		throw ApiError(400, "INVALID_FIELD",
					   std::string(name) + " must be a number.");
	}
	const double number = value.get<double>();
	if (!std::isfinite(number) || number < 0.0) {
		throw ApiError(400, "INVALID_FIELD",
					   std::string(name) + " must be a finite, non-negative number.");
	}
	return number;
}

bool validDate(const std::string& date) {
	if (date.size() != 10 || date[4] != '-' || date[7] != '-') {
		return false;
	}
	const auto digitsOnly = [&date](std::size_t start, std::size_t count) {
		return std::all_of(date.begin() + static_cast<std::ptrdiff_t>(start),
						   date.begin() + static_cast<std::ptrdiff_t>(start + count),
						   [](unsigned char character) {
							   return character >= '0' && character <= '9';
						   });
	};
	if (!digitsOnly(0, 4) || !digitsOnly(5, 2) || !digitsOnly(8, 2)) {
		return false;
	}

	const int year = std::stoi(date.substr(0, 4));
	const int month = std::stoi(date.substr(5, 2));
	const int day = std::stoi(date.substr(8, 2));
	if (year == 0 || month < 1 || month > 12) {
		return false;
	}
	const bool leapYear = year % 4 == 0 && (year % 100 != 0 || year % 400 == 0);
	const int daysInMonth[] = {31, leapYear ? 29 : 28, 31, 30, 31, 30,
							   31, 31, 30, 31, 30, 31};
	return day >= 1 && day <= daysInMonth[month - 1];
}

std::vector<models::EntryActivity> parseActivities(const Json& body) {
	std::vector<models::EntryActivity> activities;
	const auto field = body.find("activities");
	if (field == body.end()) {
		return activities;
	}
	if (!field->is_array()) {
		throw ApiError(400, "INVALID_FIELD", "activities must be an array.");
	}
	for (const auto& item : *field) {
		if (!item.is_object()) {
			throw ApiError(400, "INVALID_FIELD",
						   "Each activities item must be an object.");
		}
		activities.emplace_back(0, 0, requiredString(item, "entryActivDesc"),
								requiredNumber(item, "entryActivCost"));
	}
	return activities;
}

std::vector<models::EntryEmployee> parseEmployees(const Json& body) {
	std::vector<models::EntryEmployee> employees;
	const auto field = body.find("employees");
	if (field == body.end()) {
		return employees;
	}
	if (!field->is_array()) {
		throw ApiError(400, "INVALID_FIELD", "employees must be an array.");
	}
	for (const auto& item : *field) {
		if (!item.is_object()) {
			throw ApiError(400, "INVALID_FIELD",
						   "Each employees item must be an object.");
		}
		employees.emplace_back(0, requiredId(item, "fID"),
							   requiredNumber(item, "entryFDuration"));
	}
	return employees;
}

std::vector<models::EntryEquipment> parseEquipment(const Json& body) {
	std::vector<models::EntryEquipment> equipment;
	const auto field = body.find("equipment");
	if (field == body.end()) {
		return equipment;
	}
	if (!field->is_array()) {
		throw ApiError(400, "INVALID_FIELD", "equipment must be an array.");
	}
	for (const auto& item : *field) {
		if (!item.is_object()) {
			throw ApiError(400, "INVALID_FIELD",
						   "Each equipment item must be an object.");
		}
		equipment.emplace_back(0, requiredId(item, "eqID"),
							   requiredNumber(item, "entryEqDurationParado"),
							   requiredNumber(item, "entryEqDurationFuncionamento"));
	}
	return equipment;
}

int databaseErrorStatus(sqlite3* db, const std::string& message) {
	if (message.find("does not exist") != std::string::npos) {
		return 404;
	}
	if (db != nullptr && sqlite3_extended_errcode(db) == SQLITE_CONSTRAINT_FOREIGNKEY) {
		return 404;
	}
	if (db != nullptr &&
		(sqlite3_extended_errcode(db) & 0xff) == SQLITE_CONSTRAINT) {
		return 409;
	}
	return 500;
}

[[noreturn]] void throwDatabaseError(sqlite3* db, const std::string& message) {
	const int status = databaseErrorStatus(db, message);
	const char* code = status == 404 ? "RESOURCE_NOT_FOUND"
					   : status == 409 ? "CONFLICT"
									   : "DATABASE_ERROR";
	throw ApiError(status, code, message.empty() ? "Database operation failed."
												  : message);
}

models::Id requestPathId(const httplib::Request& request) {
	const std::string value = request.matches[1].str();
	models::Id id = 0;
	const auto result = std::from_chars(value.data(), value.data() + value.size(), id);
	if (result.ec != std::errc{} || result.ptr != value.data() + value.size() ||
		id <= 0) {
		throw ApiError(400, "INVALID_ID", "Entry ID must be a positive integer.");
	}
	return id;
}

std::string backupTimestamp() {
	const std::time_t currentTime = std::chrono::system_clock::to_time_t(
		std::chrono::system_clock::now());
	const std::tm* localTime = std::localtime(&currentTime);
	if (localTime == nullptr) {
		throw ApiError(500, "BACKUP_FAILED", "Could not read the local time.");
	}
	std::ostringstream timestamp;
	timestamp << std::put_time(localTime, "%Y%m%d%H%M");
	return timestamp.str();
}

std::filesystem::path nextBackupPath(const std::string& timestamp) {
	const std::filesystem::path directory("backups");
	std::error_code filesystemError;
	std::filesystem::create_directories(directory, filesystemError);
	if (filesystemError) {
		throw ApiError(500, "BACKUP_FAILED",
					   "Could not create backup directory: " + filesystemError.message());
	}

	for (std::uint32_t suffix = 0; suffix < 1000000; ++suffix) {
		std::ostringstream fileName;
		fileName << timestamp;
		if (suffix != 0) fileName << '-' << std::setfill('0') << std::setw(3) << suffix;
		fileName << ".db";
		const std::filesystem::path path = directory / fileName.str();
		if (!std::filesystem::exists(path, filesystemError)) {
			if (filesystemError) {
				throw ApiError(500, "BACKUP_FAILED",
							   "Could not inspect backup directory: " + filesystemError.message());
			}
			return path;
		}
	}
	throw ApiError(500, "BACKUP_FAILED", "Could not allocate a unique backup name.");
}

std::string createDatabaseBackup(sqlite3* sourceDatabase) {
	const std::string timestamp = backupTimestamp();
	const std::filesystem::path backupPath = nextBackupPath(timestamp);
	sqlite3* backupDatabase = nullptr;
	const std::string backupFile = backupPath.string();
	int result = sqlite3_open_v2(backupFile.c_str(), &backupDatabase,
								 SQLITE_OPEN_READWRITE | SQLITE_OPEN_CREATE, nullptr);
	if (result != SQLITE_OK) {
		const std::string message = backupDatabase != nullptr
			? sqlite3_errmsg(backupDatabase)
			: "Could not open backup file.";
		if (backupDatabase != nullptr) sqlite3_close_v2(backupDatabase);
		std::error_code ignored;
		std::filesystem::remove(backupPath, ignored);
		throw ApiError(500, "BACKUP_FAILED", message);
	}

	sqlite3_backup* backup = sqlite3_backup_init(
		backupDatabase, "main", sourceDatabase, "main");
	if (backup == nullptr) {
		const std::string message = sqlite3_errmsg(backupDatabase);
		sqlite3_close_v2(backupDatabase);
		std::error_code ignored;
		std::filesystem::remove(backupPath, ignored);
		throw ApiError(500, "BACKUP_FAILED", message);
	}
	const int stepResult = sqlite3_backup_step(backup, -1);
	const int finishResult = sqlite3_backup_finish(backup);
	if (stepResult != SQLITE_DONE || finishResult != SQLITE_OK) {
		const std::string message = sqlite3_errmsg(backupDatabase);
		sqlite3_close_v2(backupDatabase);
		std::error_code ignored;
		std::filesystem::remove(backupPath, ignored);
		throw ApiError(500, "BACKUP_FAILED", message);
	}
	result = sqlite3_close(backupDatabase);
	if (result != SQLITE_OK) {
		const std::string message = sqlite3_errstr(result);
		std::error_code ignored;
		std::filesystem::remove(backupPath, ignored);
		throw ApiError(500, "BACKUP_FAILED", message);
	}
	return backupPath.filename().string();
}

models::Id requiredKeepCount(const httplib::Request& request) {
	if (!request.has_param("keep")) {
		throw ApiError(400, "MISSING_FIELD", "Query parameter keep is required.");
	}
	const std::string value = request.get_param_value("keep");
	models::Id keep = -1;
	const auto parsed = std::from_chars(value.data(), value.data() + value.size(), keep);
	if (parsed.ec != std::errc{} || parsed.ptr != value.data() + value.size() || keep < 0) {
		throw ApiError(400, "INVALID_FIELD", "keep must be a non-negative integer.");
	}
	return keep;
}

Json clearOldBackups(models::Id keepCount) {
	const std::filesystem::path directory("backups");
	std::error_code filesystemError;
	if (!std::filesystem::exists(directory, filesystemError)) {
		if (filesystemError) {
			throw ApiError(500, "BACKUP_CLEANUP_FAILED",
					   "Could not inspect backup directory: " + filesystemError.message());
		}
		return {{"kept", 0}, {"deleted", 0}};
	}

	static const std::regex backupName(R"(^[0-9]{12}(-[0-9]+)?\.db$)");
	std::vector<std::filesystem::path> backups;
	for (std::filesystem::directory_iterator iterator(directory, filesystemError), end;
		 iterator != end && !filesystemError; iterator.increment(filesystemError)) {
		if (!iterator->is_regular_file(filesystemError)) continue;
		if (std::regex_match(iterator->path().filename().string(), backupName)) {
			backups.push_back(iterator->path());
		}
	}
	if (filesystemError) {
		throw ApiError(500, "BACKUP_CLEANUP_FAILED",
					   "Could not list backup files: " + filesystemError.message());
	}
	std::sort(backups.begin(), backups.end(),
			  [](const auto& left, const auto& right) {
				  const std::string leftName = left.filename().string();
				  const std::string rightName = right.filename().string();
				  const std::string leftTimestamp = leftName.substr(0, 12);
				  const std::string rightTimestamp = rightName.substr(0, 12);
				  if (leftTimestamp != rightTimestamp) {
					  return leftTimestamp > rightTimestamp;
				  }

				  const auto suffix = [](const std::string& fileName) {
					  const auto separator = fileName.find('-', 12);
					  if (separator == std::string::npos) return std::uint32_t{0};
					  const auto end = fileName.find('.', separator);
					  std::uint32_t value = 0;
					  const auto parsed = std::from_chars(
						  fileName.data() + separator + 1, fileName.data() + end, value);
					  return parsed.ec == std::errc{} ? value : std::uint32_t{0};
				  };
				  return suffix(leftName) > suffix(rightName);
			  });

	const std::size_t keep = std::min<std::size_t>(
		static_cast<std::size_t>(keepCount), backups.size());
	std::size_t deleted = 0;
	for (std::size_t index = keep; index < backups.size(); ++index) {
		if (!std::filesystem::remove(backups[index], filesystemError) || filesystemError) {
			throw ApiError(500, "BACKUP_CLEANUP_FAILED",
						   "Could not delete backup: " + filesystemError.message());
		}
		++deleted;
	}
	return {{"kept", keep}, {"deleted", deleted}};
}

Json toJson(const models::EntryActivity& activity) {
	return {{"entryActivID", activity.entryActivID},
			{"entryID", activity.entryID},
			{"entryActivDesc", activity.entryActivDesc},
			{"entryActivCost", activity.entryActivCost}};
}

Json toJson(const models::Client& client) {
	return {{"clientID", client.clientID}, {"clientName", client.clientName},
			{"deleted", client.deleted}};
}

Json toJson(const models::Project& project) {
	return {{"projectID", project.projectID},
			{"clientID", project.clientID},
			{"projectName", project.projectName},
			{"deleted", project.deleted},
			{"totalCost", project.totalCost}};
}

Json toJson(const models::Employee& employee) {
	return {{"fID", employee.fID},
			{"fName", employee.fName},
			{"fCost", employee.fCost},
			{"deleted", employee.deleted}};
}

Json toJson(const models::Equipment& equipment) {
	return {{"eqID", equipment.eqID}, {"eqName", equipment.eqName},
			{"deleted", equipment.deleted},
			{"eqCostParado", equipment.eqCostParado},
			{"eqCostFuncionamento", equipment.eqCostFuncionamento}};
}

Json toJson(const models::EntrySummary& entry) {
	Json observation = nullptr;
	if (entry.entryObs.has_value()) observation = *entry.entryObs;
	return {{"entryID", entry.entryID},
			{"entryDate", entry.entryDate},
			{"employeeCost", entry.employeeCost},
			{"activityCost", entry.activityCost},
			{"equipmentCost", entry.equipmentCost},
			{"projectName", entry.projectName},
			{"clientName", entry.clientName},
			{"entryObs", std::move(observation)}};
}

Json toJson(const models::EntryEmployee& employee) {
	return {{"entryID", employee.entryID},
			{"fID", employee.fID},
			{"entryFDuration", employee.entryFDuration},
			{"entryFCost", employee.entryFCost}};
}

Json toJson(const models::EntryEquipment& equipment) {
	return {{"entryID", equipment.entryID},
			{"eqID", equipment.eqID},
			{"entryEqDurationParado", equipment.entryEqDurationParado},
			{"entryEqDurationFuncionamento", equipment.entryEqDurationFuncionamento},
			{"entryEqCostParado", equipment.entryEqCostParado},
			{"entryEqCostFuncionamento", equipment.entryEqCostFuncionamento}};
}

void ensureEntryExists(sqlite3* db, models::Id entryID) {
	bool exists = false;
	std::string error;
	if (!entryExists(db, entryID, exists, &error)) {
		throwDatabaseError(db, error);
	}
	if (!exists) {
		throw ApiError(404, "ENTRY_NOT_FOUND", "Entry was not found.");
	}
}

bool knownPath(const std::string& path, std::string& allowedMethods) {
	if (path == "/api/health") {
		allowedMethods = "GET, OPTIONS";
		return true;
	}
	if (path == "/api/clients" || path == "/api/projects" ||
		path == "/api/employees" || path == "/api/equipment") {
		allowedMethods = "GET, POST, OPTIONS";
		return true;
	}
	if (path == "/api/entries") {
		allowedMethods = "GET, POST, OPTIONS";
		return true;
	}
	if (path == "/api/backups") {
		allowedMethods = "POST, DELETE, OPTIONS";
		return true;
	}
	static const std::regex catalogDelete(
		R"(^/api/(clients|projects|employees|equipment)/[0-9]+$)");
	if (std::regex_match(path, catalogDelete)) {
		allowedMethods = "DELETE, OPTIONS";
		return true;
	}
	static const std::regex entryDelete(R"(^/api/entries/[0-9]+$)");
	if (std::regex_match(path, entryDelete)) {
		allowedMethods = "DELETE, OPTIONS";
		return true;
	}
	static const std::regex entryDetails(
		R"(^/api/entries/[0-9]+/(activities|employees|equipment)$)");
	if (std::regex_match(path, entryDetails)) {
		allowedMethods = "GET, OPTIONS";
		return true;
	}
	return false;
}

void configureRoutes(httplib::Server& server, sqlite3* db) {
	const auto guarded = [db](auto handler) {
		return [db, handler](const httplib::Request& request,
							 httplib::Response& response) {
			try {
				handler(db, request, response);
			} catch (const ApiError& error) {
				sendError(response, error.status, error.code, error.what());
			} catch (const std::exception& error) {
				sendError(response, 500, "INTERNAL_ERROR", error.what());
			}
		};
	};

	server.set_payload_max_length(1024 * 1024);
	server.new_task_queue = [] { return new httplib::ThreadPool(1); };

	server.Options(R"(/.*)", [](const httplib::Request&, httplib::Response& response) {
		addCorsHeaders(response);
		response.status = 204;
	});

	const auto softDelete = [](sqlite3* db, const httplib::Request& request,
							   httplib::Response& response, auto markDeleted,
							   const char* idName) {
		const models::Id id = requestPathId(request);
		bool changed = false;
		std::string error;
		if (!markDeleted(db, id, changed, &error)) {
			throwDatabaseError(db, error);
		}
		if (!changed) {
			throw ApiError(404, "RESOURCE_NOT_FOUND",
						   "Record was not found or is already deleted.");
		}
		sendSuccess(response, 200, Json{{idName, id}, {"deleted", true}});
	};

	server.Delete(R"(/api/clients/([0-9]+))", guarded(
		[softDelete](sqlite3* db, const httplib::Request& request,
					 httplib::Response& response) {
			softDelete(db, request, response, markClientDeleted, "clientID");
		}));
	server.Delete(R"(/api/projects/([0-9]+))", guarded(
		[softDelete](sqlite3* db, const httplib::Request& request,
					 httplib::Response& response) {
			softDelete(db, request, response, markProjectDeleted, "projectID");
		}));
	server.Delete(R"(/api/employees/([0-9]+))", guarded(
		[softDelete](sqlite3* db, const httplib::Request& request,
					 httplib::Response& response) {
			softDelete(db, request, response, markEmployeeDeleted, "fID");
		}));
	server.Delete(R"(/api/equipment/([0-9]+))", guarded(
		[softDelete](sqlite3* db, const httplib::Request& request,
					 httplib::Response& response) {
			softDelete(db, request, response, markEquipmentDeleted, "eqID");
		}));
	server.Delete(R"(/api/entries/([0-9]+))", guarded(
		[](sqlite3* db, const httplib::Request& request,
		   httplib::Response& response) {
			const models::Id entryID = requestPathId(request);
			bool changed = false;
			std::string error;
			if (!markEntryDeleted(db, entryID, changed, &error)) {
				throwDatabaseError(db, error);
			}
			if (!changed) {
				throw ApiError(404, "ENTRY_NOT_FOUND",
							   "Entry was not found or is already deleted.");
			}
			sendSuccess(response, 200,
						Json{{"entryID", entryID}, {"deleted", true}});
		}));

	server.Post("/api/backups", guarded([](sqlite3* db, const httplib::Request&,
										  httplib::Response& response) {
		const std::string fileName = createDatabaseBackup(db);
		sendSuccess(response, 201,
					{{"fileName", fileName}, {"createdAt", fileName.substr(0, 12)}});
	}));

	server.Delete("/api/backups", guarded([](sqlite3*, const httplib::Request& request,
											 httplib::Response& response) {
		sendSuccess(response, 200, clearOldBackups(requiredKeepCount(request)));
	}));

	server.Get("/api/health", guarded([](sqlite3*, const httplib::Request&,
										 httplib::Response& response) {
		sendSuccess(response, 200, Json{{"status", "ok"}});
	}));

	server.Get("/api/clients", guarded([](sqlite3* db, const httplib::Request& request,
										 httplib::Response& response) {
		std::vector<models::Client> clients;
		std::string error;
		const bool includeDeleted = request.has_param("includeDeleted") &&
			(request.get_param_value("includeDeleted") == "true" ||
			 request.get_param_value("includeDeleted") == "1");
		if (!getClients(db, clients, includeDeleted, &error)) {
			throwDatabaseError(db, error);
		}
		Json data = Json::array();
		for (const auto& client : clients) data.push_back(toJson(client));
		sendSuccess(response, 200, std::move(data));
	}));

	server.Get("/api/projects", guarded([](sqlite3* db, const httplib::Request& request,
										  httplib::Response& response) {
		std::vector<models::Project> projects;
		std::string error;
		const bool includeDeleted = request.has_param("includeDeleted") &&
			(request.get_param_value("includeDeleted") == "true" ||
			 request.get_param_value("includeDeleted") == "1");
		if (!getProjects(db, projects, includeDeleted, &error)) {
			throwDatabaseError(db, error);
		}
		Json data = Json::array();
		for (const auto& project : projects) data.push_back(toJson(project));
		sendSuccess(response, 200, std::move(data));
	}));

	server.Get("/api/employees", guarded([](sqlite3* db, const httplib::Request& request,
										   httplib::Response& response) {
		std::vector<models::Employee> employees;
		std::string error;
		const bool includeDeleted = request.has_param("includeDeleted") &&
			(request.get_param_value("includeDeleted") == "true" ||
			 request.get_param_value("includeDeleted") == "1");
		if (!getEmployees(db, employees, includeDeleted, &error)) {
			throwDatabaseError(db, error);
		}
		Json data = Json::array();
		for (const auto& employee : employees) data.push_back(toJson(employee));
		sendSuccess(response, 200, std::move(data));
	}));

	server.Get("/api/equipment", guarded([](sqlite3* db, const httplib::Request& request,
										   httplib::Response& response) {
		std::vector<models::Equipment> equipment;
		std::string error;
		const bool includeDeleted = request.has_param("includeDeleted") &&
			(request.get_param_value("includeDeleted") == "true" ||
			 request.get_param_value("includeDeleted") == "1");
		if (!getEquipment(db, equipment, includeDeleted, &error)) {
			throwDatabaseError(db, error);
		}
		Json data = Json::array();
		for (const auto& item : equipment) data.push_back(toJson(item));
		sendSuccess(response, 200, std::move(data));
	}));

	server.Post("/api/clients", guarded([](sqlite3* db,
										   const httplib::Request& request,
										   httplib::Response& response) {
		const Json body = parseJsonBody(request);
		models::Client client{0, requiredString(body, "clientName")};
		std::string error;
		if (!addClient(db, client, &error)) {
			throwDatabaseError(db, error);
		}
		client.clientID = sqlite3_last_insert_rowid(db);
		sendSuccess(response, 201,
					Json{{"clientID", client.clientID},
						 {"clientName", client.clientName}});
	}));

	server.Post("/api/projects", guarded([](sqlite3* db,
											 const httplib::Request& request,
											 httplib::Response& response) {
		const Json body = parseJsonBody(request);
		models::Project project{0, requiredId(body, "clientID"),
								requiredString(body, "projectName")};
		std::string error;
		if (!addProject(db, project, &error)) {
			throwDatabaseError(db, error);
		}
		project.projectID = sqlite3_last_insert_rowid(db);
		sendSuccess(response, 201,
					Json{{"projectID", project.projectID},
						 {"clientID", project.clientID},
						 {"projectName", project.projectName}});
	}));

	server.Post("/api/employees", guarded([](sqlite3* db,
											  const httplib::Request& request,
											  httplib::Response& response) {
		const Json body = parseJsonBody(request);
		models::Employee employee{0, requiredString(body, "fName"),
								  requiredNumber(body, "fCost")};
		std::string error;
		if (!addEmployee(db, employee, &error)) {
			throwDatabaseError(db, error);
		}
		employee.fID = sqlite3_last_insert_rowid(db);
		sendSuccess(response, 201,
					Json{{"fID", employee.fID}, {"fName", employee.fName},
						 {"fCost", employee.fCost}});
	}));

	server.Post("/api/equipment", guarded([](sqlite3* db,
											  const httplib::Request& request,
											  httplib::Response& response) {
		const Json body = parseJsonBody(request);
		models::Equipment equipment{0, requiredString(body, "eqName")};
		equipment.eqCostParado = requiredNumber(body, "eqCostParado");
		equipment.eqCostFuncionamento =
			requiredNumber(body, "eqCostFuncionamento");
		std::string error;
		if (!addEquipment(db, equipment, &error)) {
			throwDatabaseError(db, error);
		}
		equipment.eqID = sqlite3_last_insert_rowid(db);
		sendSuccess(response, 201,
					Json{{"eqID", equipment.eqID},
						 {"eqName", equipment.eqName},
						 {"eqCostParado", equipment.eqCostParado},
						 {"eqCostFuncionamento", equipment.eqCostFuncionamento}});
	}));

	server.Get("/api/entries", guarded([](sqlite3* db,
											 const httplib::Request& request,
										 httplib::Response& response) {
		models::Id page = 1;
		if (request.has_param("page")) {
			const std::string value = request.get_param_value("page");
			const auto parsed = std::from_chars(value.data(),
												 value.data() + value.size(), page);
			if (parsed.ec != std::errc{} ||
				parsed.ptr != value.data() + value.size() || page <= 0 ||
				page - 1 > std::numeric_limits<models::Id>::max() / entryPageSize) {
				throw ApiError(400, "INVALID_PAGE",
							   "page must be a positive integer within range.");
			}
		}

		std::vector<models::EntrySummary> entries;
		models::Id totalCount = 0;
		std::string error;
		if (!getEntryPage(db, (page - 1) * entryPageSize, entryPageSize,
						  entries, totalCount, &error)) {
			throwDatabaseError(db, error);
		}

		Json items = Json::array();
		for (const auto& entry : entries) items.push_back(toJson(entry));
		const models::Id totalPages =
			totalCount / entryPageSize + (totalCount % entryPageSize != 0 ? 1 : 0);
		sendSuccess(response, 200,
					{{"items", std::move(items)},
					 {"page", page},
					 {"pageSize", entryPageSize},
					 {"totalCount", totalCount},
					 {"totalPages", totalPages}});
	}));

	server.Post("/api/entries", guarded([](sqlite3* db,
											const httplib::Request& request,
											httplib::Response& response) {
		const Json body = parseJsonBody(request);
		models::Entry entry;
		entry.projectID = requiredId(body, "projectID");
		entry.entryDate = requiredString(body, "entryDate");
		if (!validDate(entry.entryDate)) {
			throw ApiError(400, "INVALID_FIELD",
						   "entryDate must be a valid date in YYYY-MM-DD format.");
		}
		const auto observation = body.find("entryObs");
		if (observation != body.end() && !observation->is_null()) {
			if (!observation->is_string()) {
				throw ApiError(400, "INVALID_FIELD",
							   "entryObs must be a string or null.");
			}
			entry.entryObs = observation->get<std::string>();
		}
		entry.activities = parseActivities(body);
		entry.employees = parseEmployees(body);
		entry.equipment = parseEquipment(body);

		models::Id entryID = 0;
		std::string error;
		if (!createEntry(db, entry, &entryID, &error)) {
			throwDatabaseError(db, error);
		}
		sendSuccess(response, 201, Json{{"entryID", entryID}});
	}));

	server.Get(R"(/api/entries/([0-9]+)/activities)",
			   guarded([](sqlite3* db, const httplib::Request& request,
						  httplib::Response& response) {
		const models::Id entryID = requestPathId(request);
		ensureEntryExists(db, entryID);
		std::vector<models::EntryActivity> activities;
		std::string error;
		if (!getEntryActivities(db, entryID, activities, &error)) {
			throwDatabaseError(db, error);
		}
		Json data = Json::array();
		for (const auto& activity : activities) {
			data.push_back(toJson(activity));
		}
		sendSuccess(response, 200, std::move(data));
	}));

	server.Get(R"(/api/entries/([0-9]+)/employees)",
			   guarded([](sqlite3* db, const httplib::Request& request,
						  httplib::Response& response) {
		const models::Id entryID = requestPathId(request);
		ensureEntryExists(db, entryID);
		std::vector<models::EntryEmployee> employees;
		std::string error;
		if (!getEntryEmployees(db, entryID, employees, &error)) {
			throwDatabaseError(db, error);
		}
		Json data = Json::array();
		for (const auto& employee : employees) {
			data.push_back(toJson(employee));
		}
		sendSuccess(response, 200, std::move(data));
	}));

	server.Get(R"(/api/entries/([0-9]+)/equipment)",
			   guarded([](sqlite3* db, const httplib::Request& request,
						  httplib::Response& response) {
		const models::Id entryID = requestPathId(request);
		ensureEntryExists(db, entryID);
		std::vector<models::EntryEquipment> equipment;
		std::string error;
		if (!getEntryEquipment(db, entryID, equipment, &error)) {
			throwDatabaseError(db, error);
		}
		Json data = Json::array();
		for (const auto& item : equipment) {
			data.push_back(toJson(item));
		}
		sendSuccess(response, 200, std::move(data));
	}));

	server.set_error_handler([](const httplib::Request& request,
								httplib::Response& response) {
		const auto contentType = response.headers.find("Content-Type");
		if (!response.body.empty() && contentType != response.headers.end() &&
			contentType->second.find("application/json") == 0) {
			return;
		}

		std::string allowedMethods;
		if (knownPath(request.path, allowedMethods)) {
			sendError(response, 405, "METHOD_NOT_ALLOWED",
					  "The HTTP method is not allowed for this route.");
			response.set_header("Allow", allowedMethods);
			return;
		}
		sendError(response, 404, "ROUTE_NOT_FOUND", "Route was not found.");
	});
}

bool initializeDatabase(sqlite3* db, std::string& error) {
	char* sqliteError = nullptr;
	int result = sqlite3_exec(db, "PRAGMA foreign_keys = ON", nullptr, nullptr,
							  &sqliteError);
	if (result != SQLITE_OK) {
		error = sqliteError != nullptr ? sqliteError : sqlite3_errmsg(db);
		sqlite3_free(sqliteError);
		return false;
	}
	sqlite3_free(sqliteError);

	sqlite3_stmt* statement = nullptr;
	result = sqlite3_prepare_v2(db, "PRAGMA foreign_keys", -1, &statement, nullptr);
	if (result == SQLITE_OK) {
		result = sqlite3_step(statement);
	}
	const bool enabled =
		result == SQLITE_ROW && sqlite3_column_int(statement, 0) == 1;
	sqlite3_finalize(statement);
	if (!enabled) {
		error = "SQLite foreign-key enforcement could not be enabled.";
		return false;
	}
	return true;
}

bool readPort(int& port) {
	const char* configuredPort = std::getenv("PORT");
	if (configuredPort == nullptr || *configuredPort == '\0') {
		port = 8080;
		return true;
	}
	const std::string value(configuredPort);
	int parsed = 0;
	const auto result = std::from_chars(value.data(), value.data() + value.size(),
										parsed);
	if (result.ec != std::errc{} || result.ptr != value.data() + value.size() ||
		parsed < 1 || parsed > 65535) {
		return false;
	}
	port = parsed;
	return true;
}

}  // namespace

int main() {
	int port = 0;
	if (!readPort(port)) {
		std::cerr << "PORT must be an integer between 1 and 65535.\n";
		return 2;
	}

	const char* configuredDatabasePath = std::getenv("DATABASE_PATH");
	const std::string databasePath =
		configuredDatabasePath != nullptr && *configuredDatabasePath != '\0'
			? configuredDatabasePath
			: "data/app.db";

	sqlite3* rawDatabase = nullptr;
	int result = sqlite3_open_v2(databasePath.c_str(), &rawDatabase,
								 SQLITE_OPEN_READWRITE | SQLITE_OPEN_CREATE |
									 SQLITE_OPEN_FULLMUTEX,
								 nullptr);
	if (result != SQLITE_OK) {
		std::cerr << "Could not open SQLite database: "
				  << (rawDatabase != nullptr ? sqlite3_errmsg(rawDatabase)
											 : "unknown SQLite error")
				  << '\n';
		if (rawDatabase != nullptr) {
			sqlite3_close_v2(rawDatabase);
		}
		return 1;
	}
	std::unique_ptr<sqlite3, decltype(&sqlite3_close_v2)> database(
		rawDatabase, &sqlite3_close_v2);
	sqlite3_busy_timeout(database.get(), 5000);
	sqlite3_extended_result_codes(database.get(), 1);

	std::string databaseError;
	if (!initializeDatabase(database.get(), databaseError)) {
		std::cerr << "Could not initialize SQLite connection: " << databaseError
				  << '\n';
		return 1;
	}

	httplib::Server server;
	configureRoutes(server, database.get());
	activeServer = &server;
	std::signal(SIGINT, stopServer);

	const char* configuredHost = std::getenv("HOST");
	const std::string host =
		configuredHost != nullptr && *configuredHost != '\0'
			? configuredHost
			: "127.0.0.1";

	#ifdef _WIN32
		const auto pid = GetCurrentProcessId();
	#else
		const auto pid = getpid();
	#endif
	std::cout << "PID: " << pid << '\n';
	std::cout << "HTTP server listening at http://" << host << ':' << port
			  << " using database " << databasePath << '\n';
	const bool started = server.listen(host, port);
	activeServer = nullptr;
	if (!started) {
		std::cerr << "HTTP server could not listen on " << host << ':' << port
				  << ".\n";
		return 1;
	}
	return 0;
}
