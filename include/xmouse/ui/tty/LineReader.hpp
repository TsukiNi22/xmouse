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
##  @file LineReader.hpp

File Description:
##  Lines of an input (stdin) read by a thread which can always be stopped and joined: never left blocked in a read
\**************************************************************/

#ifndef LINEREADER_H
    #define LINEREADER_H

    //----------------------------------------------------------------//
    /* INCLUDE */

    /* type */
    #define _Attribute
    #include <utils/utils.hpp>              // _cold
    #include <functional>                   // std::function
    #include <atomic>                       // std::atomic
    #include <string>                       // std::string
    #include <thread>                       // std::jthread

namespace xmouse::ui::tty { // namespace start

//----------------------------------------------------------------//
/* CLASS */

class LineReader final {
    private:
        std::atomic<bool> _done = true; // the thread left its loop
        std::jthread _thread;
        std::string _pending = ""; // start of a line not ended yet
        std::function<void(const std::string&)> _handler;
        int _fd = 0;

        // ---------- Pre-Function -------- //
        void read_(const std::stop_token stop);
        void take_(const char* data, const std::size_t size); // cut into lines

    public:
        using Handler = std::function<void(const std::string&)>; // one line, without its end (called in the thread)

        // ---------- Pre-Function -------- //
        void start(Handler handler, const int fd = 0);
        void stop(void); // returns once the thread ended, even with nothing to read

        // ----------- Destructor --------- //
        inline ~LineReader() {this->stop();};
};

} // namespace end
#endif /* LINEREADER_H */
