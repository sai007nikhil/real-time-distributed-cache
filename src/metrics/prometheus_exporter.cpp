#include "metrics/prometheus_exporter.h"
#include <thread>
#include <sstream>
#include <iomanip>
#include <chrono>
#include <unordered_map>
#include <mutex>

// Simple HTTP server for metrics endpoint
#include <sys/socket.h>
#include <netinet/in.h>
#include <arpa/inet.h>
#include <unistd.h>

namespace distcache::metrics {

class PrometheusExporter::Impl {
public:
    MetricsConfig config_;
    std::shared_ptr<MockMetricsCollector> collector_;
    std::atomic<bool> running_{false};
    std::thread server_thread_;
    int server_fd_ = -1;
    
    // Custom metrics
    struct CustomMetric {
        std::string name;
        std::string help;
        std::string type;
        std::function<double()> getter;
    };
    std::vector<CustomMetric> custom_metrics_;
    mutable std::mutex metrics_mutex_;
    
    explicit Impl(const MetricsConfig& config) 
        : config_(config), collector_(std::make_shared<MockMetricsCollector>()) {}
    
    ~Impl() {
        stop();
    }
    
    bool start() {
        if (running_) {
            return false;
        }
        
        // Create socket
        server_fd_ = socket(AF_INET, SOCK_STREAM, 0);
        if (server_fd_ < 0) {
            return false;
        }
        
        // Allow socket reuse
        int opt = 1;
        setsockopt(server_fd_, SOL_SOCKET, SO_REUSEADDR, &opt, sizeof(opt));
        
        // Bind
        struct sockaddr_in addr;
        memset(&addr, 0, sizeof(addr));
        addr.sin_family = AF_INET;
        addr.sin_port = htons(config_.port);
        inet_pton(AF_INET, config_.bind_address.c_str(), &addr.sin_addr);
        
        if (bind(server_fd_, (struct sockaddr*)&addr, sizeof(addr)) < 0) {
            close(server_fd_);
            return false;
        }
        
        // Listen
        if (listen(server_fd_, 10) < 0) {
            close(server_fd_);
            return false;
        }
        
        running_ = true;
        server_thread_ = std::thread(&Impl::server_loop, this);
        
        return true;
    }
    
    void stop() {
        if (!running_) {
            return;
        }
        
        running_ = false;
        
        if (server_fd_ >= 0) {
            shutdown(server_fd_, SHUT_RDWR);
            close(server_fd_);
            server_fd_ = -1;
        }
        
        if (server_thread_.joinable()) {
            server_thread_.join();
        }
    }
    
    void server_loop() {
        while (running_) {
            struct sockaddr_in client_addr;
            socklen_t client_len = sizeof(client_addr);
            
            int client_fd = accept(server_fd_, (struct sockaddr*)&client_addr, &client_len);
            if (client_fd < 0) {
                continue;
            }
            
            // Read request (simplified - just check for GET /metrics)
            char buffer[1024];
            recv(client_fd, buffer, sizeof(buffer), 0);
            
            if (strstr(buffer, "GET /metrics") || strstr(buffer, "GET / ")) {
                // Send metrics response
                std::string metrics = generate_metrics();
                std::string response = "HTTP/1.1 200 OK\r\n";
                response += "Content-Type: text/plain; version=0.0.4\r\n";
                response += "Content-Length: " + std::to_string(metrics.size()) + "\r\n";
                response += "\r\n";
                response += metrics;
                
                send(client_fd, response.c_str(), response.size(), 0);
            } else {
                // Send 404
                std::string response = "HTTP/1.1 404 Not Found\r\n\r\n";
                send(client_fd, response.c_str(), response.size(), 0);
            }
            
            close(client_fd);
        }
    }
    
    std::string generate_metrics() const {
        std::stringstream ss;
        
        // Add labels
        std::string labels = "node_id=\"" + config_.node_id + "\",cluster_id=\"" + config_.cluster_id + "\"";
        
        // Commands total
        ss << "# HELP distcache_commands_total Total number of commands processed\n";
        ss << "# TYPE distcache_commands_total counter\n";
        ss << "distcache_commands_total{" << labels << "} " << collector_->get_commands_total() << "\n\n";
        
        // Connections total
        ss << "# HELP distcache_connections_total Total number of client connections\n";
        ss << "# TYPE distcache_connections_total counter\n";
        ss << "distcache_connections_total{" << labels << "} " << collector_->get_connections_total() << "\n\n";
        
        // Evictions total
        ss << "# HELP distcache_evictions_total Total number of evicted keys\n";
        ss << "# TYPE distcache_evictions_total counter\n";
        ss << "distcache_evictions_total{" << labels << "} " << collector_->get_evictions_total() << "\n\n";
        
        // Errors total
        ss << "# HELP distcache_errors_total Total number of errors\n";
        ss << "# TYPE distcache_errors_total counter\n";
        ss << "distcache_errors_total{" << labels << "} " << collector_->get_errors_total() << "\n\n";
        
        // Memory usage
        ss << "# HELP distcache_memory_usage_bytes Current memory usage in bytes\n";
        ss << "# TYPE distcache_memory_usage_bytes gauge\n";
        ss << "distcache_memory_usage_bytes{" << labels << "} " << collector_->get_memory_usage_bytes() << "\n\n";
        
        // Keys total
        ss << "# HELP distcache_keys_total Current number of keys\n";
        ss << "# TYPE distcache_keys_total gauge\n";
        ss << "distcache_keys_total{" << labels << "} " << collector_->get_keys_total() << "\n\n";
        
        // Connected clients
        ss << "# HELP distcache_connected_clients Current number of connected clients\n";
        ss << "# TYPE distcache_connected_clients gauge\n";
        ss << "distcache_connected_clients{" << labels << "} " << collector_->get_connected_clients() << "\n\n";
        
        // Uptime
        static auto start_time = std::chrono::steady_clock::now();
        auto uptime = std::chrono::steady_clock::now() - start_time;
        double uptime_seconds = std::chrono::duration<double>(uptime).count();
        
        ss << "# HELP distcache_uptime_seconds Uptime in seconds\n";
        ss << "# TYPE distcache_uptime_seconds gauge\n";
        ss << "distcache_uptime_seconds{" << labels << "} " << std::fixed << std::setprecision(2) << uptime_seconds << "\n\n";
        
        // Custom metrics
        {
            std::lock_guard<std::mutex> lock(metrics_mutex_);
            for (const auto& metric : custom_metrics_) {
                ss << "# HELP " << metric.name << " " << metric.help << "\n";
                ss << "# TYPE " << metric.name << " " << metric.type << "\n";
                ss << metric.name << "{" << labels << "} " << metric.getter() << "\n\n";
            }
        }
        
        return ss.str();
    }
};

PrometheusExporter::PrometheusExporter(const MetricsConfig& config)
    : impl_(std::make_unique<Impl>(config)) {}

PrometheusExporter::~PrometheusExporter() = default;

bool PrometheusExporter::start() {
    return impl_->start();
}

void PrometheusExporter::stop() {
    impl_->stop();
}

bool PrometheusExporter::is_running() const {
    return impl_->running_;
}

std::shared_ptr<MetricsCollector> PrometheusExporter::get_collector() {
    return impl_->collector_;
}

void PrometheusExporter::register_gauge(const std::string& name, const std::string& help,
                                       std::function<double()> getter) {
    std::lock_guard<std::mutex> lock(impl_->metrics_mutex_);
    impl_->custom_metrics_.push_back({name, help, "gauge", getter});
}

void PrometheusExporter::register_counter(const std::string& name, const std::string& help,
                                         std::function<uint64_t()> getter) {
    std::lock_guard<std::mutex> lock(impl_->metrics_mutex_);
    impl_->custom_metrics_.push_back({name, help, "counter", 
        [getter]() { return static_cast<double>(getter()); }});
}

std::string PrometheusExporter::get_metrics_text() const {
    return impl_->generate_metrics();
}

} // namespace distcache::metrics