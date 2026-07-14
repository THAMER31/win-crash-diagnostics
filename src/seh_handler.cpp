#include "seh_handler.h"
#include <cassert>

namespace wcd {

DWORD SehHandler::tls_slot_ = TLS_OUT_OF_INDEXES;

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
    if (TlsGetValue(tls_slot_)) {
        if (g_active_handler && g_active_handler->previous_)
            return g_active_handler->previous_(ep);
        return EXCEPTION_CONTINUE_SEARCH;
    }

    TlsSetValue(tls_slot_, reinterpret_cast<LPVOID>(1));

    if (g_active_handler && g_active_handler->callback_)
        g_active_handler->callback_(ep);

    TlsSetValue(tls_slot_, nullptr);

    if (g_active_handler && g_active_handler->previous_)
        return g_active_handler->previous_(ep);

    return EXCEPTION_CONTINUE_SEARCH;
}

} // namespace wcd
