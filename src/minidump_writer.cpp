#include "minidump_writer.h"
#include <dbghelp.h>
#include <shlwapi.h>
#include <ctime>
#include <cassert>

#pragma comment(lib, "dbghelp.lib")
#pragma comment(lib, "shlwapi.lib")

namespace wcd {

static MINIDUMP_TYPE to_minidump_type(DumpType t) {
    switch (t) {
    case DumpType::Minimal:
        return MiniDumpNormal;
    case DumpType::WithLocals:
        return static_cast<MINIDUMP_TYPE>(
            MiniDumpWithIndirectlyReferencedMemory |
            MiniDumpWithDataSegs);
    case DumpType::WithHeap:
        return static_cast<MINIDUMP_TYPE>(
            MiniDumpWithFullMemory |
            MiniDumpWithHandleData |
            MiniDumpWithFullMemoryInfo |
            MiniDumpWithThreadInfo);
    }
    return MiniDumpNormal;
}

MinidumpWriter::MinidumpWriter(MinidumpWriterConfig cfg)
    : cfg_(std::move(cfg))
    , dump_type_(to_minidump_type(cfg_.type))
{
    // Allocate the isolated heap now, not at fault time.
    isolated_heap_ = HeapCreate(0, 4 * 1024 * 1024, 0); // 4 MB initial
    assert(isolated_heap_ != nullptr);
}

MinidumpWriter::~MinidumpWriter() {
    if (isolated_heap_) {
        HeapDestroy(isolated_heap_);
    }
}

std::wstring MinidumpWriter::write(EXCEPTION_POINTERS* ep) noexcept {
    // Build a timestamped filename without std::string or CRT formatting.
    SYSTEMTIME st{};
    GetLocalTime(&st);

    wchar_t path[MAX_PATH]{};
    DWORD pid = GetCurrentProcessId();

    // Use wsprintfW — no CRT, no heap, no exceptions.
    wsprintfW(path, L"%s\\crash_%04d%02d%02d_%02d%02d%02d_pid%lu.dmp",
        cfg_.output_dir.c_str(),
        st.wYear, st.wMonth, st.wDay,
        st.wHour, st.wMinute, st.wSecond,
        pid);

    HANDLE hFile = CreateFileW(
        path,
        GENERIC_WRITE,
        0,               // no sharing — we own this file
        nullptr,
        CREATE_ALWAYS,
        FILE_ATTRIBUTE_NORMAL,
        nullptr);

    if (hFile == INVALID_HANDLE_VALUE)
        return {};

    MINIDUMP_EXCEPTION_INFORMATION mei{};
    mei.ThreadId          = GetCurrentThreadId();
    mei.ExceptionPointers = ep;
    mei.ClientPointers    = FALSE;

    MINIDUMP_CALLBACK_INFORMATION mci{};
    mci.CallbackRoutine = &MinidumpWriter::alloc_callback;
    mci.CallbackParam   = isolated_heap_;

    BOOL ok = MiniDumpWriteDump(
        GetCurrentProcess(),
        pid,
        hFile,
        dump_type_,
        &mei,
        nullptr,   // no user streams
        &mci);

    CloseHandle(hFile);

    if (!ok) {
        DeleteFileW(path);
        return {};
    }

    return path;
}

// static
BOOL CALLBACK MinidumpWriter::alloc_callback(
    PVOID  user_data,
    ULONG  req_type,
    PVOID* alloc_buf,
    PULONG alloc_size)
{
    HANDLE heap = static_cast<HANDLE>(user_data);

    switch (req_type) {
    case MINIDUMP_CALLBACK_TYPE::MemoryCallback:
        // Not an allocation request — nothing to do.
        return TRUE;

    default:
        // For allocation requests, route through the isolated heap.
        if (alloc_buf && alloc_size && *alloc_size > 0) {
            *alloc_buf = HeapAlloc(heap, 0, *alloc_size);
            return *alloc_buf != nullptr;
        }
        return FALSE;
    }
}

} // namespace wcd
