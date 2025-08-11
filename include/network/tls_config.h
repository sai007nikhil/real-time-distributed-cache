#pragma once

#include <string>
#include <memory>
#include <optional>

namespace distcache::network {

enum class TLSVersion {
    TLS_1_2,
    TLS_1_3,
    TLS_AUTO  // Use highest available
};

struct TLSConfig {
    bool enabled = false;
    
    // Server certificates
    std::string cert_file;        // Server certificate file
    std::string key_file;         // Server private key file
    std::string ca_file;          // CA certificate for client verification
    
    // Client certificates (for mutual TLS)
    bool require_client_cert = false;
    std::string client_ca_file;   // CA to verify client certificates
    
    // Protocol settings
    TLSVersion min_version = TLSVersion::TLS_1_2;
    TLSVersion max_version = TLSVersion::TLS_AUTO;
    std::string cipher_list = "HIGH:!aNULL:!MD5";  // OpenSSL cipher string
    
    // Session resumption
    bool session_cache = true;
    size_t session_cache_size = 1024;
    int session_timeout = 300;  // seconds
    
    // OCSP stapling
    bool ocsp_stapling = false;
    
    // SNI (Server Name Indication)
    bool sni_enabled = true;
    std::string sni_hostname;
};

class TLSContext {
public:
    explicit TLSContext(const TLSConfig& config);
    ~TLSContext();
    
    // Server operations
    bool initialize_server();
    bool accept_connection(int fd);
    
    // Client operations
    bool initialize_client();
    bool connect(int fd, const std::string& hostname);
    
    // Common operations
    ssize_t read(void* buffer, size_t size);
    ssize_t write(const void* buffer, size_t size);
    
    // Certificate verification
    bool verify_peer_certificate();
    std::string get_peer_certificate_subject();
    std::string get_peer_certificate_issuer();
    
    // Session management
    void* get_session();
    bool set_session(void* session);
    
    // Status
    bool is_connected() const;
    std::string get_cipher() const;
    std::string get_protocol_version() const;
    
private:
    class Impl;
    std::unique_ptr<Impl> impl_;
};

// TLS utilities
bool generate_self_signed_certificate(
    const std::string& cert_file,
    const std::string& key_file,
    int days = 365);

bool verify_certificate_chain(
    const std::string& cert_file,
    const std::string& ca_file);

std::string get_certificate_fingerprint(const std::string& cert_file);

} // namespace distcache::network