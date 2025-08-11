#include "eviction/eviction_policy.h"
#include <unordered_map>
#include <map>
#include <mutex>
#include <chrono>

namespace distcache::eviction {

class LFUPolicy : public EvictionPolicy {
private:
    struct KeyInfo {
        std::string key;
        size_t size_bytes;
        int64_t last_access_time;
        uint64_t access_count;
    };
    
    mutable std::mutex mutex_;
    std::unordered_map<std::string, KeyInfo> key_map_;
    std::multimap<uint64_t, std::string> frequency_map_;  // frequency -> key
    
    int64_t get_current_time() const {
        return std::chrono::system_clock::now().time_since_epoch().count();
    }
    
public:
    void on_access(const std::string& key) override {
        std::lock_guard<std::mutex> lock(mutex_);
        
        auto it = key_map_.find(key);
        if (it != key_map_.end()) {
            // Remove from old frequency bucket
            auto range = frequency_map_.equal_range(it->second.access_count);
            for (auto freq_it = range.first; freq_it != range.second; ++freq_it) {
                if (freq_it->second == key) {
                    frequency_map_.erase(freq_it);
                    break;
                }
            }
            
            // Update access count and time
            it->second.access_count++;
            it->second.last_access_time = get_current_time();
            
            // Add to new frequency bucket
            frequency_map_.insert({it->second.access_count, key});
        }
    }
    
    void on_add(const std::string& key, size_t size_bytes) override {
        std::lock_guard<std::mutex> lock(mutex_);
        
        // Remove if already exists
        auto it = key_map_.find(key);
        if (it != key_map_.end()) {
            auto range = frequency_map_.equal_range(it->second.access_count);
            for (auto freq_it = range.first; freq_it != range.second; ++freq_it) {
                if (freq_it->second == key) {
                    frequency_map_.erase(freq_it);
                    break;
                }
            }
        }
        
        KeyInfo info;
        info.key = key;
        info.size_bytes = size_bytes;
        info.last_access_time = get_current_time();
        info.access_count = 1;
        
        key_map_[key] = info;
        frequency_map_.insert({1, key});
    }
    
    void on_remove(const std::string& key) override {
        std::lock_guard<std::mutex> lock(mutex_);
        
        auto it = key_map_.find(key);
        if (it != key_map_.end()) {
            // Remove from frequency map
            auto range = frequency_map_.equal_range(it->second.access_count);
            for (auto freq_it = range.first; freq_it != range.second; ++freq_it) {
                if (freq_it->second == key) {
                    frequency_map_.erase(freq_it);
                    break;
                }
            }
            key_map_.erase(it);
        }
    }
    
    void on_update(const std::string& key, size_t new_size_bytes) override {
        std::lock_guard<std::mutex> lock(mutex_);
        
        auto it = key_map_.find(key);
        if (it != key_map_.end()) {
            it->second.size_bytes = new_size_bytes;
            it->second.last_access_time = get_current_time();
            // Don't change frequency on update
        }
    }
    
    std::vector<EvictionCandidate> get_eviction_candidates(size_t count) override {
        std::lock_guard<std::mutex> lock(mutex_);
        
        std::vector<EvictionCandidate> candidates;
        candidates.reserve(std::min(count, key_map_.size()));
        
        // Start from lowest frequency
        size_t added = 0;
        for (const auto& [freq, key] : frequency_map_) {
            if (added >= count) break;
            
            auto key_it = key_map_.find(key);
            if (key_it != key_map_.end()) {
                EvictionCandidate candidate;
                candidate.key = key;
                candidate.size_bytes = key_it->second.size_bytes;
                candidate.last_access_time = key_it->second.last_access_time;
                candidate.access_count = key_it->second.access_count;
                candidate.score = static_cast<double>(freq);
                candidates.push_back(candidate);
                added++;
            }
        }
        
        return candidates;
    }
    
    std::optional<std::string> get_next_eviction() override {
        std::lock_guard<std::mutex> lock(mutex_);
        
        if (frequency_map_.empty()) {
            return std::nullopt;
        }
        
        // Return key with lowest frequency
        return frequency_map_.begin()->second;
    }
    
    void clear() override {
        std::lock_guard<std::mutex> lock(mutex_);
        key_map_.clear();
        frequency_map_.clear();
    }
    
    size_t memory_overhead() const override {
        std::lock_guard<std::mutex> lock(mutex_);
        return key_map_.size() * (sizeof(KeyInfo) + 32) +
               frequency_map_.size() * 40;
    }
    
    EvictionStrategy get_strategy() const override {
        return EvictionStrategy::LFU;
    }
};

} // namespace distcache::eviction