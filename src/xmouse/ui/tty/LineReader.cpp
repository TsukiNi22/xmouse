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
##  A blocking std::getline cannot be interrupted, and exit() waits for the lock it holds on stdin
\**************************************************************/

#define _Attribute
#include <utils/utils.hpp>
#include "xmouse/ui/tty/LineReader.hpp"
#include <chrono>
#ifdef _WIN32
    #include <windows.h>
    #include <io.h>
#else
    #include <unistd.h>
    #include <cerrno>
    #include <poll.h>
#endif

static constexpr int XMOUSE_READ_WAIT = 50; // ms between two looks at the stop request

void xmouse::ui::tty::LineReader::take_(const char* data, const std::size_t size)
{
    for (std::size_t i = 0; i < size; i++) {
        if (data[i] != '\n') {this->_pending += data[i]; continue;}
        this->_handler(this->_pending);
        this->_pending.clear();
    }
}

#ifdef _WIN32

    void xmouse::ui::tty::LineReader::read_(const std::stop_token stop)
    {
        HANDLE input = reinterpret_cast<HANDLE>(_get_osfhandle(this->_fd));
        const bool pipe = GetFileType(input) == FILE_TYPE_PIPE;
        char data[512];
        DWORD size = 0;
        DWORD available = 0;

        while (!stop.stop_requested()) {
            // A pipe: read only what is there. A console: blocks until Enter, which stop() types
            if (pipe && !PeekNamedPipe(input, nullptr, 0, nullptr, &available, nullptr)) break;
            if (pipe && !available) {std::this_thread::sleep_for(std::chrono::milliseconds(XMOUSE_READ_WAIT)); continue;}
            if (!ReadFile(input, data, sizeof(data), &size, nullptr) || !size || stop.stop_requested()) break;
            this->take_(data, size);
        }
    }

    // Enter typed in the console: the read under way returns
    static void wake_console(const int fd)
    {
        HANDLE input = reinterpret_cast<HANDLE>(_get_osfhandle(fd));
        INPUT_RECORD enter = {};
        DWORD mode = 0;
        DWORD written = 0;

        if (!GetConsoleMode(input, &mode)) return;
        enter.EventType = KEY_EVENT;
        enter.Event.KeyEvent.bKeyDown = TRUE;
        enter.Event.KeyEvent.wRepeatCount = 1;
        enter.Event.KeyEvent.wVirtualKeyCode = VK_RETURN;
        enter.Event.KeyEvent.uChar.UnicodeChar = L'\r';
        WriteConsoleInputW(input, &enter, 1, &written);
    }

#else

    void xmouse::ui::tty::LineReader::read_(const std::stop_token stop)
    {
        pollfd input = {this->_fd, POLLIN, 0};
        char data[512];
        ssize_t size = 0;
        int ready = 0;

        while (!stop.stop_requested()) {
            ready = ::poll(&input, 1, XMOUSE_READ_WAIT);
            if (ready == 0 || (ready < 0 && errno == EINTR)) continue;
            if (ready < 0 || (input.revents & POLLNVAL)) break;
            size = ::read(this->_fd, data, sizeof(data));
            if (size < 0 && (errno == EINTR || errno == EAGAIN)) continue;
            if (size <= 0) break;
            this->take_(data, static_cast<std::size_t>(size));
        }
    }

#endif

void xmouse::ui::tty::LineReader::start(Handler handler, const int fd)
{
    this->stop();
    this->_handler = std::move(handler);
    this->_fd = fd;
    this->_pending.clear();
    this->_done = false;
    this->_thread = std::jthread([this](const std::stop_token stop) {
        this->read_(stop);
        if (!stop.stop_requested() && !this->_pending.empty()) this->_handler(this->_pending); // last line without its end
        this->_done = true;
    });
}

void xmouse::ui::tty::LineReader::stop(void)
{
    if (!this->_thread.joinable()) return;
    this->_thread.request_stop();
    #ifdef _WIN32
        while (!this->_done) {
            wake_console(this->_fd);
            std::this_thread::sleep_for(std::chrono::milliseconds(XMOUSE_READ_WAIT));
        }
    #endif
    this->_thread.join();
}
