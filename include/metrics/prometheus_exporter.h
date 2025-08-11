#pragma once

#include <string>
#include <memory>
#include <atomic>
#include <functional>

namespace distcache::metrics {

struct MetricsConfig {
    bool enabled = true;
    std::string bind_address = "0.0.0.0";
    uint16_t port = 9090;
    std::string path = "/metrics";
    std::string node_id = "node1";
    std::string cluster_id = "distcache";
};

class MetricsCollector {
public:
    // Counter metrics - only increase
    virtual void increment_commands_total(const std::string& command) = 0;
    virtual void increment_connections_total() = 0;
    virtual void increment_evictions_total(const std::string& reason) = 0;
    virtual void increment_errors_total(const std::string& error_type) = 0;
    
    // Gauge metrics - can increase or decrease  
    virtual void set_memory_usage_bytes(size_t bytes) = 0;
    virtual void set_keys_total(size_t count) = 0;
    virtual void set_connected_clients(size_t count) = 0;
    virtual void set_cpu_usage_percent(double percent) = 0;
    virtual void set_replication_lag_seconds(double seconds) = 0;
    
    // Histogram metrics - track distributions
    virtual void observe_command_duration_seconds(const std::string& command, double seconds) = 0;
    virtual void observe_key_size_bytes(size_t bytes) = 0;
    virtual void observe_value_size_bytes(size_t bytes) = 0;
    
    virtual ~MetricsCollector() = default;
};

class PrometheusExporter {
public:
    explicit PrometheusExporter(const MetricsConfig& config);
    ~PrometheusExporter();
    
    // Start the metrics HTTP server
    bool start();
    void stop();
    bool is_running() const;
    
    // Get the metrics collector interface
    std::shared_ptr<MetricsCollector> get_collector();
    
    // Register custom metrics
    void register_gauge(const std::string& name, const std::string& help,
                       std::function<double()> getter);
    void register_counter(const std::string& name, const std::string& help,
                         std::function<uint64_t()> getter);
    
    // Get metrics in Prometheus text format
    std::string get_metrics_text() const;
    
private:
    class Impl;
    std::unique_ptr<Impl> impl_;
};

// Mock implementation for development
class MockMetricsCollector : public MetricsCollector {
private:
    std::atomic<uint64_t> commands_total_{0};
    std::atomic<uint64_t> connections_total_{0};
    std::atomic<uint64_t> evictions_total_{0};
    std::atomic<uint64_t> errors_total_{0};
    std::atomic<size_t> memory_usage_bytes_{0};
    std::atomic<size_t> keys_total_{0};
    std::atomic<size_t> connected_clients_{0};
    
public:
    void increment_commands_total(const std::string& command) override {
        commands_total_++;
    }
    
    void increment_connections_total() override {
        connections_total_++;
    }
    
    void increment_evictions_total(const std::string& reason) override {
        evictions_total_++;
    }
    
    void increment_errors_total(const std::string& error_type) override {
        errors_total_++;
    }
    
    void set_memory_usage_bytes(size_t bytes) override {
        memory_usage_bytes_ = bytes;
    }
    
    void set_keys_total(size_t count) override {
        keys_total_ = count;
    }
    
    void set_connected_clients(size_t count) override {
        connected_clients_ = count;
    }
    
    void set_cpu_usage_percent(double percent) override {
        // Mock implementation
    }
    
    void set_replication_lag_seconds(double seconds) override {
        // Mock implementation
    }
    
    void observe_command_duration_seconds(const std::string& command, double seconds) override {
        // Mock implementation
    }
    
    void observe_key_size_bytes(size_t bytes) override {
        // Mock implementation
    }
    
    void observe_value_size_bytes(size_t bytes) override {
        // Mock implementation
    }
    
    // Getters for metrics
    uint64_t get_commands_total() const { return commands_total_; }
    uint64_t get_connections_total() const { return connections_total_; }
    uint64_t get_evictions_total() const { return evictions_total_; }
    uint64_t get_errors_total() const { return errors_total_; }
    size_t get_memory_usage_bytes() const { return memory_usage_bytes_; }
    size_t get_keys_total() const { return keys_total_; }
    size_t get_connected_clients() const { return connected_clients_; }
};

} // namespace distcache::metrics