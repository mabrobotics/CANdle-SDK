#pragma once
#include <mutex>
#include <memory>

#define LOG_MAX_LINES 2000
#define LOG_LINE_LEN  256

struct LogBuffer
{
    char       lines[LOG_MAX_LINES][LOG_LINE_LEN];
    int        head  = 0;
    int        count = 0;
    std::mutex mtx;
};

void logPush(LogBuffer& log, const char* text, int len);
void logClear(LogBuffer& log);
bool startLogCapture(std::shared_ptr<LogBuffer> log);