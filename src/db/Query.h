#pragma once
// Query — run SQL whose number of bind parameters is only known at run time.

#include <drogon/orm/DbClient.h>
#include <optional>
#include <string>
#include <vector>

namespace zion::db {

// Bind an empty string as SQL NULL. (A null char pointer cannot be bound.)
inline std::optional<std::string> or_null(const std::string& s) {
    if (s.empty()) return std::nullopt;
    return s;
}

// Blocks like execSqlSync and throws the same exceptions. Binds params to
// $1, $2, ... in order, however many there are.
inline drogon::orm::Result exec_params(const drogon::orm::DbClientPtr& db,
                                       const std::string& sql,
                                       const std::vector<std::string>& params) {
    drogon::orm::Result result(nullptr);
    {
        auto binder = *db << sql;
        for (const auto& p : params) binder << p;
        binder << drogon::orm::Mode::Blocking;
        binder >> [&result](const drogon::orm::Result& r) { result = r; };
        binder.exec();
    }
    return result;
}

}  // namespace zion::db
