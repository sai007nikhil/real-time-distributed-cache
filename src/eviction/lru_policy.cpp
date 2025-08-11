#include "eviction/eviction_policy.h"
#include <unordered_map>
#include <list>
#include <mutex>
#include <chrono>

namespace distcache::eviction {

class LRUPolicy : public EvictionPolicy {
private:
    struct KeyInfo {
        std::string key;
        size_t size_bytes;
        int64_t last_access_time;
        uint64_t access_count;
        std::list<std::string>::iterator list_iter;
    };
    
    mutable std::mutex mutex_;
    std::unordered_map<std::string, KeyInfo> key_map_;
    std::list<std::string> access_list_;  // Front = most recent, Back = least recent
    size_t total_size_ = 0;
    
    int64_t get_current_time() const {
        return std::chrono::system_clock::now().time_since_epoch().count();
    }
    
public:
    void on_access(const std::string& key) override {
        std::lock_guard<std::mutex> lock(mutex_);
        
        auto it = key_map_.find(key);
        if (it != key_map_.end()) {
            // Move to front of list (most recently used)
            access_list_.erase(it->second.list_iter);
            access_list_.push_front(key);
            it->second.list_iter = access_list_.begin();
            it->second.last_access_time = get_current_time();
            it->second.access_count++;
        }
    }
    
    void on_add(const std::string& key, size_t size_bytes) override {
        std::lock_guard<std::mutex> lock(mutex_);
        
        // Remove if already exists
        auto it = key_map_.find(key);
        if (it != key_map_.end()) {
            total_size_ -= it->second.size_bytes;
            access_list_.erase(it->second.list_iter);
        }
        
        // Add to front of list
        access_list_.push_front(key);
        
        KeyInfo info;
        info.key = key;
        info.size_bytes = size_bytes;
        info.last_access_time = get_current_time();
        info.access_count = 1;
        info.list_iter = access_list_.begin();
        
        key_map_[key] = info;
        total_size_ += size_bytes;
    }
    
    void on_remove(const std::string& key) override {
        std::lock_guard<std::mutex> lock(mutex_);
        
        auto it = key_map_.find(key);
        if (it != key_map_.end()) {
            total_size_ -= it->second.size_bytes;
            access_list_.erase(it->second.list_iter);
            key_map_.erase(it);
        }
    }
    
    void on_update(const std::string& key, size_t new_size_bytes) override {
        std::lock_guard<std::mutex> lock(mutex_);
        
        auto it = key_map_.find(key);
        if (it != key_map_.end()) {
            total_size_ = total_size_ - it->second.size_bytes + new_size_bytes;
            it->second.size_bytes = new_size_bytes;
            
            // Move to front on update
            access_list_.erase(it->second.list_iter);
            access_list_.push_front(key);
            it->second.list_iter = access_list_.begin();
            it->second.last_access_time = get_current_time();
        }
    }
    
    std::vector<EvictionCandidate> get_eviction_candidates(size_t count) override {
        std::lock_guard<std::mutex> lock(mutex_);
        
        std::vector<EvictionCandidate> candidates;
        candidates.reserve(std::min(count, access_list_.size()));
        
        // Start from back of list (least recently used)
        auto it = access_list_.rbegin();
        for (size_t i = 0; i < count && it != access_list_.rend(); ++i, ++it) {
            auto key_it = key_map_.find(*it);
            if (key_it != key_map_.end()) {
                EvictionCandidate candidate;
                candidate.key = key_it->first;
                candidate.size_bytes = key_it->second.size_bytes;
                candidate.last_access_time = key_it->second.last_access_time;
                candidate.access_count = key_it->second.access_count;
                candidate.score = static_cast<double>(i);  // Lower score = evict first
                candidates.push_back(candidate);
            }
        }
        
        return candidates;
    }
    
    std::optional<std::string> get_next_eviction() override {
        std::lock_guard<std::mutex> lock(mutex_);
        
        if (access_list_.empty()) {
            return std::nullopt;
        }
        
        // Return least recently used (back of list)
        return access_list_.back();
    }
    
    void clear() override {
        std::lock_guard<std::mutex> lock(mutex_);
        key_map_.clear();
        access_list_.clear();
        total_size_ = 0;
    }
    
    size_t memory_overhead() const override {
        std::lock_guard<std::mutex> lock(mutex_);
        // Approximate memory used by the data structures
        return key_map_.size() * (sizeof(KeyInfo) + 32) +  // map overhead
               access_list_.size() * 32;  // list node overhead
    }
    
    EvictionStrategy get_strategy() const override {
        return EvictionStrategy::LRU;
    }
};

} // namespace distcache::eviction