#include "LogCapture.hpp"
#include <cstdio>
#include <cstring>
#include <thread>

#ifdef _WIN32
#include <io.h>
#include <fcntl.h>
#define p_pipe(fds) _pipe(fds, 4096, _O_BINARY)
#define p_dup       _dup
#define p_dup2      _dup2
#define p_read      _read
#define p_write     _write
#define p_fileno    _fileno
#else
#include <unistd.h>
#define p_pipe(fds) pipe(fds)
#define p_dup       dup
#define p_dup2      dup2
#define p_read      read
#define p_write     write
#define p_fileno    fileno
#endif

void logPush(LogBuffer& log, const char* text, int len)
{
    if (len >= LOG_LINE_LEN)
        len = LOG_LINE_LEN - 1;

    std::lock_guard<std::mutex> lock(log.mtx);
    memcpy(log.lines[log.head], text, len);
    log.lines[log.head][len] = '\0';
    log.head                 = (log.head + 1) % LOG_MAX_LINES;
    if (log.count < LOG_MAX_LINES)
        log.count++;
}

void logClear(LogBuffer& log)
{
    std::lock_guard<std::mutex> lock(log.mtx);
    log.head  = 0;
    log.count = 0;
}

static void logReaderLoop(std::shared_ptr<LogBuffer> log, int readFd, int terminalFd)
{
    char buffer[512];
    char line[LOG_LINE_LEN];
    int  lineLen = 0;
    int  n;

    while ((n = p_read(readFd, buffer, sizeof(buffer))) > 0)
    {
        if (terminalFd >= 0)
        {
            if (p_write(terminalFd, buffer, n))
                terminalFd = -1;
        }

        for (int i = 0; i < n; i++)
        {
            if (buffer[i] == '\r')
                continue;
            if (buffer[i] == '\n')
            {
                logPush(*log, line, lineLen);
                lineLen = 0;
                continue;
            }
            line[lineLen++] = buffer[i];
            if (lineLen == LOG_LINE_LEN - 1)
            {
                logPush(*log, line, lineLen);
                lineLen = 0;
            }
        }
    }
}

bool startLogCapture(std::shared_ptr<LogBuffer> log)
{
    fflush(stdout);
    fflush(stderr);

    int terminalFd = p_dup(p_fileno(stdout));

#ifdef _WIN32
    if (terminalFd < 0)
    {
        freopen("NUL", "w", stdout);
        freopen("NUL", "w", stderr);
    }
#endif

    int fds[2];
    if (p_pipe(fds) != 0)
        return false;

    p_dup2(fds[1], p_fileno(stdout));
    p_dup2(fds[1], p_fileno(stderr));

    setvbuf(stdout, nullptr, _IONBF, 0);
    setvbuf(stderr, nullptr, _IONBF, 0);

    std::thread(logReaderLoop, log, fds[0], terminalFd).detach();
    return true;
}