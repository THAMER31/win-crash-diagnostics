#pragma once
#include "seh_handler.h"
#include "minidump_writer.h"
#include "etw_consumer.h"
#include <string>
#include <vector>
#include <memory>

namespace wcd {

struct FaultReporterConfig {
    // Directory where .dmp and .etl files will be written.
    // Created on install() if it doesn't exist.
    std::wstring       output_dir;

    // Minidump fidelity.
    DumpType           dump_type    = DumpType::WithLocals;

    // Seconds of ETW history to preserve in the circular buffer.
    // Larger values consume more memory; 30s is a reasonable default.
    ULONG              etw_window_s = 30;

    // ETW providers to subscribe to.
    // Empty = user-mode events only (no kernel provider needed).
    std::vector<GUID>  etw_providers;
};

// Coordinates SehHandler, MinidumpWriter, and EtwConsumer into a single
// registration call.
//
// install() starts the ETW session and installs the unhandled-exception
// filter. On a fault, the filter calls MinidumpWriter::write() and
// EtwConsumer::snapshot() before falling through to the previous filter.
//
// uninstall() (called automatically on destruction) stops the ETW session
// and restores the previous exception filter.
//
// The typical usage is:
//
//   wcd::FaultReporter reporter(cfg);
//   reporter.install();
//   // ... rest of main ...
//   // reporter.uninstall() called automatically on scope exit
class FaultReporter {
public:
    explicit FaultReporter(FaultReporterConfig cfg);
    ~FaultReporter();

    void install();
    void uninstall() noexcept;

    FaultReporter(const FaultReporter&) = delete;
    FaultReporter& operator=(const FaultReporter&) = delete;

private:
    FaultReporterConfig             cfg_;
    std::unique_ptr<MinidumpWriter> dump_writer_;
    std::unique_ptr<EtwConsumer>    etw_consumer_;
    std::unique_ptr<SehHandler>     seh_handler_;
    bool                            installed_ = false;
};

} // namespace wcd
