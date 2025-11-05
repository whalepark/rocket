#ifndef CONTAINERS_MAP_HPP
#define CONTAINERS_MAP_HPP

#include <map>
#include <mutex>
#include <string>

template<typename Key, typename Value>
class ThreadSafeMap {
public:
    ThreadSafeMap() = default;
    ThreadSafeMap(const ThreadSafeMap&) = delete;
    ThreadSafeMap& operator=(const ThreadSafeMap&) = delete;
    
    void insert(const Key& key, const Value& value) {
        std::lock_guard<std::mutex> lock(map_mutex_);
        map_[key] = value;
    }

    // void emplace(const Key& key, Value&& value) {
    //     std::lock_guard<std::mutex> lock(map_mutex_);
    //     map_.emplace(key, std::forward<Value>(value));
    // }

    // template<typename... Args>
    // void emplace(const Key& key, Args&&... args) {
    //     std::lock_guard<std::mutex> lock(map_mutex_);
    //     map_.emplace(std::piecewise_construct,
    //                 std::forward_as_tuple(key),
    //                 std::forward_as_tuple(std::forward<Args>(args)...));
    // }

    Value operator[](const Key& key) {
        std::lock_guard<std::mutex> lock(map_mutex_);
        return map_[key];
    }

    // Value operator[](const Key& key, Value& value) {
    //     std::lock_guard<std::mutex> lock(map_mutex_);
    //     return map_[key];
    // }

    Value get(const Key& key) {
        std::lock_guard<std::mutex> lock(map_mutex_);
        auto iter = map_.find(key);
        if (iter == map_.end()) throw std::runtime_error("Key not found");
        return iter->second;
    }
    
    bool contains(const Key& key) {
        std::lock_guard<std::mutex> lock(map_mutex_);
        return map_.find(key) != map_.end();
    }
    
    void erase(const Key& key) {
        std::lock_guard<std::mutex> lock(map_mutex_);
        map_.erase(key);
    }

    size_t size() const {
        std::lock_guard<std::mutex> lock(map_mutex_);
        return map_.size();
    }

    std::map<Key, Value> getMapCopy() const {
        std::lock_guard<std::mutex> lock(map_mutex_);
        std::map<Key, Value> copiedMap(map_);
        return copiedMap;
    }

    using Iterator = typename std::map<Key, Value>::iterator;
    using ConstIterator = typename std::map<Key, Value>::const_iterator;

    Iterator begin() {
        std::lock_guard<std::mutex> lock(map_mutex_);
        return map_.begin();
    }

    Iterator end() {
        std::lock_guard<std::mutex> lock(map_mutex_);
        return map_.end();
    }

    ConstIterator cbegin() const {
        std::lock_guard<std::mutex> lock(map_mutex_);
        return map_.cbegin();
    }

    ConstIterator cend() const {
        std::lock_guard<std::mutex> lock(map_mutex_);
        return map_.cend();
    }

private:
    std::map<Key, Value> map_;
    mutable std::mutex map_mutex_;
};

#endif  // CONTAINERS_MAP_HPP