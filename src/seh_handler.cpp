#include "seh_handler.h"
#include <cassert>

namespace wcd {

// We can't use a std::mutex here — the handler might be called when locks
// are in an undefined state. A TLS flag is lock-free and per-thread.
DWORD SehHandler::tls_slot_ = TLS_OUT_OF_INDEXES;

// One SehHandler instance at a time. We use a global pointer rather than
// a closure so the filter function itself has no CRT dependency.
static SehHandler* g_active_handler = nullptr;

SehHandler::SehHandler(ExceptionCallback cb)
    : callback_(std::move(cb)), previous_(nullptr)
{
    if (tls_slot_ == TLS_OUT_OF_INDEXES) {
        tls_slot_ = TlsAlloc();
        assert(tls_slot_ != TLS_OUT_OF_INDEXES);
    }
}

SehHandler::~SehHandler() {
    if (previous_) {
        SetUnhandledExceptionFilter(previous_);
        g_active_handler = nullptr;
    }
}

void SehHandler::install() {
    g_active_handler = this;
    previous_ = SetUnhandledExceptionFilter(&SehHandler::filter);
}

// static
LONG WINAPI SehHandler::filter(EXCEPTION_POINTERS* ep) {
    // Re-entrancy guard: if we're already in the handler on this thread,
    // fall through to the previous filter immediately.
    if (TlsGetValue(tls_slot_)) {
        if (g_active_handler && g_active_handler->previous_)
            return g_active_handler->previous_(ep);
        return EXCEPTION_CONTINUE_SEARCH;
    }

    TlsSetValue(tls_slot_, reinterpret_cast<LPVOID>(1));

    if (g_active_handler && g_active_handler->callback_) {
        g_active_handler->callback_(ep);
    }

    TlsSetValue(tls_slot_, nullptr);

    // Always chain: we're a diagnostic layer, not a recovery layer.
    if (g_active_handler && g_active_handler->previous_)
        return g_active_handler->previous_(ep);

    return EXCEPTION_CONTINUE_SEARCH;
}

} // namespace wcd
