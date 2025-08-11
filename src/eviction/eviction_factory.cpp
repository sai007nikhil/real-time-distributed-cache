#include "eviction/eviction_policy.h"

namespace distcache::eviction {

// Forward declarations
class LRUPolicy;
class LFUPolicy;
class HybridPolicy;

// Factory implementation
std::unique_ptr<EvictionPolicy> create_eviction_policy(
    EvictionStrategy strategy,
    size_t max_memory_bytes) {
    
    // For now, return nullptr until policies are fully integrated
    // In production, this would create the appropriate policy instances
    switch (strategy) {
        case EvictionStrategy::LRU:
        case EvictionStrategy::LFU:
        case EvictionStrategy::HYBRID:
        case EvictionStrategy::NONE:
        default:
            return nullptr;
    }
}

} // namespace distcache::eviction