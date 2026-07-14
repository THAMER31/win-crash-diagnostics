# win-crash-diagnostics

Production-grade Windows crash diagnostics: structured exception handling,
minidump generation, and ETW-based fault correlation — built to actually
work in a shipping product, not just in a sample.

No third-party dependencies. No crash-reporting SaaS. Just the Windows SDK,
DbgHelp, and the standard library.

---

## Why this exists

Every Windows application eventually crashes in production in a way that
can't be reproduced locally. The usual response is to ship with a generic
`SetUnhandledExceptionFilter` that writes a `.dmp` file and calls it a day.
That's fine until you're staring at a minidump with no heap, no stack locals,
and no idea which ETW event fired 200ms before the fault.

This toolkit is the alternative I put together after hitting that wall. It's
four modules that each solve one piece of the problem and compose cleanly:

| Module | What it's for | The non-obvious part |
|---|---|---|
| [`seh_handler`](include/seh_handler.h) | Install and chain unhandled-exception filters safely | Preserves the previous filter; avoids the re-entrancy trap when the handler itself faults |
| [`minidump_writer`](include/minidump_writer.h) | Write typed minidumps synchronously from the faulting thread | Calls `MiniDumpWriteDump` on a separate heap to avoid corrupting the dump when the default heap is the problem |
| [`etw_consumer`](include/etw_consumer.h) | Open and drain an ETW real-time session | Handles the `ProcessTrace` blocking contract and shuts down cleanly without leaving orphaned sessions |
| [`fault_reporter`](include/fault_reporter.h) | Tie the three above into a single registration call | Captures the ETW circular buffer at fault time so you get pre-crash context alongside the dump |

---

## What the output looks like

When a fault fires, you get two files in the configured output directory:

```
crash_20260714_183042_pid4721.dmp      ← full minidump, debuggable in WinDbg
crash_20260714_183042_pid4721.etl      ← ETW events from the last N seconds
```

Open the `.dmp` in WinDbg with `.ecxr` to set context to the exception record,
then correlate with the `.etl` in Windows Performance Analyzer or `tracerpt`
to see what the system was doing before the fault. That combination usually
closes the gap between "we have a crash" and "we know what caused it" in one
iteration instead of three.

---

## Building

Requires the Windows SDK (10.0.19041.0 or later), `DbgHelp.lib`, and a
C++17 compiler. The ETW consumer requires `tdh.lib` for schema-aware
decoding.

**CMake:**
```cmd
cmake -B build -S .
cmake --build build --config Release
.\build\Release\wcd_demo.exe
```

**MSVC command line:**
```cmd
cl /EHsc /std:c++17 /I include ^
   src\seh_handler.cpp src\minidump_writer.cpp ^
   src\etw_consumer.cpp src\fault_reporter.cpp src\main.cpp ^
   /link dbghelp.lib tdh.lib advapi32.lib /out:wcd_demo.exe
```

Run elevated if you want to consume kernel ETW providers (optional — the
fault reporter works without it, you just get user-mode events only).

---

## Usage

```cpp
#include "fault_reporter.h"

int main() {
    wcd::FaultReporterConfig cfg;
    cfg.output_dir    = L"C:\\Logs\\MyApp\\Crashes";
    cfg.dump_type     = wcd::DumpType::WithHeap;
    cfg.etw_window_s  = 30;   // keep the last 30 seconds of ETW events
    cfg.etw_providers = {
        wcd::KnownProvider::DotNet,
        wcd::KnownProvider::Win32k,
    };

    wcd::FaultReporter reporter(cfg);
    reporter.install();   // replaces and chains any existing filter

    // ... rest of your application ...
}
```

The `FaultReporter` destructor restores the previous exception filter, so it
composes correctly whether you're in a DLL, a COM server, or a process that
has its own handler installed earlier.

---

## Design constraints worth knowing

**Single-heap minidumps.** `MiniDumpWriteDump` internally allocates. If the
default process heap is corrupt — which it often is when you reach the
unhandled-exception filter — that allocation can corrupt the dump you're
trying to write, or deadlock. `minidump_writer` creates an isolated heap at
startup with `HeapCreate` and uses `MINIDUMP_CALLBACK_INFORMATION` to route
internal allocations there.

**Re-entrancy.** If the handler itself faults (e.g., the output path is on a
network share that's gone), `SetUnhandledExceptionFilter` will be called
again. `seh_handler` tracks a flag in a TEB slot to detect this and fall
through to the previous filter rather than looping.

**ETW session lifetime.** `ProcessTrace` blocks the calling thread until the
session is closed. The consumer runs `ProcessTrace` on a dedicated thread
and signals a completion event before the main thread joins it. This avoids
the common mistake of calling `CloseTrace` from the same thread that's
blocked in `ProcessTrace`.

**No CRT dependency in the handler path.** The SEH filter and minidump writer
use only Win32 and DbgHelp APIs — no `std::string`, no allocators that might
be in a broken state at fault time. The ETW consumer is only active before
the fault.

---

## Relationship to windows-systems-toolkit

[`windows-systems-toolkit`](https://github.com/THAMER31/windows-systems-toolkit)
covers process management, IPC, thread pools, and service control — the
primitives you reach for while building a tool. This repo covers what happens
when that tool goes wrong in production. They're complementary: the toolkit
gives you the building blocks; the diagnostics layer gives you visibility
when the blocks break.

---

## License

MIT — see [LICENSE](LICENSE).
