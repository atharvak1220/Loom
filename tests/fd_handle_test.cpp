#include "FdHandle.hpp"

#include <fcntl.h>
#include <unistd.h>

#include <array>
#include <cstdio>
#include <string>
#include <type_traits>
#include <utility>

#include <gtest/gtest.h>

namespace
{

constexpr std::size_t kPatternSize = 32;

class FdHandleTest : public ::testing::Test
{
  protected:
    void SetUp() override
    {
        std::array<char, kPatternSize> pattern{"/tmp/loom_fd_handle_XXXXXX"};
        int createdFd = mkstemp(pattern.data());
        ASSERT_GE(createdFd, 0);
        path_ = pattern.data();
        fd_ = createdFd;
    }

    void TearDown() override
    {
        if (fd_ != -1)
        {
            close(fd_);
        }
        std::remove(path_.c_str());
    }

    std::string path_;
    int fd_ = -1;
};

TEST_F(FdHandleTest, ConstructionTakesOwnershipOfValidFd)
{
    loom::FdHandle handle(fd_);
    fd_ = -1;

    EXPECT_TRUE(handle.valid());
    EXPECT_GE(handle.get(), 0);
}

TEST_F(FdHandleTest, GetReturnsOwnedFd)
{
    int raw = fd_;
    fd_ = -1;

    loom::FdHandle handle(raw);

    EXPECT_EQ(handle.get(), raw);
}

TEST_F(FdHandleTest, AcceptsInvalidFd)
{
    loom::FdHandle handle(-1);

    EXPECT_FALSE(handle.valid());
    EXPECT_EQ(handle.get(), -1);
}

TEST_F(FdHandleTest, DestructorClosesFd)
{
    int raw = fd_;
    fd_ = -1;

    {
        loom::FdHandle handle(raw);
    }

    int reopened = open(path_.c_str(), O_RDONLY);
    EXPECT_GE(reopened, 0);
    if (reopened >= 0)
    {
        close(reopened);
    }
}

TEST_F(FdHandleTest, MoveConstructionTransfersOwnership)
{
    loom::FdHandle source(fd_);
    fd_ = -1;

    loom::FdHandle dest(std::move(source));

    EXPECT_TRUE(dest.valid());
    EXPECT_FALSE(source.valid()); // NOLINT(bugprone-use-after-move)
    EXPECT_EQ(source.get(), -1);  // NOLINT(bugprone-use-after-move)
}

TEST_F(FdHandleTest, MoveAssignmentTransfersOwnership)
{
    loom::FdHandle source(fd_);
    fd_ = -1;

    int destRaw = open(path_.c_str(), O_RDONLY);
    ASSERT_GE(destRaw, 0);

    loom::FdHandle dest(destRaw);
    dest = std::move(source);

    EXPECT_TRUE(dest.valid());
    EXPECT_FALSE(source.valid()); // NOLINT(bugprone-use-after-move)
    EXPECT_EQ(source.get(), -1);  // NOLINT(bugprone-use-after-move)
}

TEST_F(FdHandleTest, MoveAssignmentReleasesDestinationPreviousFd)
{
    int sourceRaw = fd_;
    fd_ = -1;

    int destRaw = open(path_.c_str(), O_RDONLY);
    ASSERT_GE(destRaw, 0);

    loom::FdHandle source(sourceRaw);
    loom::FdHandle dest(destRaw);

    dest = std::move(source);

    int after = open(path_.c_str(), O_RDONLY);
    EXPECT_GE(after, 0);
    if (after >= 0)
    {
        close(after);
    }
}

TEST_F(FdHandleTest, SelfMoveAssignmentIsSafe)
{
    loom::FdHandle handle(fd_);
    fd_ = -1;

    auto &self = handle;
    handle = std::move(self);

    EXPECT_TRUE(handle.valid());
    EXPECT_GE(handle.get(), 0);
}

TEST_F(FdHandleTest, CopyConstructionIsDeleted)
{
    EXPECT_FALSE(std::is_copy_constructible_v<loom::FdHandle>);
}

TEST_F(FdHandleTest, CopyAssignmentIsDeleted)
{
    EXPECT_FALSE(std::is_copy_assignable_v<loom::FdHandle>);
}

TEST_F(FdHandleTest, MoveIsSupported)
{
    EXPECT_TRUE(std::is_move_constructible_v<loom::FdHandle>);
    EXPECT_TRUE(std::is_move_assignable_v<loom::FdHandle>);
}

} // namespace
