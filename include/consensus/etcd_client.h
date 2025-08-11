#pragma once

#include <string>
#include <vector>
#include <functional>
#include <memory>
#include <optional>
#include <chrono>

namespace distcache::consensus {

struct EtcdConfig {
    std::vector<std::string> endpoints = {"http://127.0.0.1:2379"};
    std::chrono::seconds timeout = std::chrono::seconds(5);
    std::string username;
    std::string password;
};

struct NodeInfo {
    std::string node_id;
    std::string address;
    uint16_t port;
    bool is_primary;
    std::vector<std::string> shards;  // List of shard IDs this node handles
};

struct ClusterConfig {
    std::string cluster_id;
    int replication_factor = 3;
    int shard_count = 128;
    std::vector<NodeInfo> nodes;
};

class EtcdClient {
public:
    using WatchCallback = std::function<void(const std::string& key, const std::string& value)>;
    
    explicit EtcdClient(const EtcdConfig& config);
    ~EtcdClient();
    
    // Key-Value operations
    bool put(const std::string& key, const std::string& value);
    std::optional<std::string> get(const std::string& key);
    bool del(const std::string& key);
    
    // Lease operations for distributed locking and leader election
    std::string create_lease(std::chrono::seconds ttl);
    bool keep_alive(const std::string& lease_id);
    bool revoke_lease(const std::string& lease_id);
    
    // Leader election
    bool elect_leader(const std::string& election_name, const std::string& node_id);
    std::optional<std::string> get_leader(const std::string& election_name);
    bool resign_leader(const std::string& election_name);
    
    // Watch operations
    void watch(const std::string& key_prefix, WatchCallback callback);
    void unwatch(const std::string& key_prefix);
    
    // Cluster management
    bool register_node(const NodeInfo& node);
    bool unregister_node(const std::string& node_id);
    std::vector<NodeInfo> get_nodes();
    bool update_cluster_config(const ClusterConfig& config);
    std::optional<ClusterConfig> get_cluster_config();
    
    // Service discovery
    bool register_service(const std::string& service_name, const std::string& endpoint);
    std::vector<std::string> discover_service(const std::string& service_name);
    
private:
    class Impl;
    std::unique_ptr<Impl> impl_;
};

// Mock implementation for now (will be replaced with actual etcd client)
class MockEtcdClient {
public:
    explicit MockEtcdClient(const EtcdConfig& config);
    
    bool put(const std::string& key, const std::string& value);
    std::optional<std::string> get(const std::string& key);
    bool del(const std::string& key);
    
    bool elect_leader(const std::string& election_name, const std::string& node_id);
    std::optional<std::string> get_leader(const std::string& election_name);
    
    bool register_node(const NodeInfo& node);
    std::vector<NodeInfo> get_nodes();
    
private:
    std::unordered_map<std::string, std::string> store_;
    std::unordered_map<std::string, std::string> leaders_;
    std::vector<NodeInfo> nodes_;
    mutable std::mutex mutex_;
};

} // namespace distcache::consensus