#pragma once

#include <string>
#include <vector>
#include <unordered_map>
#include <unordered_set>
#include <memory>
#include <optional>
#include <regex>

namespace distcache::auth {

enum class Permission {
    READ,
    WRITE,
    ADMIN,
    PUBSUB,
    SCRIPT,
    DANGEROUS  // Commands like FLUSHDB, CONFIG
};

struct User {
    std::string username;
    std::string password_hash;  // SHA256 hash
    bool enabled = true;
    
    // Permissions
    std::unordered_set<Permission> permissions;
    std::unordered_set<std::string> allowed_commands;
    std::unordered_set<std::string> denied_commands;
    std::vector<std::regex> allowed_key_patterns;
    std::vector<std::regex> denied_key_patterns;
    
    // Connection limits
    std::optional<size_t> max_connections;
    std::optional<size_t> max_commands_per_second;
    std::optional<size_t> max_memory_mb;
    
    // Metadata
    std::string created_at;
    std::string last_login;
    size_t failed_login_attempts = 0;
};

class ACLManager {
public:
    ACLManager();
    ~ACLManager();
    
    // User management
    bool add_user(const User& user);
    bool update_user(const User& user);
    bool delete_user(const std::string& username);
    std::optional<User> get_user(const std::string& username);
    std::vector<User> list_users();
    
    // Authentication
    bool authenticate(const std::string& username, const std::string& password);
    bool authenticate_with_token(const std::string& token);
    std::string generate_token(const std::string& username);
    bool revoke_token(const std::string& token);
    
    // Authorization
    bool authorize_command(const std::string& username, 
                          const std::string& command,
                          const std::vector<std::string>& args);
    bool authorize_key_access(const std::string& username,
                             const std::string& key,
                             Permission permission);
    
    // ACL rules
    bool add_acl_rule(const std::string& rule);
    bool remove_acl_rule(const std::string& rule);
    std::vector<std::string> list_acl_rules();
    
    // Default policies
    void set_default_user_permissions(const std::unordered_set<Permission>& perms);
    void set_password_policy(size_t min_length, bool require_special_chars);
    
    // Persistence
    bool save_to_file(const std::string& filename);
    bool load_from_file(const std::string& filename);
    
    // Audit
    void enable_audit_log(const std::string& log_file);
    void log_access(const std::string& username, 
                   const std::string& command,
                   bool allowed);
    
private:
    class Impl;
    std::unique_ptr<Impl> impl_;
};

// Helper functions
std::string hash_password(const std::string& password);
bool verify_password(const std::string& password, const std::string& hash);
std::string generate_random_token(size_t length = 32);

// ACL rule parser
class ACLRule {
public:
    explicit ACLRule(const std::string& rule_string);
    
    bool matches(const std::string& username,
                const std::string& command,
                const std::vector<std::string>& args) const;
    
    std::string to_string() const;
    
private:
    std::string username_pattern_;
    std::string command_pattern_;
    std::vector<std::string> key_patterns_;
    std::unordered_set<Permission> permissions_;
    bool allow_ = true;
};

} // namespace distcache::auth