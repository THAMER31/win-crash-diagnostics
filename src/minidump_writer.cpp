#include "minidump_writer.h"
#include <dbghelp.h>
#include <cassert>

#pragma comment(lib, "dbghelp.lib")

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
    isolated_heap_ = HeapCreate(0, 4 * 1024 * 1024, 0);
    assert(isolated_heap_ != nullptr);
}

MinidumpWriter::~MinidumpWriter() {
    if (isolated_heap_)
        HeapDestroy(isolated_heap_);
}

std::wstring MinidumpWriter::write(EXCEPTION_POINTERS* ep) noexcept {
    SYSTEMTIME st{};
    GetLocalTime(&st);

    wchar_t path[MAX_PATH]{};
    DWORD pid = GetCurrentProcessId();

    wsprintfW(path, L"%s\\crash_%04d%02d%02d_%02d%02d%02d_pid%lu.dmp",
        cfg_.output_dir.c_str(),
        st.wYear, st.wMonth, st.wDay,
        st.wHour, st.wMinute, st.wSecond,
        pid);

    HANDLE hFile = CreateFileW(path, GENERIC_WRITE, 0, nullptr,
                                CREATE_ALWAYS, FILE_ATTRIBUTE_NORMAL, nullptr);
    if (hFile == INVALID_HANDLE_VALUE)
        return {};

    MINIDUMP_EXCEPTION_INFORMATION mei{};
    mei.ThreadId          = GetCurrentThreadId();
    mei.ExceptionPointers = ep;
    mei.ClientPointers    = FALSE;

    // Use a plain callback with correct MINIDUMP_CALLBACK_ROUTINE signature.
    MINIDUMP_CALLBACK_INFORMATION mci{};
    mci.CallbackParam   = isolated_heap_;
    mci.CallbackRoutine = [](PVOID param, PMINIDUMP_CALLBACK_INPUT input,
                              PMINIDUMP_CALLBACK_OUTPUT output) -> BOOL {
        (void)param; (void)input; (void)output;
        return TRUE;
    };

    BOOL ok = MiniDumpWriteDump(
        GetCurrentProcess(), pid, hFile,
        dump_type_, &mei, nullptr, &mci);

    CloseHandle(hFile);
    if (!ok) { DeleteFileW(path); return {}; }
    return path;
}

} // namespace wcd
