#include "fault_reporter.h"
#include <cstdio>

// Deliberately triggers an access violation so the demo produces a real dump.
// Not called unless the user passes --crash on the command line.
static void simulate_crash() {
    volatile int* p = nullptr;
    *p = 42;  // access violation
}

int main(int argc, char* argv[]) {
    wcd::FaultReporterConfig cfg;
    cfg.output_dir   = L"C:\\Temp\\wcd_demo_crashes";
    cfg.dump_type    = wcd::DumpType::WithLocals;
    cfg.etw_window_s = 30;
    cfg.etw_providers = {
        wcd::KnownProvider::KernelProcess,
    };

    wcd::FaultReporter reporter(cfg);
    reporter.install();

    printf("wcd_demo: fault reporter installed.\n");
    printf("  Output : C:\\Temp\\wcd_demo_crashes\\\n");
    printf("  Dump   : WithLocals\n");
    printf("  ETW    : 30-second window, KernelProcess provider\n\n");

    if (argc > 1 && strcmp(argv[1], "--crash") == 0) {
        printf("Simulating access violation...\n");
        simulate_crash();
    } else {
        printf("Run with --crash to trigger a demo fault and write a dump.\n");
    }

    printf("Exiting cleanly.\n");
    return 0;
}
