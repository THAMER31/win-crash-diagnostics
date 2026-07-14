#include "etw_consumer.h"
#include <evntrace.h>
#include <tdh.h>
#include <objbase.h>
#include <cassert>
#include <vector>

#pragma comment(lib, "tdh.lib")
#pragma comment(lib, "advapi32.lib")
#pragma comment(lib, "ole32.lib")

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

    const ULONG name_size  = static_cast<ULONG>((cfg_.session_name.size() + 1) * sizeof(wchar_t));
    const ULONG props_size = sizeof(EVENT_TRACE_PROPERTIES) + name_size;

    std::vector<BYTE> buf(props_size, 0);
    auto* props = reinterpret_cast<EVENT_TRACE_PROPERTIES*>(buf.data());

    auto fill_props = [&]() {
        ZeroMemory(buf.data(), props_size);
        props->Wnode.BufferSize    = props_size;
        props->Wnode.Flags         = WNODE_FLAG_TRACED_GUID;
        props->Wnode.ClientContext  = 1;
        CoCreateGuid(&props->Wnode.Guid);
        props->LogFileMode         = EVENT_TRACE_REAL_TIME_MODE;
        props->BufferSize          = cfg_.buffer_size_kb;
        props->MinimumBuffers      = cfg_.min_buffers;
        props->MaximumBuffers      = cfg_.max_buffers;
        props->LoggerNameOffset    = sizeof(EVENT_TRACE_PROPERTIES);
    };

    fill_props();
    ControlTraceW(0, cfg_.session_name.c_str(), props, EVENT_TRACE_CONTROL_STOP);

    fill_props();
    ULONG err = StartTraceW(&session_handle_, cfg_.session_name.c_str(), props);
    if (err != ERROR_SUCCESS && err != ERROR_ALREADY_EXISTS) {
        running_ = false;
        return;
    }

    for (const GUID& guid : cfg_.providers) {
        EnableTraceEx2(session_handle_, &guid,
                       EVENT_CONTROL_CODE_ENABLE_PROVIDER,
                       TRACE_LEVEL_VERBOSE, 0, 0, 0, nullptr);
    }

    EVENT_TRACE_LOGFILEW logfile{};
    logfile.LoggerName       = const_cast<wchar_t*>(cfg_.session_name.c_str());
    logfile.ProcessTraceMode = PROCESS_TRACE_MODE_REAL_TIME | PROCESS_TRACE_MODE_EVENT_RECORD;
    logfile.EventRecordCallback = [](PEVENT_RECORD) {};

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
        const ULONG n = static_cast<ULONG>((cfg_.session_name.size() + 1) * sizeof(wchar_t));
        const ULONG sz = sizeof(EVENT_TRACE_PROPERTIES) + n;
        std::vector<BYTE> b(sz, 0);
        auto* p = reinterpret_cast<EVENT_TRACE_PROPERTIES*>(b.data());
        p->Wnode.BufferSize  = sz;
        p->LoggerNameOffset  = sizeof(EVENT_TRACE_PROPERTIES);
        ControlTraceW(session_handle_, nullptr, p, EVENT_TRACE_CONTROL_STOP);
        session_handle_ = INVALID_PROCESSTRACE_HANDLE;
    }
}

bool EtwConsumer::snapshot(const std::wstring& output_path) noexcept {
    if (session_handle_ == INVALID_PROCESSTRACE_HANDLE) return false;

    const ULONG name_size = static_cast<ULONG>((cfg_.session_name.size() + 1) * sizeof(wchar_t));
    const ULONG path_size = static_cast<ULONG>((output_path.size() + 1) * sizeof(wchar_t));
    const ULONG props_size = sizeof(EVENT_TRACE_PROPERTIES) + name_size + path_size;

    std::vector<BYTE> buf(props_size, 0);
    auto* props = reinterpret_cast<EVENT_TRACE_PROPERTIES*>(buf.data());
    props->Wnode.BufferSize  = props_size;
    props->LoggerNameOffset  = sizeof(EVENT_TRACE_PROPERTIES);
    props->LogFileNameOffset = sizeof(EVENT_TRACE_PROPERTIES) + name_size;

    wchar_t* path_dst = reinterpret_cast<wchar_t*>(buf.data() + props->LogFileNameOffset);
    wcscpy_s(path_dst, output_path.size() + 1, output_path.c_str());

    ULONG err = ControlTraceW(session_handle_, nullptr, props, EVENT_TRACE_CONTROL_FLUSH);
    return err == ERROR_SUCCESS;
}

void EtwConsumer::trace_thread() {
    if (consumer_handle_ == INVALID_PROCESSTRACE_HANDLE) return;
    ProcessTrace(&consumer_handle_, 1, nullptr, nullptr);
}

} // namespace wcd
