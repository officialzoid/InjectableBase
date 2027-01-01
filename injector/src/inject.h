#pragma once

#include <windows.h>

enum class Status : DWORD {
    Injected = 1,
    AlreadyInjected,
    NotFound,
    Failed
};

Status Inject();
