#pragma once

// ============================================================
//  MemoryManager.hpp
//  Windows API wrapper for attaching to a local test process
//  and reading typed values from its virtual address space.
//
//  Usage:
//      MemoryManager mem;
//      if (mem.Attach(L"TargetDummy.exe")) { ... }
//      auto val = mem.Read<float>(address);
//      uintptr_t base = mem.GetModuleBase(L"TargetDummy.exe");
// ============================================================

#define WIN32_LEAN_AND_MEAN
#include <Windows.h>
#include <TlHelp32.h>
#include <string>
#include <cstdint>
#include <iostream>

class MemoryManager
{
public:
    // --------------------------------------------------------
    //  Construction / destruction
    // --------------------------------------------------------
    MemoryManager() = default;
    ~MemoryManager() { Detach(); }

    // Non-copyable, moveable
    MemoryManager(const MemoryManager&) = delete;
    MemoryManager& operator=(const MemoryManager&) = delete;

    // --------------------------------------------------------
    //  Attach  –  find the process by name and open a handle
    // --------------------------------------------------------
    [[nodiscard]] bool Attach(const std::wstring& processName)
    {
        m_processName = processName;
        m_pid         = FindProcessId(processName);

        if (m_pid == 0)
        {
            std::wcerr << L"[MemoryManager] Process not found: " << processName << L'\n';
            return false;
        }

        m_hProcess = ::OpenProcess(
            PROCESS_VM_READ | PROCESS_QUERY_INFORMATION,
            FALSE,
            m_pid);

        if (!m_hProcess)
        {
            std::wcerr << L"[MemoryManager] OpenProcess failed (PID="
                       << m_pid << L"), error=" << ::GetLastError() << L'\n';
            m_pid = 0;
            return false;
        }

        std::wcout << L"[MemoryManager] Attached to " << processName
                   << L" (PID=" << m_pid << L")\n";
        return true;
    }

    // --------------------------------------------------------
    //  Detach  –  close the process handle
    // --------------------------------------------------------
    void Detach()
    {
        if (m_hProcess)
        {
            ::CloseHandle(m_hProcess);
            m_hProcess = nullptr;
        }
        m_pid = 0;
    }

    // --------------------------------------------------------
    //  IsAttached
    // --------------------------------------------------------
    [[nodiscard]] bool IsAttached() const noexcept { return m_hProcess != nullptr; }

    // --------------------------------------------------------
    //  Read<T>  –  templated RPM wrapper
    //  Returns a zero-initialised T on failure.
    // --------------------------------------------------------
    template<typename T>
    [[nodiscard]] T Read(uintptr_t address) const noexcept
    {
        T value{};
        if (!m_hProcess || address == 0)
            return value;

        ::ReadProcessMemory(
            m_hProcess,
            reinterpret_cast<LPCVOID>(address),
            &value,
            sizeof(T),
            nullptr);

        return value;
    }

    // --------------------------------------------------------
    //  ReadBuffer  –  reads an arbitrary byte buffer
    // --------------------------------------------------------
    [[nodiscard]] bool ReadBuffer(uintptr_t address,
                                   void*     buffer,
                                   size_t    size) const noexcept
    {
        if (!m_hProcess || address == 0 || !buffer || size == 0)
            return false;

        SIZE_T bytesRead = 0;
        return ::ReadProcessMemory(
            m_hProcess,
            reinterpret_cast<LPCVOID>(address),
            buffer,
            size,
            &bytesRead) != FALSE
            && bytesRead == size;
    }

    // --------------------------------------------------------
    //  GetModuleBase  –  returns the load address of a module
    //  inside the attached process (0 on failure).
    // --------------------------------------------------------
    [[nodiscard]] uintptr_t GetModuleBase(const std::wstring& moduleName) const
    {
        if (m_pid == 0)
            return 0;

        HANDLE hSnap = ::CreateToolhelp32Snapshot(TH32CS_SNAPMODULE | TH32CS_SNAPMODULE32,
                                                   m_pid);
        if (hSnap == INVALID_HANDLE_VALUE)
        {
            std::wcerr << L"[MemoryManager] CreateToolhelp32Snapshot failed, error="
                       << ::GetLastError() << L'\n';
            return 0;
        }

        uintptr_t base = 0;
        MODULEENTRY32W me{ .dwSize = sizeof(MODULEENTRY32W) };

        if (::Module32FirstW(hSnap, &me))
        {
            do
            {
                if (_wcsicmp(me.szModule, moduleName.c_str()) == 0)
                {
                    base = reinterpret_cast<uintptr_t>(me.modBaseAddr);
                    break;
                }
            } while (::Module32NextW(hSnap, &me));
        }

        ::CloseHandle(hSnap);

        if (base == 0)
            std::wcerr << L"[MemoryManager] Module not found: " << moduleName << L'\n';

        return base;
    }

    // --------------------------------------------------------
    //  Accessors
    // --------------------------------------------------------
    [[nodiscard]] DWORD   GetPid()      const noexcept { return m_pid;      }
    [[nodiscard]] HANDLE  GetHandle()   const noexcept { return m_hProcess; }

private:
    // --------------------------------------------------------
    //  FindProcessId  –  walks the process snapshot
    // --------------------------------------------------------
    static DWORD FindProcessId(const std::wstring& processName)
    {
        HANDLE hSnap = ::CreateToolhelp32Snapshot(TH32CS_SNAPPROCESS, 0);
        if (hSnap == INVALID_HANDLE_VALUE)
            return 0;

        DWORD pid = 0;
        PROCESSENTRY32W pe{ .dwSize = sizeof(PROCESSENTRY32W) };

        if (::Process32FirstW(hSnap, &pe))
        {
            do
            {
                if (_wcsicmp(pe.szExeFile, processName.c_str()) == 0)
                {
                    pid = pe.th32ProcessID;
                    break;
                }
            } while (::Process32NextW(hSnap, &pe));
        }

        ::CloseHandle(hSnap);
        return pid;
    }

    std::wstring m_processName;
    DWORD        m_pid      = 0;
    HANDLE       m_hProcess = nullptr;
};
