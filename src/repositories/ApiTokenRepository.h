#pragma once
// repositories/ApiTokenRepository.h
#include <optional>
#include <string>
#include <vector>

namespace zion {

struct ApiToken {
    std::string id;
    std::string user_id;
    std::string name;
    std::string token_hash;
    std::string last_used_at;
    std::string created_at;
    std::string revoked_at;
    std::string expires_at;  // empty: does not expire
};

class ApiTokenRepository {
public:
    // Create a new token record (token_hash is SHA-256 of the plaintext).
    ApiToken create(const std::string& user_id,
                    const std::string& name,
                    const std::string& token_hash);

    // A token of a login, valid for the given hours.
    ApiToken create_login(const std::string& user_id, const std::string& token_hash,
                          int hours);

    // Revokes a user's login tokens, except the one with this hash.
    void revoke_logins(const std::string& user_id, const std::string& except_hash);

    // Find by token_hash (used during authentication).
    std::optional<ApiToken> find_by_hash(const std::string& token_hash);

    // List all non-revoked tokens for a user.
    std::vector<ApiToken> list_for_user(const std::string& user_id);

    // Revokes one of the user's tokens; NotFoundError if the user has no such token.
    void revoke(const std::string& id, const std::string& user_id);

    // Update last_used_at to now.
    void touch(const std::string& id);
};

}  // namespace zion
