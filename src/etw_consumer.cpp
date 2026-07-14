#include "etw_consumer.h"
#include <evntrace.h>
#include <tdh.h>
#include <cassert>
#include <vector>

#pragma comment(lib, "tdh.lib")
#pragma comment(lib, "advapi32.lib")

namespace wcd {

EtwConsumer::EtwConsumer(EtwConsumerConfig cfg)
    : cfg_(std::move(cfg))
{
    stop_event_ = CreateEventW(nullptr, TRUE, FALSE, nullptr);
    assert(stop_event_ != nullptr);
}

EtwConsumer::~EtwConsumer() {
    stop();
    if (stop_event_) CloseHandle(stop_event_);
}

void EtwConsumer::start() {
    if (running_.exchange(true)) return;

    // Allocate and fill the EVENT_TRACE_PROPERTIES structure.
    // The session name must be appended immediately after the struct.
    const ULONG name_size = static_cast<ULONG>(
        (cfg_.session_name.size() + 1) * sizeof(wchar_t));
    const ULONG props_size = sizeof(EVENT_TRACE_PROPERTIES) + name_size;

    std::vector<BYTE> buf(props_size, 0);
    auto* props = reinterpret_cast<EVENT_TRACE_PROPERTIES*>(buf.data());

    props->Wnode.BufferSize    = props_size;
    props->Wnode.Flags         = WNODE_FLAG_TRACED_GUID;
    props->Wnode.ClientContext = 1; // QPC timestamps
    CoCreateGuid(&props->Wnode.Guid);

    props->LogFileMode    = EVENT_TRACE_REAL_TIME_MODE;
    props->BufferSize     = cfg_.buffer_size_kb;
    props->MinimumBuffers = cfg_.min_buffers;
    props->MaximumBuffers = cfg_.max_buffers;
    props->LoggerNameOffset = sizeof(EVENT_TRACE_PROPERTIES);

    // Stop any stale session with the same name.
    ControlTraceW(0, cfg_.session_name.c_str(), props, EVENT_TRACE_CONTROL_STOP);

    // Reset after ControlTrace modified the struct.
    std::fill(buf.begin(), buf.end(), 0);
    props->Wnode.BufferSize     = props_size;
    props->Wnode.Flags          = WNODE_FLAG_TRACED_GUID;
    props->Wnode.ClientContext  = 1;
    CoCreateGuid(&props->Wnode.Guid);
    props->LogFileMode          = EVENT_TRACE_REAL_TIME_MODE;
    props->BufferSize           = cfg_.buffer_size_kb;
    props->MinimumBuffers       = cfg_.min_buffers;
    props->MaximumBuffers       = cfg_.max_buffers;
    props->LoggerNameOffset     = sizeof(EVENT_TRACE_PROPERTIES);

    ULONG err = StartTraceW(&session_handle_,
                             cfg_.session_name.c_str(),
                             props);
    if (err != ERROR_SUCCESS && err != ERROR_ALREADY_EXISTS) {
        running_ = false;
        return;
    }

    // Enable requested providers.
    for (const auto& guid : cfg_.etw_providers) {
        EnableTraceEx2(session_handle_, &guid,
                       EVENT_CONTROL_CODE_ENABLE_PROVIDER,
                       TRACE_LEVEL_VERBOSE, 0, 0, 0, nullptr);
    }

    // Open the consumer handle for the real-time session.
    EVENT_TRACE_LOGFILEW logfile{};
    logfile.LoggerName          = const_cast<wchar_t*>(cfg_.session_name.c_str());
    logfile.ProcessTraceMode    = PROCESS_TRACE_MODE_REAL_TIME |
                                   PROCESS_TRACE_MODE_EVENT_RECORD;
    logfile.EventRecordCallback = [](PEVENT_RECORD) { /* consume silently */ };

    consumer_handle_ = OpenTraceW(&logfile);

    trace_thread_ = std::thread(&EtwConsumer::trace_thread, this);
}

void EtwConsumer::stop() noexcept {
    if (!running_.exchange(false)) return;

    SetEvent(stop_event_);

    if (consumer_handle_ != INVALID_PROCESSTRACE_HANDLE) {
        CloseTrace(consumer_handle_);
        consumer_handle_ = INVALID_PROCESSTRACE_HANDLE;
    }

    if (trace_thread_.joinable())
        trace_thread_.join();

    if (session_handle_ != INVALID_PROCESSTRACE_HANDLE) {
        const ULONG name_size = static_cast<ULONG>(
            (cfg_.session_name.size() + 1) * sizeof(wchar_t));
        const ULONG props_size = sizeof(EVENT_TRACE_PROPERTIES) + name_size;
        std::vector<BYTE> buf(props_size, 0);
        auto* props = reinterpret_cast<EVENT_TRACE_PROPERTIES*>(buf.data());
        props->Wnode.BufferSize  = props_size;
        props->LoggerNameOffset  = sizeof(EVENT_TRACE_PROPERTIES);
        ControlTraceW(session_handle_, nullptr, props,
                      EVENT_TRACE_CONTROL_STOP);
        session_handle_ = INVALID_PROCESSTRACE_HANDLE;
    }
}

bool EtwConsumer::snapshot(const std::wstring& output_path) noexcept {
    if (session_handle_ == INVALID_PROCESSTRACE_HANDLE) return false;

    const ULONG name_size = static_cast<ULONG>(
        (cfg_.session_name.size() + 1) * sizeof(wchar_t));
    const ULONG path_size = static_cast<ULONG>(
        (output_path.size() + 1) * sizeof(wchar_t));
    const ULONG props_size = sizeof(EVENT_TRACE_PROPERTIES)
                           + name_size + path_size;

    std::vector<BYTE> buf(props_size, 0);
    auto* props = reinterpret_cast<EVENT_TRACE_PROPERTIES*>(buf.data());
    props->Wnode.BufferSize  = props_size;
    props->LoggerNameOffset  = sizeof(EVENT_TRACE_PROPERTIES);
    props->LogFileNameOffset = sizeof(EVENT_TRACE_PROPERTIES) + name_size;

    // Copy the output path into the trailing region.
    wchar_t* path_dst = reinterpret_cast<wchar_t*>(
        buf.data() + props->LogFileNameOffset);
    wcscpy_s(path_dst, output_path.size() + 1, output_path.c_str());

    ULONG err = ControlTraceW(session_handle_, nullptr, props,
                               EVENT_TRACE_CONTROL_FLUSH);
    return err == ERROR_SUCCESS;
}

void EtwConsumer::trace_thread() {
    if (consumer_handle_ == INVALID_PROCESSTRACE_HANDLE) return;
    // ProcessTrace blocks until CloseTrace is called on consumer_handle_.
    ProcessTrace(&consumer_handle_, 1, nullptr, nullptr);
}

} // namespace wcd
