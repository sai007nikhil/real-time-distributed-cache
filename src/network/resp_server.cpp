#include "network/resp_server.h"
#include "network/resp_parser.h"
#include <sys/socket.h>
#include <netinet/in.h>
#include <arpa/inet.h>
#include <unistd.h>
#include <fcntl.h>
#include <cstring>
#include <iostream>
#include <sstream>
#include <algorithm>

namespace distcache::network {

class RespServer::ClientConnection {
public:
    ClientConnection(int fd, RespServer* server) 
        : fd_(fd), server_(server) {
        buffer_.resize(server->config_.buffer_size);
    }
    
    ~ClientConnection() {
        if (fd_ >= 0) {
            close(fd_);
        }
    }
    
    void process() {
        ssize_t bytes = recv(fd_, buffer_.data() + buffer_pos_, 
                           buffer_.size() - buffer_pos_, 0);
        
        if (bytes <= 0) {
            // Connection closed or error
            close(fd_);
            fd_ = -1;
            return;
        }
        
        server_->bytes_received_ += bytes;
        buffer_pos_ += bytes;
        
        // Try to parse commands
        size_t processed = 0;
        while (processed < buffer_pos_) {
            auto result = RespParser::parse(buffer_.data() + processed, 
                                           buffer_pos_ - processed);
            if (!result) {
                break;  // Need more data
            }
            
            auto cmd = CommandParser::parse_command(result->first);
            if (cmd) {
                std::string response = server_->process_command(cmd->name, cmd->args);
                send(fd_, response.data(), response.size(), 0);
                server_->bytes_sent_ += response.size();
                server_->commands_processed_++;
            } else {
                std::string error = RespParser::error_response("Invalid command format");
                send(fd_, error.data(), error.size(), 0);
                server_->bytes_sent_ += error.size();
            }
            
            processed += result->second;
        }
        
        // Move remaining data to beginning of buffer
        if (processed > 0 && processed < buffer_pos_) {
            memmove(buffer_.data(), buffer_.data() + processed, 
                   buffer_pos_ - processed);
            buffer_pos_ -= processed;
        } else if (processed == buffer_pos_) {
            buffer_pos_ = 0;
        }
    }
    
    bool is_valid() const { return fd_ >= 0; }
    int fd() const { return fd_; }
    
private:
    int fd_;
    RespServer* server_;
    std::vector<char> buffer_;
    size_t buffer_pos_ = 0;
};

RespServer::RespServer(std::shared_ptr<store::KVStore> store, const Config& config)
    : config_(config), store_(store) {}

RespServer::~RespServer() {
    stop();
}

bool RespServer::start() {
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
    if (setsockopt(server_fd_, SOL_SOCKET, SO_REUSEADDR, &opt, sizeof(opt)) < 0) {
        close(server_fd_);
        return false;
    }
    
    // Bind
    struct sockaddr_in addr;
    memset(&addr, 0, sizeof(addr));
    addr.sin_family = AF_INET;
    addr.sin_port = htons(config_.port);
    inet_pton(AF_INET, config_.host.c_str(), &addr.sin_addr);
    
    if (bind(server_fd_, (struct sockaddr*)&addr, sizeof(addr)) < 0) {
        close(server_fd_);
        return false;
    }
    
    // Listen
    if (listen(server_fd_, config_.max_connections) < 0) {
        close(server_fd_);
        return false;
    }
    
    running_ = true;
    stop_requested_ = false;
    
    // Start accept thread
    accept_thread_ = std::thread(&RespServer::accept_loop, this);
    
    return true;
}

void RespServer::stop() {
    if (!running_) {
        return;
    }
    
    stop_requested_ = true;
    
    // Close server socket to interrupt accept()
    if (server_fd_ >= 0) {
        shutdown(server_fd_, SHUT_RDWR);
        close(server_fd_);
        server_fd_ = -1;
    }
    
    // Wait for accept thread
    if (accept_thread_.joinable()) {
        accept_thread_.join();
    }
    
    // Close all connections
    connections_.clear();
    
    running_ = false;
}

void RespServer::accept_loop() {
    while (!stop_requested_) {
        struct sockaddr_in client_addr;
        socklen_t client_len = sizeof(client_addr);
        
        int client_fd = accept(server_fd_, (struct sockaddr*)&client_addr, &client_len);
        if (client_fd < 0) {
            if (!stop_requested_) {
                // Real error
                std::cerr << "Accept error: " << strerror(errno) << std::endl;
            }
            continue;
        }
        
        // Set non-blocking
        int flags = fcntl(client_fd, F_GETFL, 0);
        fcntl(client_fd, F_SETFL, flags | O_NONBLOCK);
        
        total_connections_++;
        active_connections_++;
        
        // Handle client in a separate thread for now
        // In production, we'd use an event loop (epoll/kqueue)
        std::thread([this, client_fd]() {
            handle_client(client_fd);
            active_connections_--;
        }).detach();
    }
}

void RespServer::handle_client(int client_fd) {
    ClientConnection conn(client_fd, this);
    
    while (!stop_requested_ && conn.is_valid()) {
        fd_set read_fds;
        FD_ZERO(&read_fds);
        FD_SET(client_fd, &read_fds);
        
        struct timeval tv;
        tv.tv_sec = 1;
        tv.tv_usec = 0;
        
        int result = select(client_fd + 1, &read_fds, nullptr, nullptr, &tv);
        if (result > 0 && FD_ISSET(client_fd, &read_fds)) {
            conn.process();
        }
    }
}

std::string RespServer::process_command(const std::string& cmd_name, 
                                       const std::vector<std::string>& args) {
    // Basic Redis command implementation
    if (cmd_name == "PING") {
        if (args.empty()) {
            return RespParser::simple_string_response("PONG");
        } else {
            return RespParser::bulk_string_response(args[0]);
        }
    }
    else if (cmd_name == "SET") {
        if (args.size() < 2) {
            return RespParser::error_response("wrong number of arguments for 'set' command");
        }
        
        store::SetOptions opts;
        
        // Parse additional options
        for (size_t i = 2; i < args.size(); ++i) {
            std::string opt = args[i];
            std::transform(opt.begin(), opt.end(), opt.begin(), ::toupper);
            
            if (opt == "NX") {
                opts.mode = store::SetMode::NX;
            } else if (opt == "XX") {
                opts.mode = store::SetMode::XX;
            } else if (opt == "EX" && i + 1 < args.size()) {
                int seconds = std::stoi(args[++i]);
                opts.ttl = std::chrono::seconds(seconds);
            } else if (opt == "PX" && i + 1 < args.size()) {
                int millis = std::stoi(args[++i]);
                opts.ttl = std::chrono::milliseconds(millis);
            }
        }
        
        bool success = store_->set(args[0], args[1], opts);
        if (success) {
            return RespParser::ok_response();
        } else {
            return RespParser::null_bulk_string();
        }
    }
    else if (cmd_name == "GET") {
        if (args.size() != 1) {
            return RespParser::error_response("wrong number of arguments for 'get' command");
        }
        
        auto value = store_->get(args[0]);
        if (value) {
            return RespParser::bulk_string_response(*value);
        } else {
            return RespParser::null_bulk_string();
        }
    }
    else if (cmd_name == "DEL") {
        if (args.empty()) {
            return RespParser::error_response("wrong number of arguments for 'del' command");
        }
        
        int deleted = 0;
        for (const auto& key : args) {
            if (store_->del(key)) {
                deleted++;
            }
        }
        return RespParser::integer_response(deleted);
    }
    else if (cmd_name == "EXISTS") {
        if (args.empty()) {
            return RespParser::error_response("wrong number of arguments for 'exists' command");
        }
        
        int exists = 0;
        for (const auto& key : args) {
            if (store_->exists(key)) {
                exists++;
            }
        }
        return RespParser::integer_response(exists);
    }
    else if (cmd_name == "EXPIRE") {
        if (args.size() != 2) {
            return RespParser::error_response("wrong number of arguments for 'expire' command");
        }
        
        int seconds = std::stoi(args[1]);
        bool success = store_->expire(args[0], std::chrono::seconds(seconds));
        return RespParser::integer_response(success ? 1 : 0);
    }
    else if (cmd_name == "TTL") {
        if (args.size() != 1) {
            return RespParser::error_response("wrong number of arguments for 'ttl' command");
        }
        
        auto ttl = store_->ttl(args[0]);
        if (!ttl) {
            return RespParser::integer_response(-2);  // Key doesn't exist
        } else {
            return RespParser::integer_response(ttl->count());
        }
    }
    else if (cmd_name == "PERSIST") {
        if (args.size() != 1) {
            return RespParser::error_response("wrong number of arguments for 'persist' command");
        }
        
        bool success = store_->persist(args[0]);
        return RespParser::integer_response(success ? 1 : 0);
    }
    else if (cmd_name == "MGET") {
        if (args.empty()) {
            return RespParser::error_response("wrong number of arguments for 'mget' command");
        }
        
        auto values = store_->mget(args);
        std::vector<RespValue> resp_values;
        for (const auto& value : values) {
            if (value) {
                resp_values.push_back(RespBulkString{*value});
            } else {
                resp_values.push_back(RespBulkString{std::nullopt});
            }
        }
        return RespParser::serialize(RespArray{resp_values});
    }
    else if (cmd_name == "MSET") {
        if (args.size() < 2 || args.size() % 2 != 0) {
            return RespParser::error_response("wrong number of arguments for 'mset' command");
        }
        
        std::vector<std::pair<std::string, std::string>> kvs;
        for (size_t i = 0; i < args.size(); i += 2) {
            kvs.emplace_back(args[i], args[i + 1]);
        }
        store_->mset(kvs);
        return RespParser::ok_response();
    }
    else if (cmd_name == "KEYS") {
        std::string pattern = args.empty() ? "*" : args[0];
        auto keys = store_->keys(pattern);
        
        std::vector<RespValue> resp_values;
        for (const auto& key : keys) {
            resp_values.push_back(RespBulkString{key});
        }
        return RespParser::serialize(RespArray{resp_values});
    }
    else if (cmd_name == "FLUSHDB" || cmd_name == "FLUSHALL") {
        store_->clear();
        return RespParser::ok_response();
    }
    else if (cmd_name == "DBSIZE") {
        return RespParser::integer_response(store_->size());
    }
    else if (cmd_name == "INFO") {
        std::stringstream info;
        info << "# Server\n";
        info << "distcache_version:1.0.0\n";
        info << "tcp_port:" << config_.port << "\n";
        info << "\n# Stats\n";
        info << "total_connections_received:" << total_connections_ << "\n";
        info << "connected_clients:" << active_connections_ << "\n";
        info << "total_commands_processed:" << commands_processed_ << "\n";
        info << "\n# Keyspace\n";
        info << "db0:keys=" << store_->size() << "\n";
        
        return RespParser::bulk_string_response(info.str());
    }
    else if (cmd_name == "QUIT") {
        return RespParser::ok_response();
    }
    else {
        return RespParser::error_response("unknown command '" + cmd_name + "'");
    }
}

RespServer::Stats RespServer::get_stats() const {
    Stats stats;
    stats.total_connections = total_connections_;
    stats.active_connections = active_connections_;
    stats.commands_processed = commands_processed_;
    stats.bytes_received = bytes_received_;
    stats.bytes_sent = bytes_sent_;
    return stats;
}

} // namespace distcache::network