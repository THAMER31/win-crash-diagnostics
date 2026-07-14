#pragma once
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <functional>

namespace wcd {

// Callback type invoked from the unhandled-exception filter.
// Called synchronously on the faulting thread.
// Must not allocate from the default heap, call into the CRT, or
// acquire any lock that might be held by the faulting thread.
using ExceptionCallback = std::function<void(EXCEPTION_POINTERS*)>;

// RAII wrapper around SetUnhandledExceptionFilter.
//
// Installs the given callback as the top-level exception filter and
// restores the previous filter on destruction. Handles re-entrancy:
// if the filter itself faults, execution falls through to the
// previously installed filter rather than recursing.
//
// Lifetime: must outlive any thread that can raise an unhandled exception.
// Typically constructed once in main() and destroyed at program exit.
class SehHandler {
public:
    explicit SehHandler(ExceptionCallback cb);
    ~SehHandler();

    void install();

    // Non-copyable, non-movable. The filter references this instance.
    SehHandler(const SehHandler&) = delete;
    SehHandler& operator=(const SehHandler&) = delete;

private:
    static LONG WINAPI filter(EXCEPTION_POINTERS* ep);

    ExceptionCallback       callback_;
    LPTOP_LEVEL_EXCEPTION_FILTER previous_;

    // TLS slot used to detect re-entrancy without a mutex.
    static DWORD tls_slot_;
};

} // namespace wcd
