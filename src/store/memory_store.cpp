#include "store/kv_store.h"
#include <unordered_map>
#include <shared_mutex>
#include <regex>
#include <algorithm>

namespace distcache::store {

class MemoryStore : public KVStore {
private:
    struct Value {
        std::string data;
        KeyMetadata metadata;
    };
    
    mutable std::shared_mutex mutex_;
    std::unordered_map<std::string, Value> store_;
    
    bool is_expired(const Value& value) const {
        if (!value.metadata.has_ttl) {
            return false;
        }
        return std::chrono::system_clock::now() > value.metadata.expires_at;
    }
    
    void cleanup_expired() {
        auto now = std::chrono::system_clock::now();
        for (auto it = store_.begin(); it != store_.end();) {
            if (is_expired(it->second)) {
                it = store_.erase(it);
            } else {
                ++it;
            }
        }
    }
    
public:
    bool set(const std::string& key, const std::string& value, 
            const SetOptions& options) override {
        std::unique_lock lock(mutex_);
        
        auto it = store_.find(key);
        bool exists = (it != store_.end() && !is_expired(it->second));
        
        // Check set mode
        if (options.mode == SetMode::NX && exists) {
            return false;
        }
        if (options.mode == SetMode::XX && !exists) {
            return false;
        }
        
        Value val;
        val.data = value;
        val.metadata.created_at = std::chrono::system_clock::now();
        val.metadata.last_accessed_at = val.metadata.created_at;
        val.metadata.value_size = value.size();
        val.metadata.access_count = 0;
        
        if (options.ttl.has_value()) {
            val.metadata.has_ttl = true;
            val.metadata.expires_at = val.metadata.created_at + options.ttl.value();
        } else {
            val.metadata.has_ttl = false;
        }
        
        store_[key] = std::move(val);
        return true;
    }
    
    std::optional<std::string> get(const std::string& key) override {
        std::unique_lock lock(mutex_);
        
        auto it = store_.find(key);
        if (it == store_.end()) {
            return std::nullopt;
        }
        
        if (is_expired(it->second)) {
            store_.erase(it);
            return std::nullopt;
        }
        
        // Update access metadata
        it->second.metadata.last_accessed_at = std::chrono::system_clock::now();
        it->second.metadata.access_count++;
        
        return it->second.data;
    }
    
    bool del(const std::string& key) override {
        std::unique_lock lock(mutex_);
        return store_.erase(key) > 0;
    }
    
    bool exists(const std::string& key) const override {
        std::shared_lock lock(mutex_);
        auto it = store_.find(key);
        return it != store_.end() && !is_expired(it->second);
    }
    
    bool expire(const std::string& key, std::chrono::seconds seconds) override {
        std::unique_lock lock(mutex_);
        
        auto it = store_.find(key);
        if (it == store_.end() || is_expired(it->second)) {
            return false;
        }
        
        it->second.metadata.has_ttl = true;
        it->second.metadata.expires_at = std::chrono::system_clock::now() + seconds;
        return true;
    }
    
    std::optional<std::chrono::seconds> ttl(const std::string& key) const override {
        std::shared_lock lock(mutex_);
        
        auto it = store_.find(key);
        if (it == store_.end() || is_expired(it->second)) {
            return std::nullopt;
        }
        
        if (!it->second.metadata.has_ttl) {
            return std::chrono::seconds(-1);  // Key exists but has no TTL
        }
        
        auto now = std::chrono::system_clock::now();
        auto remaining = it->second.metadata.expires_at - now;
        return std::chrono::duration_cast<std::chrono::seconds>(remaining);
    }
    
    bool persist(const std::string& key) override {
        std::unique_lock lock(mutex_);
        
        auto it = store_.find(key);
        if (it == store_.end() || is_expired(it->second)) {
            return false;
        }
        
        it->second.metadata.has_ttl = false;
        return true;
    }
    
    std::vector<std::optional<std::string>> mget(
            const std::vector<std::string>& keys) override {
        std::shared_lock lock(mutex_);
        
        std::vector<std::optional<std::string>> results;
        results.reserve(keys.size());
        
        for (const auto& key : keys) {
            auto it = store_.find(key);
            if (it != store_.end() && !is_expired(it->second)) {
                results.push_back(it->second.data);
            } else {
                results.push_back(std::nullopt);
            }
        }
        
        return results;
    }
    
    bool mset(const std::vector<std::pair<std::string, std::string>>& kvs) override {
        std::unique_lock lock(mutex_);
        
        auto now = std::chrono::system_clock::now();
        for (const auto& [key, value] : kvs) {
            Value val;
            val.data = value;
            val.metadata.created_at = now;
            val.metadata.last_accessed_at = now;
            val.metadata.value_size = value.size();
            val.metadata.access_count = 0;
            val.metadata.has_ttl = false;
            
            store_[key] = std::move(val);
        }
        
        return true;
    }
    
    std::optional<KeyMetadata> get_metadata(const std::string& key) const override {
        std::shared_lock lock(mutex_);
        
        auto it = store_.find(key);
        if (it == store_.end() || is_expired(it->second)) {
            return std::nullopt;
        }
        
        return it->second.metadata;
    }
    
    size_t size() const override {
        std::shared_lock lock(mutex_);
        
        // Count non-expired keys
        size_t count = 0;
        for (const auto& [key, value] : store_) {
            if (!is_expired(value)) {
                count++;
            }
        }
        return count;
    }
    
    void clear() override {
        std::unique_lock lock(mutex_);
        store_.clear();
    }
    
    size_t memory_usage() const override {
        std::shared_lock lock(mutex_);
        
        size_t total = 0;
        for (const auto& [key, value] : store_) {
            total += key.size();
            total += value.data.size();
            total += sizeof(KeyMetadata);
        }
        return total;
    }
    
    std::vector<std::string> keys(const std::string& pattern) const override {
        std::shared_lock lock(mutex_);
        
        std::vector<std::string> result;
        
        if (pattern == "*") {
            for (const auto& [key, value] : store_) {
                if (!is_expired(value)) {
                    result.push_back(key);
                }
            }
        } else {
            // Convert glob pattern to regex
            std::string regex_pattern = pattern;
            // Replace * with .*
            size_t pos = 0;
            while ((pos = regex_pattern.find('*', pos)) != std::string::npos) {
                regex_pattern.replace(pos, 1, ".*");
                pos += 2;
            }
            // Replace ? with .
            pos = 0;
            while ((pos = regex_pattern.find('?', pos)) != std::string::npos) {
                regex_pattern.replace(pos, 1, ".");
                pos += 1;
            }
            
            std::regex re(regex_pattern);
            for (const auto& [key, value] : store_) {
                if (!is_expired(value) && std::regex_match(key, re)) {
                    result.push_back(key);
                }
            }
        }
        
        return result;
    }
};

std::unique_ptr<KVStore> create_memory_store() {
    return std::make_unique<MemoryStore>();
}

} // namespace distcache::store