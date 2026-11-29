#include <cstdarg>
#include <cstdio>
#include <cstring>
#include <IUnityInterface.h>
#include <IUnityLog.h>
#include "UAL/UnityLog.h"

// Replaces the bindless library's logger so the library's messages and ours carry this plugin's name.
IUnityLog* UnityLog::logInstance;

namespace
{
void Write(IUnityLog* log, UnityLogType type, const char* format, va_list args)
{
    if (!log)
        return;
    char buffer[UNITY_LOG_MAX_STR];
    int prefix = snprintf(buffer, sizeof(buffer), "[IllusionRHI] ");
    vsnprintf(buffer + prefix, sizeof(buffer) - prefix, format, args);
    size_t length = strlen(buffer);
    while (length > 0 && (buffer[length - 1] == '\n' || buffer[length - 1] == '\r'))
        buffer[--length] = '\0';
    log->Log(type, buffer, "", 0);
}
}

void UnityLog::Initialize(IUnityInterfaces* unityInterfaces)
{
    logInstance = unityInterfaces->Get<IUnityLog>();
}

void UnityLog::Debug(const char* format, ...)
{
    (void)format;
}

void UnityLog::Log(const char* format, ...)
{
#ifdef ILLUSIONRHI_VERBOSE_LOG
    va_list args;
    va_start(args, format);
    Write(logInstance, kUnityLogTypeLog, format, args);
    va_end(args);
#else
    (void)format;
#endif
}

void UnityLog::LogWarning(const char* format, ...)
{
    va_list args;
    va_start(args, format);
    Write(logInstance, kUnityLogTypeWarning, format, args);
    va_end(args);
}

void UnityLog::LogError(const char* format, ...)
{
    va_list args;
    va_start(args, format);
    Write(logInstance, kUnityLogTypeError, format, args);
    va_end(args);
}

void UnityLog::LogException(const char* fileName, int fileLine, const char* format, ...)
{
    va_list args;
    va_start(args, format);
    Write(logInstance, kUnityLogTypeException, format, args);
    va_end(args);
    (void)fileName;
    (void)fileLine;
}
