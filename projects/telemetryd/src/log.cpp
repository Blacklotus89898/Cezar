#include "log.hpp"

#include <atomic>
#include <cstdarg>
#include <cstdio>
#include <cstring>
#include <ctime>
#include <mutex>
#include <sys/syscall.h>
#include <unistd.h>

static std::atomic<int> g_level{static_cast<int>(LogLevel::Info)};
static std::mutex g_mu;

void log_set_level(LogLevel level)
{
    g_level.store(static_cast<int>(level));
}

LogLevel log_level()
{
    return static_cast<LogLevel>(g_level.load(std::memory_order_relaxed));
}

bool log_parse_level(const char *s, LogLevel *out)
{
    if (!std::strcmp(s, "debug")) *out = LogLevel::Debug;
    else if (!std::strcmp(s, "info")) *out = LogLevel::Info;
    else if (!std::strcmp(s, "warn")) *out = LogLevel::Warn;
    else if (!std::strcmp(s, "error")) *out = LogLevel::Error;
    else return false;
    return true;
}

void log_write(LogLevel level, const char *file, int line, const char *fmt, ...)
{
    static const char *names[] = {"DEBUG", "INFO ", "WARN ", "ERROR"};
    char buf[1024];

    struct timespec ts;
    clock_gettime(CLOCK_REALTIME, &ts);
    struct tm tm;
    gmtime_r(&ts.tv_sec, &tm);
    const char *base = std::strrchr(file, '/');
    base = base ? base + 1 : file;

    int n = std::snprintf(buf, sizeof buf, "%04d-%02d-%02dT%02d:%02d:%02d.%03ldZ %s [tid %ld] %s:%d ",
                          tm.tm_year + 1900, tm.tm_mon + 1, tm.tm_mday, tm.tm_hour, tm.tm_min, tm.tm_sec,
                          ts.tv_nsec / 1000000L, names[static_cast<int>(level)], static_cast<long>(syscall(SYS_gettid)),
                          base, line);
    if (n < 0)
        return;
    std::size_t used = static_cast<std::size_t>(n) < sizeof buf ? static_cast<std::size_t>(n) : sizeof buf - 1;

    va_list ap;
    va_start(ap, fmt);
    int m = std::vsnprintf(buf + used, sizeof buf - used, fmt, ap);
    va_end(ap);
    if (m > 0)
        used += static_cast<std::size_t>(m) < sizeof buf - used ? static_cast<std::size_t>(m) : sizeof buf - used - 1;
    if (used >= sizeof buf - 1)
        used = sizeof buf - 2; // truncated: keep room for '\n'
    buf[used++] = '\n';

    std::lock_guard<std::mutex> lk(g_mu);
    std::fwrite(buf, 1, used, stderr);
}
