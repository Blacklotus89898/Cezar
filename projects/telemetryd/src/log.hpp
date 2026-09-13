// log: tiny thread-safe logger (provided).
//
//   LOG_INFO("listening on %s:%u", addr, port);
//   → 2026-09-13T14:03:07.412Z INFO  [tid 4211] server.cpp:97 listening on 127.0.0.1:9000
//
// Why it's built the way it is (interview material):
//   - The whole line is formatted into a local buffer first, then written with ONE fwrite
//     under a mutex, so lines from different threads never interleave mid-line.
//   - The level check happens in the macro BEFORE formatting, so disabled debug logs cost
//     one comparison, not an snprintf.
//   - The thread id in every line is what makes multi-threaded logs debuggable.
//   - In a real dataplane you'd never log per packet or sample: rate-limit or count instead.
#pragma once

enum class LogLevel { Debug = 0, Info = 1, Warn = 2, Error = 3 };

void log_set_level(LogLevel level);
LogLevel log_level();
bool log_parse_level(const char *s, LogLevel *out);
void log_write(LogLevel level, const char *file, int line, const char *fmt, ...) __attribute__((format(printf, 4, 5)));

#define TD_LOG(lvl, ...)                                                        \
    do {                                                                        \
        if (static_cast<int>(lvl) >= static_cast<int>(log_level()))             \
            log_write(lvl, __FILE__, __LINE__, __VA_ARGS__);                    \
    } while (0)

#define LOG_DEBUG(...) TD_LOG(LogLevel::Debug, __VA_ARGS__)
#define LOG_INFO(...) TD_LOG(LogLevel::Info, __VA_ARGS__)
#define LOG_WARN(...) TD_LOG(LogLevel::Warn, __VA_ARGS__)
#define LOG_ERROR(...) TD_LOG(LogLevel::Error, __VA_ARGS__)
