#pragma once

#include <string>
#include <memory>
#include <optional>
#include <chrono>
#include <vector>

namespace distcache::store {

enum class SetMode {
    ALWAYS,     // Default mode - always set
    NX,         // Set only if key doesn't exist
    XX          // Set only if key exists
};

struct SetOptions {
    SetMode mode = SetMode::ALWAYS;
    std::optional<std::chrono::milliseconds> ttl;
};

struct KeyMetadata {
    std::chrono::system_clock::time_point created_at;
    std::chrono::system_clock::time_point last_accessed_at;
    std::chrono::system_clock::time_point expires_at;
    uint64_t access_count = 0;
    size_t value_size = 0;
    bool has_ttl = false;
};

class KVStore {
public:
    virtual ~KVStore() = default;
    
    // Basic operations
    virtual bool set(const std::string& key, const std::string& value, 
                    const SetOptions& options = {}) = 0;
    virtual std::optional<std::string> get(const std::string& key) = 0;
    virtual bool del(const std::string& key) = 0;
    virtual bool exists(const std::string& key) const = 0;
    
    // TTL operations
    virtual bool expire(const std::string& key, std::chrono::seconds seconds) = 0;
    virtual std::optional<std::chrono::seconds> ttl(const std::string& key) const = 0;
    virtual bool persist(const std::string& key) = 0;
    
    // Bulk operations
    virtual std::vector<std::optional<std::string>> mget(
        const std::vector<std::string>& keys) = 0;
    virtual bool mset(const std::vector<std::pair<std::string, std::string>>& kvs) = 0;
    
    // Metadata
    virtual std::optional<KeyMetadata> get_metadata(const std::string& key) const = 0;
    virtual size_t size() const = 0;
    virtual void clear() = 0;
    
    // Stats
    virtual size_t memory_usage() const = 0;
    virtual std::vector<std::string> keys(const std::string& pattern = "*") const = 0;
};

std::unique_ptr<KVStore> create_memory_store();

} // namespace distcache::store