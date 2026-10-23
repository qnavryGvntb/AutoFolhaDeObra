cmake_minimum_required(VERSION 3.20)
project(FolhaDeObraServer LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)

find_package(SQLite3 REQUIRED)
include(FetchContent)

set(HTTPLIB_REQUIRE_OPENSSL OFF CACHE BOOL "" FORCE)
set(HTTPLIB_USE_OPENSSL_IF_AVAILABLE OFF CACHE BOOL "" FORCE)

FetchContent_Declare(
    cpp_httplib
    GIT_REPOSITORY https://github.com/yhirose/cpp-httplib.git
    GIT_TAG v0.20.1
    GIT_SHALLOW TRUE
)
FetchContent_Declare(
    nlohmann_json
    GIT_REPOSITORY https://github.com/nlohmann/json.git
    GIT_TAG v3.12.0
    GIT_SHALLOW TRUE
)
FetchContent_MakeAvailable(cpp_httplib nlohmann_json)

add_executable(server
    main.cpp
    database.cpp
    models.cpp
)
target_link_libraries(server PRIVATE
    SQLite3::SQLite3
    httplib::httplib
    nlohmann_json::nlohmann_json
)
if(WIN32)
    target_link_libraries(server PRIVATE ws2_32)
endif()

add_executable(setup setup.cpp)
target_link_libraries(setup PRIVATE SQLite3::SQLite3)