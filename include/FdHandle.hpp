#ifndef LOOM_FDHANDLE_HPP
#define LOOM_FDHANDLE_HPP

namespace loom
{

class FdHandle
{
  public:
    explicit FdHandle(int fdValue) noexcept;
    ~FdHandle();

    FdHandle(const FdHandle &) = delete;
    FdHandle &operator=(const FdHandle &) = delete;

    FdHandle(FdHandle &&other) noexcept;
    FdHandle &operator=(FdHandle &&other) noexcept;

    int get() const noexcept;
    bool valid() const noexcept;

  private:
    int fd_;
};

} // namespace loom

#endif // LOOM_FDHANDLE_HPP
