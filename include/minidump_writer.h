#pragma once
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <dbghelp.h>
#include <string>

namespace wcd {

enum class DumpType {
    // MINIDUMP_TYPE combinations ordered by size / fidelity trade-off.
    Minimal,        // Thread stacks + exception record only. Smallest.
    WithLocals,     // + referenced memory, makes locals visible in WinDbg.
    WithHeap,       // + full heap. Largest; needed for heap-corruption bugs.
};

struct MinidumpWriterConfig {
    std::wstring output_dir;
    DumpType     type = DumpType::WithLocals;
};

// Writes a minidump to output_dir synchronously on the calling thread.
//
// Uses an isolated heap (created at construction) for all internal
// DbgHelp allocations. This keeps the dump coherent if the default
// process heap is corrupt at the time of the fault.
//
// Thread safety: safe to call from the unhandled-exception filter.
// Does not acquire any user-visible locks.
class MinidumpWriter {
public:
    explicit MinidumpWriter(MinidumpWriterConfig cfg);
    ~MinidumpWriter();

    // Write a dump for the current process using the given exception pointers.
    // Returns the path of the written file, or an empty string on failure.
    // Must not throw — called from the exception filter.
    std::wstring write(EXCEPTION_POINTERS* ep) noexcept;

private:
    static BOOL CALLBACK alloc_callback(
        PVOID           user_data,
        ULONG           req_type,
        PVOID*          alloc_buf,
        PULONG          alloc_size
    );

    MinidumpWriterConfig cfg_;
    HANDLE               isolated_heap_ = nullptr;
    MINIDUMP_TYPE        dump_type_;
};

} // namespace wcd
