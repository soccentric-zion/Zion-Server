#include <json/json.h>
#include "services/AuthService.h"
#include "util/Hash.h"
#include "util/Errors.h"
#include "util/Uuid.h"

#include <spdlog/spdlog.h>

#include <stdexcept>

namespace zion {

namespace {
std::string ip_detail(const std::string& ip) {
    Json::Value detail;
    detail["ip"] = ip;
    return Json::FastWriter{}.write(detail);
}
}  // namespace

namespace {
constexpr int kLoginHours = 12;
constexpr std::size_t kMinPassword = 8;
}  // namespace

AuthService::AuthService(const AuthSettings& cfg) : cfg_(cfg) {}

std::optional<LoginResult> AuthService::login(const std::string& username,
                                               const std::string& password,
                                               const std::string& remote_ip) {
    auto user_opt = user_repo_.find_by_username(username);
    if (!user_opt) {
        spdlog::info("auth: login failed (unknown user) username={} ip={}",
                     username, remote_ip);
        return std::nullopt;
    }

    if (!util::argon2id_verify(password, user_opt->password_hash)) {
        spdlog::info("auth: login failed (bad password) username={} ip={}",
                     username, remote_ip);
        audit_repo_.log("", "auth.login.failed", "user", user_opt->id,
                        ip_detail(remote_ip));
        return std::nullopt;
    }

    const std::string token = util::random_token(32);
    const auto session =
        token_repo_.create_login(user_opt->id, util::sha256_hex(token), kLoginHours);
    audit_repo_.log(user_opt->id, "auth.login", "user", user_opt->id,
                    ip_detail(remote_ip));
    spdlog::info("auth: login ok username={}", username);
    return LoginResult{*user_opt, token, session.expires_at};
}

void AuthService::logout(const std::string& token) {
    if (auto found = token_repo_.find_by_hash(util::sha256_hex(token))) {
        token_repo_.revoke(found->id, found->user_id);
    }
}

std::pair<ApiToken, std::string> AuthService::create_api_token(
    const std::string& user_id,
    const std::string& name) {
    std::string plaintext = util::random_token(32);
    std::string hash      = util::sha256_hex(plaintext);
    auto token = token_repo_.create(user_id, name, hash);
    audit_repo_.log(user_id, "token.created", "api_token", token.id, "{}");
    return {token, plaintext};
}

std::optional<std::string> AuthService::authenticate_token(
    const std::string& plaintext_token) {
    std::string hash = util::sha256_hex(plaintext_token);
    auto token_opt   = token_repo_.find_by_hash(hash);
    if (!token_opt) return std::nullopt;
    token_repo_.touch(token_opt->id);
    return token_opt->user_id;
}

void AuthService::change_password(const std::string& user_id,
                                   const std::string& old_password,
                                   const std::string& new_password,
                                   const std::string& current_token) {
    if (new_password.size() < kMinPassword) {
        throw ValidationError("the new password needs at least 8 characters");
    }
    auto user_opt = user_repo_.find_by_id(user_id);
    if (!user_opt) throw AuthError("user not found");

    if (!util::argon2id_verify(old_password, user_opt->password_hash)) {
        throw AuthError("incorrect current password");
    }

    util::Argon2Params p{cfg_.argon2_mem_kib, cfg_.argon2_iter, cfg_.argon2_parallel};
    std::string new_hash = util::argon2id_hash(new_password, p);
    user_repo_.update_password(user_id, new_hash);
    token_repo_.revoke_logins(user_id, util::sha256_hex(current_token));
    audit_repo_.log(user_id, "auth.password_changed", "user", user_id, "{}");
}

void AuthService::create_first_admin(const std::string& password) {
    if (user_repo_.any()) return;
    if (password.size() < kMinPassword) {
        throw std::runtime_error(
            "set ZION_ADMIN_PASSWORD (at least 8 characters) to create the admin account");
    }
    util::Argon2Params p{cfg_.argon2_mem_kib, cfg_.argon2_iter, cfg_.argon2_parallel};
    user_repo_.create("admin", util::argon2id_hash(password, p));
    spdlog::info("auth: created the user 'admin'");
}

std::vector<ApiToken> AuthService::list_tokens(const std::string& user_id) {
    return token_repo_.list_for_user(user_id);
}

void AuthService::revoke_token(const std::string& token_id,
                                const std::string& actor_user_id) {
    token_repo_.revoke(token_id, actor_user_id);
    audit_repo_.log(actor_user_id, "token.revoked", "api_token", token_id, "{}");
}

std::optional<User> AuthService::get_user(const std::string& user_id) {
    return user_repo_.find_by_id(user_id);
}

}  // namespace zion
