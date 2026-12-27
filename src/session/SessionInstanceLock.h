#pragma once

#include <cerrno>
#include <fcntl.h>
#include <sys/file.h>
#include <sys/stat.h>
#include <unistd.h>

// Linux advisory lifetime lock. The inode stays in the config directory;
// only the kernel lock is authoritative, never its contents or timestamps.
// Closing the descriptor (including on crash or exit) releases the lock.
class SessionInstanceLock final
{
public:
    enum class Result { Acquired, Busy, Error };

    SessionInstanceLock() = default;
    ~SessionInstanceLock() { unlock(); }
    SessionInstanceLock(const SessionInstanceLock &) = delete;
    SessionInstanceLock &operator=(const SessionInstanceLock &) = delete;

    Result tryLock(const char *path)
    {
        if (fd_ >= 0)
            return Result::Error;
        const int fd = ::open(path, O_CREAT | O_RDWR | O_CLOEXEC | O_NOFOLLOW | O_NONBLOCK, 0600);
        if (fd < 0)
            return Result::Error;

        struct stat info {};
        if (::fstat(fd, &info) != 0 || !S_ISREG(info.st_mode)) {
            ::close(fd);
            return Result::Error;
        }

        int result;
        do {
            result = ::flock(fd, LOCK_EX | LOCK_NB);
        } while (result < 0 && errno == EINTR);

        if (result < 0) {
            const int error = errno;
            ::close(fd);
            return error == EWOULDBLOCK || error == EAGAIN
                ? Result::Busy : Result::Error;
        }

        fd_ = fd;
        return Result::Acquired;
    }

    void unlock()
    {
        if (fd_ >= 0) {
            ::close(fd_);
            fd_ = -1;
        }
    }

private:
    int fd_ = -1;
};
