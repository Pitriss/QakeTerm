#pragma once

#include <chrono>
#include <cstddef>
#include <cstdint>
#include <filesystem>
#include <optional>
#include <unordered_map>

namespace QakeTerm {

struct ProcessTreeUsage
{
    // CPU is in units of one logical CPU. 200% means two fully busy CPUs.
    std::optional<double> cpuPercent;
    std::uint64_t rssBytes = 0;
    std::size_t processCount = 0;
};

// Linux process-tree sampling. No subprocesses, threads, smaps or PSS scans.
// A sampler belongs to one terminal generation and is reset on suspension.
class ProcessTreeSampler final
{
public:
    using Clock = std::chrono::steady_clock;
    explicit ProcessTreeSampler(std::filesystem::path procRoot = "/proc",
                                long clockTicks = 0, long pageSize = 0);
    std::optional<ProcessTreeUsage> sample(int rootPid,
                                         Clock::time_point now = Clock::now());
    void reset();

private:
    struct Process
    {
        int parentPid = 0;
        std::uint64_t startTicks = 0;
        std::uint64_t cpuTicks = 0;
        std::uint64_t rssPages = 0;
    };
    static std::optional<Process> readStat(const std::filesystem::path &path,
                                           int expectedPid);

    std::filesystem::path procRoot_;
    long clockTicks_;
    long pageSize_;
    int rootPid_ = 0;
    std::optional<std::uint64_t> rootStartTicks_;
    std::unordered_map<int, Process> previous_;
    Clock::time_point previousTime_{};
};

} // namespace QakeTerm
