#pragma once
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <evntrace.h>
#include <string>
#include <vector>
#include <thread>
#include <atomic>

namespace wcd {

// Well-known ETW provider GUIDs for convenience.
namespace KnownProvider {
    // Microsoft-Windows-DotNETRuntime
    inline constexpr GUID DotNet = {
        0xe13c0d23, 0xccbc, 0x4e12,
        { 0x93, 0x1b, 0xd9, 0xcc, 0x2e, 0xee, 0x27, 0xe4 }
    };
    // Microsoft-Windows-Win32k
    inline constexpr GUID Win32k = {
        0x8c416c79, 0xd49b, 0x4f01,
        { 0xa4, 0x67, 0xe2, 0x4e, 0xc8, 0x0c, 0x94, 0x46 }
    };
    // Microsoft-Windows-Kernel-Process
    inline constexpr GUID KernelProcess = {
        0x22fb2cd6, 0x0e7b, 0x422b,
        { 0xa0, 0xc7, 0x2f, 0xad, 0x1f, 0xd0, 0xe7, 0x16 }
    };
}

struct EtwConsumerConfig {
    std::wstring      session_name = L"wcd-diagnostic-session";
    ULONG             buffer_size_kb  = 256;   // per-buffer size
    ULONG             min_buffers     = 4;
    ULONG             max_buffers     = 16;
    std::vector<GUID> providers;
};

// Opens a real-time ETW session and consumes events on a background thread.
//
// Call snapshot() to drain the in-flight buffer and write an .etl file.
// Designed to be running continuously before a fault so that pre-crash
// events are available when snapshot() is called from the exception filter.
//
// CloseTrace / StopTrace lifetime: the background thread owns ProcessTrace.
// Stop() signals the session to close and joins the thread before returning,
// avoiding the undefined behaviour of calling CloseTrace from a different
// thread while ProcessTrace is blocked.
class EtwConsumer {
public:
    explicit EtwConsumer(EtwConsumerConfig cfg);
    ~EtwConsumer();

    void start();
    void stop() noexcept;

    // Flush the circular buffer to a file. Safe to call from the
    // unhandled-exception filter — uses only Win32 file APIs.
    bool snapshot(const std::wstring& output_path) noexcept;

private:
    void trace_thread();

    EtwConsumerConfig cfg_;
    TRACEHANDLE       session_handle_  = INVALID_PROCESSTRACE_HANDLE;
    TRACEHANDLE       consumer_handle_ = INVALID_PROCESSTRACE_HANDLE;
    std::thread       trace_thread_;
    std::atomic<bool> running_{ false };
    HANDLE            stop_event_ = nullptr;
};

} // namespace wcd
