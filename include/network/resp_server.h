#pragma once

#include <memory>
#include <thread>
#include <atomic>
#include <vector>
#include <functional>
#include "store/kv_store.h"

namespace distcache::network {

class RespServer {
public:
    struct Config {
        std::string host;
        uint16_t port;
        size_t worker_threads;
        size_t max_connections;
        size_t buffer_size;
        
        Config() : host("0.0.0.0"), port(6379), worker_threads(4), 
                   max_connections(1024), buffer_size(16384) {}
    };
    
    explicit RespServer(std::shared_ptr<store::KVStore> store, const Config& config = Config());
    ~RespServer();
    
    // Start the server (non-blocking)
    bool start();
    
    // Stop the server
    void stop();
    
    // Check if server is running
    bool is_running() const { return running_; }
    
    // Get server stats
    struct Stats {
        uint64_t total_connections = 0;
        uint64_t active_connections = 0;
        uint64_t commands_processed = 0;
        uint64_t bytes_received = 0;
        uint64_t bytes_sent = 0;
    };
    Stats get_stats() const;
    
private:
    class ClientConnection;
    
    Config config_;
    std::shared_ptr<store::KVStore> store_;
    std::atomic<bool> running_{false};
    std::atomic<bool> stop_requested_{false};
    
    int server_fd_ = -1;
    std::thread accept_thread_;
    std::vector<std::unique_ptr<ClientConnection>> connections_;
    
    mutable std::atomic<uint64_t> total_connections_{0};
    mutable std::atomic<uint64_t> active_connections_{0};
    mutable std::atomic<uint64_t> commands_processed_{0};
    mutable std::atomic<uint64_t> bytes_received_{0};
    mutable std::atomic<uint64_t> bytes_sent_{0};
    
    void accept_loop();
    void handle_client(int client_fd);
    std::string process_command(const std::string& cmd_name, 
                               const std::vector<std::string>& args);
};

} // namespace distcache::network