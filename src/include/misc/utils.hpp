#ifndef UTILS_HPP
#define UTILS_HPP

#include <cstdlib>
#include <fstream>
#include <filesystem>
#include <any>
#include <unordered_map>
#include <string>
#include <algorithm>
#include <sys/stat.h>
#include <errno.h>
#include <spdlog/spdlog.h>

namespace misun {
class Utils {
public:
    static int makeDir(const std::string& dirPath) {
        std::filesystem::path path(dirPath);
        if (std::filesystem::exists(path)) {
            return 0;
        }

        try {
            if (std::filesystem::create_directories(path)) {
                return 0;
            } else {
                spdlog::error("Failed to create directories: {}", dirPath);
                return -1;
            }
        } catch (const std::filesystem::filesystem_error& e) {
            spdlog::error("Exception during create_directories: {}", e.what());
            return -1;
        }
    }

    // Removes files in a directory
    static int removeFilesInDir(const std::string& dirPath) {
        namespace fs = std::filesystem;
        try {
            for (const auto& entry : fs::directory_iterator(dirPath)) {
                if (fs::is_regular_file(entry.path()) || fs::is_symlink(entry.path()) || fs::is_directory(entry.path())) {
                    // fs::remove_all(entry.path());
                }
                spdlog::info("Removing file: {}", entry.path().string());
            }
        } catch (const fs::filesystem_error& e) {
            spdlog::error("Error: {}", e.what());
            return -1;
        }
        return 0;
    }

    // Parses a string into a map
    static std::unordered_map<std::string, std::any> stringToMap(const std::string& str) {
        std::unordered_map<std::string, std::any> map;
        size_t pos = 0;
        std::string token;
        std::string_view resultsStr(str);
        // spdlog::debug("resultsStr={}", resultsStr);
        
        while ((pos = resultsStr.find(":")) != std::string::npos) {
            token = resultsStr.substr(0, pos);
            size_t pos2 = token.find("=");
            if (pos2 != std::string::npos) {
                std::string key = token.substr(0, pos2);
                std::string value = token.substr(pos2+1);
                if (key != "key" && isDigit(value)) {
                    // spdlog::debug("key={}, value={}", key, value);
                    map[key] = std::stoi(value);
                } else {
                    map[key] = value;
                }
            }
            resultsStr.remove_prefix(pos + 1);
        }
        size_t pos2 = resultsStr.find("=");
        if (pos2 != std::string::npos) {
            std::string key = std::string(resultsStr.substr(0, pos2));
            std::string value = std::string(resultsStr.substr(pos2 + 1));
            map[key] = value;
        }
        return map;
    }

    // Checks if a string is numeric
    static bool isDigit(const std::string& str) {
        if (str.empty()) return false;

        // Check if the first character is a minus sign
        auto startIt = str.begin();
        if (*startIt == '-') {
            // Ensure the string is not just a "-"
            if (str.size() == 1) return false;
            ++startIt;
        }

        // Check the rest of the string for digits
        return std::all_of(startIt, str.end(), ::isdigit);
    }

    template <typename T>
    static double mean(const std::vector<T>& v) {
        double sum = 0;
        for (auto& elem : v) {
            sum += elem;
        }
        return sum / v.size();
    }

    template <typename T>
    static double std(const std::vector<T>& v) {
        double mean = Utils::mean(v);
        double sum = 0;
        for (auto& elem : v) {
            sum += (elem - mean) * (elem - mean);
        }
        return std::sqrt(sum / v.size());
    }

    template <typename T>
    static T max(const std::vector<T>& v) {
        return *std::max_element(v.begin(), v.end());
    }

    template <typename T>
    static T min(const std::vector<T>& v) {
        return *std::min_element(v.begin(), v.end());
    }

    template <typename T>
    static std::vector<T> add(const std::vector<T>& v, const std::vector<T>& w) {
        std::vector<T> result;
        if (v.size() != w.size()) {
            spdlog::error("Vectors must be of the same size, op1={}, op2={}", v.size(), w.size());
            return result;
        }
        for (size_t i = 0; i < v.size(); ++i) {
            result.push_back(v[i] + w[i]);
        }
        return result;
    }

private:
    // Helper function for makeDir
    static int mkdir_(const char* dirPath, mode_t mode) {
        struct stat info;
        
        if (stat(dirPath, &info) != 0) {
            if (mkdir(dirPath, mode) != 0) {
                return -1;
            }
        } else if (info.st_mode & S_IFDIR) {
            return 0;
        } else {
            return -1;
        }
        return 0;
    }
}; // class Utils
} // namespace misun

#endif // UTILS_HPP
