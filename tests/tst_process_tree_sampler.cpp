#include "ProcessTreeSampler.h"

#include <chrono>
#include <cmath>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <stdexcept>
#include <string>
#include <unistd.h>
#include <vector>

namespace fs = std::filesystem;
using QakeTerm::ProcessTreeSampler;
using namespace std::chrono_literals;

namespace {

void check(bool condition, const char *description)
{
    // Do not use assert(): Debian Release builds define NDEBUG.
    if (!condition) {
        throw std::runtime_error(description);
    }
}

class FakeProc
{
public:
    FakeProc()
    {
        auto prefix = (fs::temp_directory_path() / "qaketerm-proc-XXXXXX").string();
        std::vector<char> pattern(prefix.begin(), prefix.end());
        pattern.push_back('\0');
        const char *path = ::mkdtemp(pattern.data());
        if (!path) {
            throw std::runtime_error("mkdtemp failed");
        }
        root = path;
    }

    ~FakeProc()
    {
        std::error_code error;
        fs::remove_all(root, error);
    }

    void stat(int pid, int parent, unsigned start, unsigned user, unsigned system,
              long rss, const std::string &name = "worker") const
    {
        const auto dir = root / std::to_string(pid);
        fs::create_directories(dir);
        std::ofstream out(dir / "stat");
        out << pid << " (" << name << ") S " << parent;
        for (int field = 5; field <= 24; ++field) {
            out << ' ';
            switch (field) {
            case 14: out << user; break;
            case 15: out << system; break;
            case 16: case 17: out << 9999; break; // waited-for children: never sum
            case 22: out << start; break;
            case 24: out << rss; break;
            default: out << 0; break;
            }
        }
        out << '\n';
        check(out.good(), "write fake stat");
    }

    void remove(int pid) const { fs::remove_all(root / std::to_string(pid)); }
    fs::path root;
};

void treeAndDelta()
{
    FakeProc proc;
    proc.stat(100, 1, 100, 10, 5, 10, "shell ) (with\nnewline)");
    proc.stat(101, 100, 101, 40, 10, 20);
    proc.stat(102, 101, 102, 80, 20, 30);
    proc.stat(200, 1, 80, 999, 999, 999); // unrelated process
    proc.stat(201, 100, 50, 999, 999, 999); // impossible child older than root
    fs::create_directories(proc.root / "300");
    std::ofstream(proc.root / "300/stat") << "malformed";
    ProcessTreeSampler sampler(proc.root, 100, 4096);
    const auto t = ProcessTreeSampler::Clock::time_point{} + 100s;
    auto sample = sampler.sample(100, t);
    check(sample.has_value(), "initial sample");
    check(!sample->cpuPercent, "CPU needs two snapshots");
    check(sample->processCount == 3, "only the live process subtree");
    check(sample->rssBytes == 60 * 4096, "RSS page conversion");

    proc.stat(100, 1, 100, 30, 15, 10);
    proc.stat(101, 100, 101, 140, 80, 25);
    proc.stat(102, 101, 102, 230, 70, 40);
    sample = sampler.sample(100, t + 2s);
    check(sample && sample->cpuPercent, "second CPU sample");
    check(std::abs(*sample->cpuPercent - 200.0) < 0.0001, "two full CPU cores");
    check(sample->rssBytes == 75 * 4096, "updated RSS");

    // PID 101 has exited and its number was reused. No old/new counter delta
    // may be charged. Its new child and a new process have no prior sample.
    proc.stat(101, 100, 400, 90000, 80000, 5);
    proc.remove(102);
    proc.stat(103, 101, 401, 20000, 10000, 3);
    proc.stat(100, 1, 100, 40, 15, 12);
    sample = sampler.sample(100, t + 4s);
    check(sample && sample->cpuPercent, "third CPU sample");
    check(std::abs(*sample->cpuPercent - 5.0) < 0.0001, "ignore reused and new PIDs");
    check(sample->processCount == 3 && sample->rssBytes == 20 * 4096,
          "exited process removed from RSS");

    proc.stat(100, 1, 500, 300, 100, 4);
    check(!sampler.sample(100, t + 6s), "refuse reused root PID");
    check(!sampler.sample(100, t + 8s), "root remains invalid until explicit reset");
    sampler.reset();
    sample = sampler.sample(100, t + 9s);
    check(sample && !sample->cpuPercent && sample->processCount == 1,
          "new generation starts with fresh baseline");
    proc.remove(100);
    check(!sampler.sample(100, t + 10s), "missing root");
    check(!sampler.sample(-1, t + 11s), "invalid PID");
}

void negativeRssAndSuspension()
{
    FakeProc proc;
    proc.stat(10, 1, 10, 100, 10, -5);
    ProcessTreeSampler sampler(proc.root, 250, 65536);
    const auto t = ProcessTreeSampler::Clock::time_point{} + 100s;
    auto sample = sampler.sample(10, t);
    check(sample && sample->rssBytes == 0, "negative RSS is zero");
    proc.stat(10, 1, 10, 225, 10, 5);
    sample = sampler.sample(10, t + 500ms);
    check(sample && sample->cpuPercent
          && std::abs(*sample->cpuPercent - 100.0) < 0.0001, "real tick frequency");
    check(sample->rssBytes == 5 * 65536, "non-4K page size");
    sampler.reset();
    sample = sampler.sample(10, t + 50s);
    check(sample && !sample->cpuPercent, "resume discards stale CPU interval");
}

void liveProc()
{
    ProcessTreeSampler sampler;
    auto sample = sampler.sample(::getpid());
    check(sample && sample->processCount >= 1 && sample->rssBytes > 0,
          "read real Linux /proc for current process");
}

} // namespace

int main()
{
    try {
        treeAndDelta();
        negativeRssAndSuspension();
        liveProc();
        std::cout << "Process tree sampler checks passed\n";
        return EXIT_SUCCESS;
    } catch (const std::exception &error) {
        std::cerr << error.what() << '\n';
        return EXIT_FAILURE;
    }
}
