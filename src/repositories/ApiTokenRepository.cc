#include "repositories/ApiTokenRepository.h"
#include "util/Errors.h"
#include "db/DbClient.h"

#include <drogon/orm/DbClient.h>

namespace zion {

ApiToken ApiTokenRepository::create(const std::string& user_id,
                                    const std::string& name,
                                    const std::string& token_hash) {
    auto db = db::get_db_client();
    auto rows = db->execSqlSync(
        "INSERT INTO api_tokens (user_id, name, token_hash)"
        " VALUES ($1::UUID, $2, $3)"
        " RETURNING id,  user_id,  name,  token_hash, "
        "   last_used_at::TEXT,  created_at::TEXT,  revoked_at::TEXT", 
        user_id.c_str(),  name.c_str(),  token_hash.c_str());
    const auto& r = rows[0];
    return ApiToken{
        r["id"].as<std::string>(),
        r["user_id"].as<std::string>(),
        r["name"].as<std::string>(),
        r["token_hash"].as<std::string>(),
        r["last_used_at"].isNull() ? "" : r["last_used_at"].as<std::string>(),
        r["created_at"].as<std::string>(),
        r["revoked_at"].isNull() ? "" : r["revoked_at"].as<std::string>()
    };
}

ApiToken ApiTokenRepository::create_login(const std::string& user_id,
                                          const std::string& token_hash,
                                          int hours) {
    auto rows = db::get_db_client()->execSqlSync(
        "INSERT INTO api_tokens (user_id, name, token_hash, expires_at)"
        " VALUES ($1::UUID, 'login', $2, NOW() + make_interval(hours => $3::INT))"
        " RETURNING id, expires_at::TEXT",
        user_id.c_str(), token_hash.c_str(), std::to_string(hours));
    ApiToken token;
    token.id         = rows[0]["id"].as<std::string>();
    token.user_id    = user_id;
    token.name       = "login";
    token.token_hash = token_hash;
    token.expires_at = rows[0]["expires_at"].as<std::string>();
    return token;
}

void ApiTokenRepository::revoke_logins(const std::string& user_id,
                                       const std::string& except_hash) {
    db::get_db_client()->execSqlSync(
        "UPDATE api_tokens SET revoked_at = NOW()"
        " WHERE user_id = $1::UUID AND expires_at IS NOT NULL AND token_hash <> $2"
        "   AND revoked_at IS NULL",
        user_id.c_str(), except_hash.c_str());
}

std::optional<ApiToken> ApiTokenRepository::find_by_hash(const std::string& token_hash) {
    auto db = db::get_db_client();
    auto rows = db->execSqlSync(
        "SELECT id,  user_id,  name,  token_hash, "
        "  last_used_at::TEXT,  created_at::TEXT,  revoked_at::TEXT"
        " FROM api_tokens WHERE token_hash = $1 AND revoked_at IS NULL"
        "   AND (expires_at IS NULL OR expires_at > NOW())", 
        token_hash.c_str());
    if (rows.empty()) return std::nullopt;
    const auto& r = rows[0];
    return ApiToken{
        r["id"].as<std::string>(),
        r["user_id"].as<std::string>(),
        r["name"].as<std::string>(),
        r["token_hash"].as<std::string>(),
        r["last_used_at"].isNull() ? "" : r["last_used_at"].as<std::string>(),
        r["created_at"].as<std::string>(),
        r["revoked_at"].isNull() ? "" : r["revoked_at"].as<std::string>()
    };
}

std::vector<ApiToken> ApiTokenRepository::list_for_user(const std::string& user_id) {
    auto db = db::get_db_client();
    auto rows = db->execSqlSync(
        "SELECT id,  user_id,  name,  token_hash, "
        "  last_used_at::TEXT,  created_at::TEXT,  revoked_at::TEXT"
        " FROM api_tokens WHERE user_id = $1::UUID AND revoked_at IS NULL"
        " AND expires_at IS NULL"
        " ORDER BY created_at DESC", 
        user_id.c_str());
    std::vector<ApiToken> out;
    for (const auto& r : rows) {
        out.push_back({
            r["id"].as<std::string>(),
            r["user_id"].as<std::string>(),
            r["name"].as<std::string>(),
            r["token_hash"].as<std::string>(),
            r["last_used_at"].isNull() ? "" : r["last_used_at"].as<std::string>(),
            r["created_at"].as<std::string>(),
            r["revoked_at"].isNull() ? "" : r["revoked_at"].as<std::string>()
        });
    }
    return out;
}

void ApiTokenRepository::revoke(const std::string& id, const std::string& user_id) {
    auto db = db::get_db_client();
    const auto done = db->execSqlSync(
        "UPDATE api_tokens SET revoked_at = NOW()"
        " WHERE id = $1::UUID AND user_id = NULLIF($2,'')::UUID",
        id.c_str(), user_id.c_str());
    if (done.affectedRows() == 0) throw NotFoundError("token " + id);
}

void ApiTokenRepository::touch(const std::string& id) {
    auto db = db::get_db_client();
    db->execSqlSync(
        "UPDATE api_tokens SET last_used_at = NOW() WHERE id = $1::UUID", 
        id.c_str());
}

}  // namespace zion
