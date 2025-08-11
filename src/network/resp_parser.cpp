#include "network/resp_parser.h"
#include <sstream>
#include <algorithm>
#include <cctype>

namespace distcache::network {

static const char* find_crlf(const char* buffer, size_t length) {
    for (size_t i = 0; i < length - 1; ++i) {
        if (buffer[i] == '\r' && buffer[i + 1] == '\n') {
            return buffer + i;
        }
    }
    return nullptr;
}

std::optional<std::pair<RespValue, size_t>> RespParser::parse(
        const char* buffer, size_t length) {
    if (length < 3) {  // Minimum: type + \r\n
        return std::nullopt;
    }
    
    switch (buffer[0]) {
        case '+':
            return parse_simple_string(buffer, length);
        case '-':
            return parse_error(buffer, length);
        case ':':
            return parse_integer(buffer, length);
        case '$':
            return parse_bulk_string(buffer, length);
        case '*':
            return parse_array(buffer, length);
        default:
            return std::nullopt;
    }
}

std::optional<std::pair<RespValue, size_t>> RespParser::parse_simple_string(
        const char* buffer, size_t length) {
    const char* crlf = find_crlf(buffer + 1, length - 1);
    if (!crlf) {
        return std::nullopt;
    }
    
    std::string value(buffer + 1, crlf);
    size_t consumed = (crlf - buffer) + 2;
    return std::make_pair(RespSimpleString{value}, consumed);
}

std::optional<std::pair<RespValue, size_t>> RespParser::parse_error(
        const char* buffer, size_t length) {
    const char* crlf = find_crlf(buffer + 1, length - 1);
    if (!crlf) {
        return std::nullopt;
    }
    
    std::string message(buffer + 1, crlf);
    size_t consumed = (crlf - buffer) + 2;
    return std::make_pair(RespError{message}, consumed);
}

std::optional<std::pair<RespValue, size_t>> RespParser::parse_integer(
        const char* buffer, size_t length) {
    const char* crlf = find_crlf(buffer + 1, length - 1);
    if (!crlf) {
        return std::nullopt;
    }
    
    std::string num_str(buffer + 1, crlf);
    int64_t value = std::stoll(num_str);
    size_t consumed = (crlf - buffer) + 2;
    return std::make_pair(RespInteger{value}, consumed);
}

std::optional<std::pair<RespValue, size_t>> RespParser::parse_bulk_string(
        const char* buffer, size_t length) {
    const char* crlf = find_crlf(buffer + 1, length - 1);
    if (!crlf) {
        return std::nullopt;
    }
    
    std::string len_str(buffer + 1, crlf);
    int64_t str_len = std::stoll(len_str);
    size_t header_size = (crlf - buffer) + 2;
    
    if (str_len == -1) {
        // Null bulk string
        return std::make_pair(RespBulkString{std::nullopt}, header_size);
    }
    
    size_t total_size = header_size + str_len + 2;  // +2 for trailing \r\n
    if (length < total_size) {
        return std::nullopt;
    }
    
    std::string value(buffer + header_size, str_len);
    return std::make_pair(RespBulkString{value}, total_size);
}

std::optional<std::pair<RespValue, size_t>> RespParser::parse_array(
        const char* buffer, size_t length) {
    const char* crlf = find_crlf(buffer + 1, length - 1);
    if (!crlf) {
        return std::nullopt;
    }
    
    std::string len_str(buffer + 1, crlf);
    int64_t array_len = std::stoll(len_str);
    size_t consumed = (crlf - buffer) + 2;
    
    if (array_len == -1) {
        // Null array
        return std::make_pair(RespArray{std::nullopt}, consumed);
    }
    
    std::vector<RespValue> values;
    values.reserve(array_len);
    
    for (int64_t i = 0; i < array_len; ++i) {
        if (consumed >= length) {
            return std::nullopt;
        }
        
        auto result = parse(buffer + consumed, length - consumed);
        if (!result) {
            return std::nullopt;
        }
        
        values.push_back(std::move(result->first));
        consumed += result->second;
    }
    
    return std::make_pair(RespArray{values}, consumed);
}

std::string RespParser::serialize(const RespValue& value) {
    return std::visit([](const auto& v) -> std::string {
        using T = std::decay_t<decltype(v)>;
        
        if constexpr (std::is_same_v<T, RespSimpleString>) {
            return "+" + v.value + "\r\n";
        } else if constexpr (std::is_same_v<T, RespError>) {
            return "-" + v.message + "\r\n";
        } else if constexpr (std::is_same_v<T, RespInteger>) {
            return ":" + std::to_string(v.value) + "\r\n";
        } else if constexpr (std::is_same_v<T, RespBulkString>) {
            if (!v.value) {
                return "$-1\r\n";
            }
            return "$" + std::to_string(v.value->size()) + "\r\n" + 
                   *v.value + "\r\n";
        } else if constexpr (std::is_same_v<T, RespArray>) {
            if (!v.values) {
                return "*-1\r\n";
            }
            std::string result = "*" + std::to_string(v.values->size()) + "\r\n";
            for (const auto& elem : *v.values) {
                result += serialize(elem);
            }
            return result;
        }
    }, value);
}

std::string RespParser::ok_response() {
    return "+OK\r\n";
}

std::string RespParser::error_response(const std::string& message) {
    return "-ERR " + message + "\r\n";
}

std::string RespParser::null_bulk_string() {
    return "$-1\r\n";
}

std::string RespParser::null_array() {
    return "*-1\r\n";
}

std::string RespParser::integer_response(int64_t value) {
    return ":" + std::to_string(value) + "\r\n";
}

std::string RespParser::bulk_string_response(const std::string& value) {
    return "$" + std::to_string(value.size()) + "\r\n" + value + "\r\n";
}

std::string RespParser::simple_string_response(const std::string& value) {
    return "+" + value + "\r\n";
}

std::string RespParser::array_response(const std::vector<std::string>& values) {
    std::string result = "*" + std::to_string(values.size()) + "\r\n";
    for (const auto& value : values) {
        result += bulk_string_response(value);
    }
    return result;
}

std::optional<CommandParser::Command> CommandParser::parse_command(const RespValue& value) {
    // Commands should come as arrays
    const RespArray* array = std::get_if<RespArray>(&value);
    if (!array || !array->values || array->values->empty()) {
        return std::nullopt;
    }
    
    Command cmd;
    
    // First element is the command name
    const RespBulkString* cmd_name = std::get_if<RespBulkString>(&(*array->values)[0]);
    if (!cmd_name || !cmd_name->value) {
        return std::nullopt;
    }
    
    cmd.name = *cmd_name->value;
    // Convert to uppercase for case-insensitive comparison
    std::transform(cmd.name.begin(), cmd.name.end(), cmd.name.begin(), ::toupper);
    
    // Rest are arguments
    for (size_t i = 1; i < array->values->size(); ++i) {
        const RespBulkString* arg = std::get_if<RespBulkString>(&(*array->values)[i]);
        if (!arg || !arg->value) {
            return std::nullopt;
        }
        cmd.args.push_back(*arg->value);
    }
    
    return cmd;
}

} // namespace distcache::network