#include "ProcessTreeSampler.h"

#include <algorithm>
#include <charconv>
#include <fstream>
#include <limits>
#include <string>
#include <string_view>
#include <utility>
#include <vector>
#include <unistd.h>

namespace QakeTerm {
namespace {

template <typename T>
bool parseNumber(std::string_view text, T &value)
{
    if (text.empty()) {
        return false;
    }
    const auto result = std::from_chars(text.data(), text.data() + text.size(), value);
    return result.ec == std::errc{} && result.ptr == text.data() + text.size();
}

std::string_view takeField(std::string_view &fields)
{
    const auto first = fields.find_first_not_of(" \t\r\n");
    if (first == std::string_view::npos) {
        fields = {};
        return {};
    }
    fields.remove_prefix(first);
    const auto end = fields.find_first_of(" \t\r\n");
    const auto field = fields.substr(0, end);
    fields.remove_prefix(field.size());
    return field;
}

std::uint64_t saturatingAdd(std::uint64_t left, std::uint64_t right)
{
    return left + std::min(right, std::numeric_limits<std::uint64_t>::max() - left);
}

} // namespace

ProcessTreeSampler::ProcessTreeSampler(std::filesystem::path procRoot, long clockTicks,
                                       long pageSize)
    : procRoot_(std::move(procRoot)),
      clockTicks_(clockTicks > 0 ? clockTicks : ::sysconf(_SC_CLK_TCK)),
      pageSize_(pageSize > 0 ? pageSize : ::sysconf(_SC_PAGESIZE))
{
}

std::optional<ProcessTreeSampler::Process> ProcessTreeSampler::readStat(
    const std::filesystem::path &path, int expectedPid)
{
    std::ifstream input(path);
    std::string stat;
    // comm can contain whitespace, parentheses and even newlines. The final
    // ')' terminates comm; no later stat field contains a parenthesis.
    if (!std::getline(input, stat, '\0')) {
        return std::nullopt;
    }
    const auto open = stat.find(" (");
    const auto close = stat.rfind(')');
    int pid = 0;
    if (open == std::string::npos || close == std::string::npos || close <= open + 1
        || !parseNumber(std::string_view(stat).substr(0, open), pid) || pid != expectedPid) {
        return std::nullopt;
    }
    std::string_view fields(stat.data() + close + 1, stat.size() - close - 1);
    Process result;
    std::uint64_t userTicks = 0, systemTicks = 0;
    std::int64_t rss = 0;
    for (int field = 3; field <= 24; ++field) {
        const auto value = takeField(fields);
        if (value.empty()) {
            return std::nullopt;
        }
        switch (field) {
        case 4: if (!parseNumber(value, result.parentPid)) return std::nullopt; break;
        case 14: if (!parseNumber(value, userTicks)) return std::nullopt; break;
        case 15: if (!parseNumber(value, systemTicks)) return std::nullopt; break;
        case 22: if (!parseNumber(value, result.startTicks)) return std::nullopt; break;
        case 24: if (!parseNumber(value, rss)) return std::nullopt; break;
        default: break;
        }
    }
    // Do not add cutime/cstime: those would double-count live descendants.
    result.cpuTicks = saturatingAdd(userTicks, systemTicks);
    result.rssPages = rss > 0 ? static_cast<std::uint64_t>(rss) : 0;
    return result;
}

void ProcessTreeSampler::reset()
{
    rootPid_ = 0;
    rootStartTicks_.reset();
    previous_.clear();
    previousTime_ = {};
}

std::optional<ProcessTreeUsage> ProcessTreeSampler::sample(int rootPid, Clock::time_point now)
{
    if (rootPid <= 0 || clockTicks_ <= 0 || pageSize_ <= 0) {
        reset();
        return std::nullopt;
    }
    if (rootPid_ != rootPid) {
        reset();
        rootPid_ = rootPid;
    }
    // Read the root first. If it has exited, do not scan /proc at all.
    const auto rootPath = procRoot_ / std::to_string(rootPid) / "stat";
    const auto root = readStat(rootPath, rootPid);
    if (!root || (rootStartTicks_ && *rootStartTicks_ != root->startTicks)) {
        previous_.clear();
        return std::nullopt;
    }
    rootStartTicks_ = root->startTicks;

    std::unordered_map<int, Process> all;
    std::unordered_multimap<int, int> children;
    all.emplace(rootPid, *root);
    std::error_code error;
    const std::filesystem::directory_iterator end;
    std::filesystem::directory_iterator it(procRoot_, error);
    while (!error && it != end) {
        const auto name = it->path().filename().native();
        int pid = 0;
        if (parseNumber(std::string_view(name), pid) && pid > 0 && pid != rootPid) {
            if (const auto process = readStat(it->path() / "stat", pid)) {
                all.emplace(pid, *process);
                children.emplace(process->parentPid, pid);
            }
        }
        it.increment(error);
    }
    if (error) {
        previous_.clear();
        return std::nullopt;
    }
    // Root identity must still match after the scan. Never attribute a reused
    // PID to the original terminal. A disappearing task is otherwise normal.
    const auto rootAfter = readStat(rootPath, rootPid);
    if (!rootAfter || rootAfter->startTicks != *rootStartTicks_) {
        previous_.clear();
        return std::nullopt;
    }

    std::unordered_map<int, Process> current;
    std::vector<int> pending{rootPid};
    ProcessTreeUsage usage;
    std::uint64_t pages = 0;
    std::uint64_t deltaTicks = 0;
    const double seconds = std::chrono::duration<double>(now - previousTime_).count();
    const bool comparable = !previous_.empty() && seconds > 0;
    for (std::size_t i = 0; i < pending.size(); ++i) {
        const int pid = pending[i];
        const Process &process = all.at(pid);
        if (!current.emplace(pid, process).second) {
            continue;
        }
        pages = saturatingAdd(pages, process.rssPages);
        if (comparable) {
            const auto prior = previous_.find(pid);
            if (prior != previous_.end() && prior->second.startTicks == process.startTicks
                && process.cpuTicks >= prior->second.cpuTicks) {
                deltaTicks = saturatingAdd(deltaTicks, process.cpuTicks - prior->second.cpuTicks);
            }
        }
        const auto [first, last] = children.equal_range(pid);
        for (auto child = first; child != last; ++child) {
            // A parent must not be younger than its child (PID reuse race).
            if (all.at(child->second).startTicks >= process.startTicks) {
                pending.push_back(child->second);
            }
        }
    }
    usage.processCount = current.size();
    const auto pageSize = static_cast<std::uint64_t>(pageSize_);
    usage.rssBytes = std::min(pages, std::numeric_limits<std::uint64_t>::max() / pageSize)
        * pageSize;
    if (comparable) {
        usage.cpuPercent = 100.0 * static_cast<double>(deltaTicks)
            / (static_cast<double>(clockTicks_) * seconds);
    }
    previous_ = std::move(current);
    previousTime_ = now;
    return usage;
}

} // namespace QakeTerm
