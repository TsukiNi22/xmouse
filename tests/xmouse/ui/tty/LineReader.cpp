/**************************************************************\

 ██╗  ██╗ █████╗ ██████╗ ████████╗ █████╗ ███╗   ██╗██╗ █████╗
 ╚██╗██╔╝██╔══██╗██╔══██╗╚══██╔══╝██╔══██╗████╗  ██║██║██╔══██╗
  ╚███╔╝ ███████║██████╔╝   ██║   ███████║██╔██╗ ██║██║███████║
  ██╔██╗ ██╔══██║██╔══██╗   ██║   ██╔══██║██║╚██╗██║██║██╔══██║
 ██╔╝ ██╗██║  ██║██║  ██║   ██║   ██║  ██║██║ ╚████║██║██║  ██║
 ╚═╝  ╚═╝╚═╝  ╚═╝╚═╝  ╚═╝   ╚═╝   ╚═╝  ╚═╝╚═╝  ╚═══╝╚═╝╚═╝  ╚═╝

Edition:
##  @date 24/12/2026 by @author Tsukini

File Name:
##  @file LineReader.cpp

File Description:
##  You know, I don t think there are good or bad descriptions,
##  for me, life is all about functions...
\**************************************************************/

#define _Attribute
#define _Encapsulation
#include <utils/utils.hpp>
#include "xmouse/ui/tty/LineReader.hpp"
#include <gtest/gtest.h>
#include <chrono>
#include <vector>
#include <mutex>

//----------------------------------------------------------------//
/* TOOLS */

// An input the test writes into (stays open: a read of it would block)
struct Input {
    utils::encapsulation::Pipe pipe;

    Input()
    {
        int fds[2] = {-1, -1};

        EXPECT_EQ(utils::platform::pipe(fds), 0); // xstyle: ignore LU-SYSCALL (Pipe has no opening of its own)
        this->pipe.setFds({fds[0], fds[1]});
    };

    void write(const std::string& text) const {EXPECT_EQ(utils::platform::write(this->pipe.getWrite(), text.data(), text.size()), static_cast<ssize_t>(text.size()));};
};

struct Lines {
    std::mutex lock;
    std::vector<std::string> list;

    std::vector<std::string> wait(const std::size_t count)
    {
        for (int i = 0; i < 500; i++) {
            {
                std::scoped_lock guard(this->lock);
                if (this->list.size() >= count) return this->list;
            }
            std::this_thread::sleep_for(std::chrono::milliseconds(10));
        }
        std::scoped_lock guard(this->lock);
        return this->list;
    };
};

static xmouse::ui::tty::LineReader::Handler keep_in(Lines& lines)
{
    return [&lines](const std::string& line) {std::scoped_lock guard(lines.lock); lines.list.push_back(line);};
}

static long long milliseconds_to_stop(xmouse::ui::tty::LineReader& reader)
{
    const std::chrono::steady_clock::time_point start = std::chrono::steady_clock::now();

    reader.stop();
    return std::chrono::duration_cast<std::chrono::milliseconds>(std::chrono::steady_clock::now() - start).count();
}

//----------------------------------------------------------------//
/* TESTS */

TEST(LineReader, GivesTheLinesOfTheInput)
{
    Input input;
    Lines lines;
    xmouse::ui::tty::LineReader reader;

    reader.start(keep_in(lines), input.pipe.getRead());
    input.write("status\nmem");
    input.write("bers\n\nqu");
    EXPECT_EQ(lines.wait(3), (std::vector<std::string>{"status", "members", ""}));
}

TEST(LineReader, StopsWhileNothingIsTyped)
{
    Input input;
    Lines lines;
    xmouse::ui::tty::LineReader reader;

    reader.start(keep_in(lines), input.pipe.getRead());
    input.write("quit\n");
    ASSERT_EQ(lines.wait(1).size(), 1U);
    EXPECT_LT(milliseconds_to_stop(reader), 2000); // the input stays open
    reader.stop(); // twice: nothing
}

TEST(LineReader, StopsInTheMiddleOfALine)
{
    Input input;
    Lines lines;
    xmouse::ui::tty::LineReader reader;

    reader.start(keep_in(lines), input.pipe.getRead());
    input.write("half a li");
    std::this_thread::sleep_for(std::chrono::milliseconds(100));
    EXPECT_LT(milliseconds_to_stop(reader), 2000);
    EXPECT_TRUE(lines.wait(0).empty());
}

TEST(LineReader, TheEndOfTheInputGivesTheLastLine)
{
    Input input;
    Lines lines;
    xmouse::ui::tty::LineReader reader;

    reader.start(keep_in(lines), input.pipe.getRead());
    input.write("leave");
    input.pipe.closeWrite();
    EXPECT_EQ(lines.wait(1), (std::vector<std::string>{"leave"}));
    EXPECT_LT(milliseconds_to_stop(reader), 2000);
}
