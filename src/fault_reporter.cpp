#include "fault_reporter.h"
#include <cassert>

namespace wcd {

FaultReporter::FaultReporter(FaultReporterConfig cfg)
    : cfg_(std::move(cfg)) {}

FaultReporter::~FaultReporter() {
    uninstall();
}

void FaultReporter::install() {
    assert(!installed_);

    // Create the output directory if it doesn't exist.
    CreateDirectoryW(cfg_.output_dir.c_str(), nullptr);

    // Construct the minidump writer.
    MinidumpWriterConfig dump_cfg;
    dump_cfg.output_dir = cfg_.output_dir;
    dump_cfg.type       = cfg_.dump_type;
    dump_writer_ = std::make_unique<MinidumpWriter>(std::move(dump_cfg));

    // Construct and start the ETW consumer.
    EtwConsumerConfig etw_cfg;
    etw_cfg.providers   = cfg_.etw_providers;
    etw_cfg.max_buffers = static_cast<ULONG>(
        (cfg_.etw_window_s * 1000 + 255) / 256);  // rough sizing
    etw_consumer_ = std::make_unique<EtwConsumer>(std::move(etw_cfg));
    etw_consumer_->start();

    // Capture pointers for the lambda (avoids capturing `this`,
    // which would be unsafe if FaultReporter moves after install).
    MinidumpWriter* dw  = dump_writer_.get();
    EtwConsumer*    etw = etw_consumer_.get();
    std::wstring    dir = cfg_.output_dir;

    auto handler = [dw, etw, dir](EXCEPTION_POINTERS* ep) {
        // Write the minidump.
        std::wstring dump_path = dw->write(ep);

        // Snapshot the ETW buffer next to the dump.
        if (!dump_path.empty() && etw) {
            // Replace .dmp extension with .etl.
            std::wstring etl_path = dump_path;
            auto ext = etl_path.rfind(L".dmp");
            if (ext != std::wstring::npos)
                etl_path.replace(ext, 4, L".etl");
            etw->snapshot(etl_path);
        }
    };

    seh_handler_ = std::make_unique<SehHandler>(std::move(handler));
    seh_handler_->install();

    installed_ = true;
}

void FaultReporter::uninstall() noexcept {
    if (!installed_) return;
    installed_ = false;

    // Destroy in reverse order of construction.
    seh_handler_.reset();
    etw_consumer_.reset();   // stop() called in destructor
    dump_writer_.reset();
}

} // namespace wcd
