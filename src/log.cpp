#include "common.hpp"

#include <cstdarg>
#include <cstdio>

static HANDLE g_file = INVALID_HANDLE_VALUE;
static SRWLOCK g_lock = SRWLOCK_INIT;


void log_open(const std::wstring& path) {
    g_file = CreateFileW(path.c_str(), GENERIC_WRITE, FILE_SHARE_READ | FILE_SHARE_WRITE, nullptr, CREATE_ALWAYS, FILE_ATTRIBUTE_NORMAL, nullptr);
    DWORD done;
    if (g_file != INVALID_HANDLE_VALUE) WriteFile(g_file, "\xEF\xBB\xBF", 3, &done, nullptr);
}

void logf(const char* format, ...) {
    char line[1200];
    SYSTEMTIME t;
    GetLocalTime(&t);
    int head = snprintf(line, sizeof line, "%02u:%02u:%02u.%03u  ", t.wHour, t.wMinute, t.wSecond, t.wMilliseconds);
    va_list args;
    va_start(args, format);
    int body = vsnprintf(line + head, sizeof line - size_t(head) - 2, format, args);
    va_end(args);
    size_t size = size_t(head) + size_t(body < 0 ? 0 : body);
    if (size > sizeof line - 3) size = sizeof line - 3;
    line[size++] = '\r';
    line[size++] = '\n';
    AcquireSRWLockExclusive(&g_lock);
    DWORD done;
    if (g_file != INVALID_HANDLE_VALUE) WriteFile(g_file, line, DWORD(size), &done, nullptr);
    ReleaseSRWLockExclusive(&g_lock);
}
