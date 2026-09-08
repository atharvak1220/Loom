#include "FdHandle.hpp"

#include <unistd.h>

namespace loom
{

namespace
{
constexpr int kInvalidFd = -1;
}

FdHandle::FdHandle(int fdValue) noexcept : fd_(fdValue) {}

FdHandle::~FdHandle()
{
    if (valid())
    {
        close(fd_);
    }
}

FdHandle::FdHandle(FdHandle &&other) noexcept : fd_(other.fd_) { other.fd_ = kInvalidFd; }

FdHandle &FdHandle::operator=(FdHandle &&other) noexcept
{
    if (this != &other)
    {
        if (valid())
        {
            close(fd_);
        }

        fd_ = other.fd_;
        other.fd_ = kInvalidFd;
    }

    return *this;
}

int FdHandle::get() const noexcept { return fd_; }

bool FdHandle::valid() const noexcept { return fd_ != kInvalidFd; }

} // namespace loom