#pragma once
#include <chrono>
#include <string>
#include <iostream>
#include <unordered_map>
#include <mutex>
#include <fstream>
#include <iomanip>
#include <sstream>

namespace moonlight {
namespace utils {

struct ProfileStats {
    double totalTimeMs = 0;
    double minTimeMs = 1e9;
    double maxTimeMs = 0;
    long long count = 0;
};

class Profiler {
public:
    static Profiler& get() {
        static Profiler instance;
        return instance;
    }

    void record(const std::string& name, double elapsedMs) {
        std::lock_guard<std::mutex> lock(mutex_);
        auto& stats = data_[name];
        stats.totalTimeMs += elapsedMs;
        stats.count++;
        if (elapsedMs < stats.minTimeMs) stats.minTimeMs = elapsedMs;
        if (elapsedMs > stats.maxTimeMs) stats.maxTimeMs = elapsedMs;
    }

    void dump(const std::string& filepath) {
        std::lock_guard<std::mutex> lock(mutex_);
        std::ofstream out(filepath, std::ios_base::app);
        out << _formatDump();
    }

    std::string dumpToString() {
        std::lock_guard<std::mutex> lock(mutex_);
        return _formatDump();
    }

private:
    std::string _formatDump() const {
        std::stringstream out;
        out << "Moonlight Profiler Dump\n";
        out << "=======================\n";
        for (const auto& kv : data_) {
            const auto& s = kv.second;
            double avg = s.count > 0 ? (s.totalTimeMs / s.count) : 0;
            out << std::left << std::setw(30) << kv.first 
                << " | Count: " << std::setw(6) << s.count
                << " | Avg: " << std::setw(8) << std::fixed << std::setprecision(2) << avg << " ms"
                << " | Min: " << std::setw(8) << (s.minTimeMs == 1e9 ? 0 : s.minTimeMs) << " ms"
                << " | Max: " << std::setw(8) << s.maxTimeMs << " ms"
                << " | Total: " << s.totalTimeMs << " ms\n";
        }
        out << "-----------------------\n";
        return out.str();
    }

    std::unordered_map<std::string, ProfileStats> data_;
    std::mutex mutex_;
};

class ScopedTimer {
public:
    ScopedTimer(const std::string& name) : name_(name) {
        start_ = std::chrono::high_resolution_clock::now();
    }
    ~ScopedTimer() {
        auto end = std::chrono::high_resolution_clock::now();
        double ms = std::chrono::duration<double, std::milli>(end - start_).count();
        Profiler::get().record(name_, ms);
    }
private:
    std::string name_;
    std::chrono::time_point<std::chrono::high_resolution_clock> start_;
};

} // namespace utils
} // namespace moonlight
