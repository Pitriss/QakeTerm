#include "SessionInstanceLock.h"

#include <csignal>
#include <cstdio>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <string>
#include <sys/wait.h>

namespace {
int failures = 0;
using Result = SessionInstanceLock::Result;

void check(bool condition, const char *description)
{
    std::printf("%s %s\n", condition ? "PASS" : "FAIL", description);
    if (!condition)
        ++failures;
}
}

int main()
{
    const auto temp = std::filesystem::temp_directory_path();
    std::string pattern = (temp / "qaketerm-instance-XXXXXX").string();
    const char *created = ::mkdtemp(pattern.data());
    if (!created)
        return 1;
    const std::filesystem::path directory(created);
    const auto path = (directory / "instance.flock").string();
    const auto legacy = directory / "instance.lock";
    std::ofstream(legacy) << "4349\nqaketerm\nold-host\nold-machine\nold-boot\n";
    std::ofstream(path) << "preexisting file contents are irrelevant";

    SessionInstanceLock primary;
    check(primary.tryLock(path.c_str()) == Result::Acquired,
          "first start works with existing legacy and new lock files");
    check(std::filesystem::exists(legacy), "legacy lock is left untouched");

    SessionInstanceLock secondary;
    check(secondary.tryLock(path.c_str()) == Result::Busy,
          "second instance cannot acquire the same kernel lock");
    primary.unlock();
    check(secondary.tryLock(path.c_str()) == Result::Acquired,
          "normal close releases the kernel lock without deleting the file");
    secondary.unlock();

    int ready[2];
    if (::pipe(ready) != 0) {
        std::filesystem::remove_all(directory);
        return 1;
    }
    const pid_t child = ::fork();
    if (child == 0) {
        ::close(ready[0]);
        SessionInstanceLock instance;
        const char status = instance.tryLock(path.c_str()) == Result::Acquired ? '1' : '0';
        if (::write(ready[1], &status, 1) != 1 || status != '1')
            ::_exit(1);
        ::close(ready[1]);
        for (;;)
            ::pause();
    }
    ::close(ready[1]);
    if (child < 0) {
        ::close(ready[0]);
        std::filesystem::remove_all(directory);
        return 1;
    }
    char status = '0';
    const bool childReady = ::read(ready[0], &status, 1) == 1 && status == '1';
    ::close(ready[0]);
    check(childReady, "child process acquires the kernel lock");
    if (childReady) {
        check(primary.tryLock(path.c_str()) == Result::Busy,
              "separate running process cannot be bypassed");
    }
    ::kill(child, SIGKILL);
    int waitStatus = 0;
    while (::waitpid(child, &waitStatus, 0) < 0 && errno == EINTR) {}
    check(primary.tryLock(path.c_str()) == Result::Acquired,
          "kernel releases lock after SIGKILL");
    primary.unlock();

    const auto symlink = (directory / "symlink").string();
    std::filesystem::create_symlink(path, symlink);
    check(primary.tryLock(symlink.c_str()) == Result::Error,
          "symlink is rejected");
    check(primary.tryLock(directory.c_str()) == Result::Error,
          "non-regular lock path is rejected");
    check(std::filesystem::exists(path), "lock file persists between invocations");
    std::filesystem::remove_all(directory);
    return failures ? 1 : 0;
}
