#ifndef PMR_TYPES_HPP
#define PMR_TYPES_HPP

#include <memory_resource>
#include <string>
#include <map>
#include <vector>
#include <set>
#include <unordered_map>
#include <unordered_set>

// Basic types
using string = std::pmr::string;

// Container types
template<typename K, typename V>
using map = std::pmr::map<K, V>;

template<typename K, typename V>
using unordered_map = std::pmr::unordered_map<K, V>;

template<typename T>
using vector = std::pmr::vector<T>;

template<typename T>
using set = std::pmr::set<T>;

template<typename T>
using unordered_set = std::pmr::unordered_set<T>;

// Memory resource types
using monotonic_buffer_resource = std::pmr::monotonic_buffer_resource;
using memory_resource = std::pmr::memory_resource;

#endif // PMR_TYPES_HPP
