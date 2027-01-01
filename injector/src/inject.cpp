#include "inject.h"
#include <tlhelp32.h>
#include <string>

namespace {

struct Handle {
    HANDLE value;
    ~Handle() { if (value && value != INVALID_HANDLE_VALUE) CloseHandle(value); }
};

BYTE* FindModule(DWORD pid, const wchar_t* name) {
    HANDLE snapshot;
    do {
        snapshot = CreateToolhelp32Snapshot(TH32CS_SNAPMODULE | TH32CS_SNAPMODULE32, pid);
    } while (snapshot == INVALID_HANDLE_VALUE && GetLastError() == ERROR_BAD_LENGTH);

    Handle guard{snapshot};
    MODULEENTRY32W entry = {};
    entry.dwSize = sizeof(entry);
    for (BOOL ok = Module32FirstW(snapshot, &entry); ok; ok = Module32NextW(snapshot, &entry)) {
        if (_wcsicmp(entry.szModule, name) == 0) return entry.modBaseAddr;
    }
    return nullptr;
}

BOOL CALLBACK MatchMinecraft(HWND hwnd, LPARAM result) {
    wchar_t title[64] = {};
    GetWindowTextW(hwnd, title, 64);
    if (!IsWindowVisible(hwnd) || wcsncmp(title, L"Minecraft", 9) != 0) return TRUE;

    DWORD pid = 0;
    GetWindowThreadProcessId(hwnd, &pid);
    if (!FindModule(pid, L"jvm.dll")) return TRUE;

    *reinterpret_cast<DWORD*>(result) = pid;
    return FALSE;
}

bool Extract(int id, const std::wstring& path) {
    HRSRC resource = FindResourceW(nullptr, MAKEINTRESOURCEW(id), MAKEINTRESOURCEW(10));
    HGLOBAL memory = resource ? LoadResource(nullptr, resource) : nullptr;
    if (!memory) return false;

    Handle file{CreateFileW(path.c_str(), GENERIC_WRITE, 0, nullptr, CREATE_ALWAYS, FILE_ATTRIBUTE_NORMAL, nullptr)};
    const DWORD size = SizeofResource(nullptr, resource);
    DWORD written = 0;
    return file.value != INVALID_HANDLE_VALUE &&
           WriteFile(file.value, LockResource(memory), size, &written, nullptr) && written == size;
}

std::wstring PrepareFolder() {
    wchar_t temp[MAX_PATH] = {};
    GetTempPathW(MAX_PATH, temp);
    const std::wstring folder = std::wstring(temp) + L"frog\\";
    CreateDirectoryW(folder.c_str(), nullptr);

    WIN32_FIND_DATAW data;
    HANDLE find = FindFirstFileW((folder + L"frog-*").c_str(), &data);
    if (find != INVALID_HANDLE_VALUE) {
        do DeleteFileW((folder + data.cFileName).c_str());
        while (FindNextFileW(find, &data));
        FindClose(find);
    }
    return folder;
}

bool RunRemote(HANDLE process, const void* function, void* argument, DWORD& result) {
    Handle thread{CreateRemoteThread(process, nullptr, 0,
                                     reinterpret_cast<LPTHREAD_START_ROUTINE>(const_cast<void*>(function)),
                                     argument, 0, nullptr)};
    return thread.value && WaitForSingleObject(thread.value, 15000) == WAIT_OBJECT_0 &&
           GetExitCodeThread(thread.value, &result);
}

const void* KernelFunction(const char* name) {
    return reinterpret_cast<const void*>(GetProcAddress(GetModuleHandleW(L"kernel32.dll"), name));
}

size_t StartOffset(const std::wstring& dll) {
    HMODULE local = LoadLibraryExW(dll.c_str(), nullptr, DONT_RESOLVE_DLL_REFERENCES);
    if (!local) return 0;
    const auto start = reinterpret_cast<BYTE*>(reinterpret_cast<void*>(GetProcAddress(local, "Start")));
    const size_t offset = start ? start - reinterpret_cast<BYTE*>(local) : 0;
    FreeLibrary(local);
    return offset;
}

}

Status Inject() {
    DWORD pid = 0;
    EnumWindows(MatchMinecraft, reinterpret_cast<LPARAM>(&pid));
    if (!pid) return Status::NotFound;

    const std::wstring folder = PrepareFolder();
    const std::wstring name = L"frog-" + std::to_wstring(GetTickCount64());
    const std::wstring dll = folder + name + L".dll";
    if (!Extract(102, dll) || !Extract(103, folder + name + L".jar")) return Status::Failed;

    const size_t offset = StartOffset(dll);
    Handle process{OpenProcess(PROCESS_CREATE_THREAD | PROCESS_QUERY_INFORMATION | PROCESS_VM_OPERATION |
                               PROCESS_VM_WRITE | PROCESS_VM_READ, FALSE, pid)};
    if (!offset || !process.value) return Status::Failed;

    const size_t bytes = (dll.size() + 1) * sizeof(wchar_t);
    void* remote = VirtualAllocEx(process.value, nullptr, bytes, MEM_COMMIT | MEM_RESERVE, PAGE_READWRITE);
    DWORD result = 0;
    if (!remote || !WriteProcessMemory(process.value, remote, dll.c_str(), bytes, nullptr) ||
        !RunRemote(process.value, KernelFunction("LoadLibraryW"), remote, result)) {
        return Status::Failed;
    }
    VirtualFreeEx(process.value, remote, 0, MEM_RELEASE);

    BYTE* base = FindModule(pid, (name + L".dll").c_str());
    if (!base || !RunRemote(process.value, base + offset, nullptr, result)) return Status::Failed;

    if (result != DWORD(Status::Injected)) {
        DWORD ignored = 0;
        RunRemote(process.value, KernelFunction("FreeLibrary"), base, ignored);
    }

    const bool known = result == DWORD(Status::Injected) || result == DWORD(Status::AlreadyInjected);
    return known ? Status(result) : Status::Failed;
}
