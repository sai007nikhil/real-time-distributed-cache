#pragma once

#include <string>
#include <memory>
#include <vector>
#include <functional>

namespace distcache::eviction {

enum class EvictionStrategy {
    NONE,
    LRU,    // Least Recently Used
    LFU,    // Least Frequently Used
    HYBRID  // Combination of LRU and LFU
};

struct EvictionCandidate {
    std::string key;
    size_t size_bytes;
    int64_t last_access_time;
    uint64_t access_count;
    double score;  // Calculated eviction score (lower = more likely to evict)
};

class EvictionPolicy {
public:
    virtual ~EvictionPolicy() = default;
    
    // Called when a key is accessed (get or set)
    virtual void on_access(const std::string& key) = 0;
    
    // Called when a new key is added
    virtual void on_add(const std::string& key, size_t size_bytes) = 0;
    
    // Called when a key is removed
    virtual void on_remove(const std::string& key) = 0;
    
    // Called when a key is updated (size might have changed)
    virtual void on_update(const std::string& key, size_t new_size_bytes) = 0;
    
    // Get candidates for eviction (returns keys sorted by eviction priority)
    virtual std::vector<EvictionCandidate> get_eviction_candidates(size_t count) = 0;
    
    // Get the next key to evict
    virtual std::optional<std::string> get_next_eviction() = 0;
    
    // Clear all tracking data
    virtual void clear() = 0;
    
    // Get memory overhead of the eviction policy itself
    virtual size_t memory_overhead() const = 0;
    
    // Get strategy type
    virtual EvictionStrategy get_strategy() const = 0;
};

// Factory function
std::unique_ptr<EvictionPolicy> create_eviction_policy(
    EvictionStrategy strategy,
    size_t max_memory_bytes = 0);

} // namespace distcache::eviction