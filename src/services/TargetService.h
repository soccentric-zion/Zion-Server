#pragma once
// services/TargetService.h — board registration and heartbeat.
#include "repositories/TargetRepository.h"
#include "repositories/AuditRepository.h"
#include <optional>
#include <string>

namespace zion {

class TargetService {
public:
    std::optional<Board> get_board();
    Board register_board(const Board& b, const std::string& actor_user_id);
    void update_board(const Board& b, const std::string& actor_user_id);
    void heartbeat(const std::string& board_id, const std::string& status);
    void set_online(const std::string& board_id, const std::string& client_version,
                    const std::string& hal_version, const std::string& os_version,
                    const std::string& hostname, const std::string& model);
    void set_offline();
    void update_inventory(const std::string& board_id, const std::string& inventory_json);
    void remove_board(const std::string& actor_user_id);

private:
    TargetRepository target_repo_;
    AuditRepository  audit_repo_;
};

}  // namespace zion
