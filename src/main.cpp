#include <iostream>
#include <csignal>
#include <thread>
#include <atomic>
#include <chrono>
#include <memory>
#include "store/kv_store.h"
#include "network/resp_server.h"

#ifdef HAS_SPDLOG
#include <spdlog/spdlog.h>
#include <spdlog/sinks/stdout_color_sinks.h>
#endif

std::atomic<bool> g_running{true};

void signal_handler(int signal) {
#ifdef HAS_SPDLOG
    spdlog::info("Received signal {}, shutting down...", signal);
#else
    std::cout << "Received signal " << signal << ", shutting down..." << std::endl;
#endif
    g_running = false;
}

int main(int argc, char* argv[]) {
#ifdef HAS_SPDLOG
    // Setup logging
    auto console = spdlog::stdout_color_mt("distcache");
    spdlog::set_default_logger(console);
    spdlog::set_level(spdlog::level::info);
    spdlog::set_pattern("[%Y-%m-%d %H:%M:%S.%e] [%^%l%$] [%t] %v");
    spdlog::info("Starting DistCache v1.0.0");
#else
    std::cout << "Starting DistCache v1.0.0" << std::endl;
#endif
    
    // Setup signal handlers
    std::signal(SIGINT, signal_handler);
    std::signal(SIGTERM, signal_handler);
    
    // Initialize components
    auto store = std::shared_ptr<distcache::store::KVStore>(distcache::store::create_memory_store());
    
    // Create and start RESP server
    distcache::network::RespServer::Config server_config;
    server_config.port = 6379;  // TODO: make configurable via command line
    
    auto resp_server = std::make_unique<distcache::network::RespServer>(store, server_config);
    
    if (!resp_server->start()) {
#ifdef HAS_SPDLOG
        spdlog::error("Failed to start RESP server on port {}", server_config.port);
#else
        std::cerr << "Failed to start RESP server on port " << server_config.port << std::endl;
#endif
        return 1;
    }
    
#ifdef HAS_SPDLOG
    spdlog::info("RESP server listening on {}:{}", server_config.host, server_config.port);
#else
    std::cout << "RESP server listening on " << server_config.host << ":" << server_config.port << std::endl;
#endif
    
    // TODO: Initialize remaining components
    // - gRPC server
    // - etcd client  
    // - Metrics server
    
#ifdef HAS_SPDLOG
    spdlog::info("DistCache started successfully");
#else
    std::cout << "DistCache started successfully" << std::endl;
#endif
    
    // Main loop
    while (g_running) {
        std::this_thread::sleep_for(std::chrono::seconds(1));
    }
    
#ifdef HAS_SPDLOG
    spdlog::info("DistCache shutdown complete");
#else
    std::cout << "DistCache shutdown complete" << std::endl;
#endif
    return 0;
}