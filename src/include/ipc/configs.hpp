#ifndef CONFIGS_HPP
#define CONFIGS_HPP

#include <any>
#include <string>
#include <sstream>
#include <unordered_map>

#include "spdlog/spdlog.h"
#include "misc/utils.hpp"

class ConfigsForServer {
public:
    ConfigsForServer() = default;
    ~ConfigsForServer() noexcept = default;

    ConfigsForServer(const std::unordered_map<std::string, std::any>& configs) {
        for (const auto& config : configs) {
            if (config.second.type() == typeid(int)) {
                this->configs += config.first + "=" + std::to_string(std::any_cast<int>(config.second)) + ":";
            } else if (config.second.type() == typeid(float)) {
                this->configs += config.first + "=" + std::to_string(std::any_cast<float>(config.second)) + ":";
            } else if (config.second.type() == typeid(double)) {
                this->configs += config.first + "=" + std::to_string(std::any_cast<double>(config.second)) + ":";
            } else if (config.second.type() == typeid(std::string)) {
                this->configs += config.first + "=" + std::any_cast<std::string>(config.second) + ":";
            } else {
                spdlog::error("Unknown type: {}", config.second.type().name());
            }
        }
    }

    ConfigsForServer(const std::string& configs) : configs(configs) {}

    ConfigsForServer(const ConfigsForServer& other) = delete;
    ConfigsForServer(ConfigsForServer&& other) = delete;

    ConfigsForServer& operator=(const ConfigsForServer& other) = delete;
    ConfigsForServer& operator=(ConfigsForServer&& other) = delete;

    std::unordered_map<std::string, std::any> getConfigs() {
        std::unordered_map<std::string, std::any> configs;
        std::istringstream iss(this->configs);
        std::string token;

        // spdlog::debug("this->configs: {}", this->configs);
        while (std::getline(iss, token, ':')) {
            auto pos = token.find('=');
            if (pos != std::string::npos) {
                std::string key = token.substr(0, pos);
                std::string value = token.substr(pos+1);
                if (key != "key" && misun::Utils::isDigit(value)) {
                    configs[key] = std::stoi(value);
                    // spdlog::info("key: {}, value: {} (stoi)", key, std::stoi(value));
                } else {
                    configs[key] = value;
                    // spdlog::info("key: {}, value: {} (string)", key, value);
                }
            }
        }
        return configs;
    }

    std::string configs;
};
#endif // CONFIGS_HPP
