// Mix Ao Vivo - Copyright (c) 2026 Matheusdalves. Todos os direitos reservados.
// Código proprietário: proibido copiar, modificar ou distribuir sem autorização. Veja o arquivo LICENSE.

// Funções do Windows usadas pelo instalador (sem JUCE aqui, para não misturar cabeçalhos).
#define WIN32_LEAN_AND_MEAN
#define NOMINMAX
#include <windows.h>
#include <tlhelp32.h>
#include <string>
#include <vector>

// Quantos processos com esse nome de .exe estão abertos (ex.: L"Mix Ao Vivo.exe").
int mavCountProcesses (const wchar_t* exeName)
{
    int n = 0;
    HANDLE snap = CreateToolhelp32Snapshot (TH32CS_SNAPPROCESS, 0);
    if (snap == INVALID_HANDLE_VALUE) return 0;
    PROCESSENTRY32W e {};
    e.dwSize = sizeof (e);
    for (BOOL ok = Process32FirstW (snap, &e); ok; ok = Process32NextW (snap, &e))
        if (_wcsicmp (e.szExeFile, exeName) == 0)
            ++n;
    CloseHandle (snap);
    return n;
}

// Fecha todos os processos com esse nome. O app salva o show sozinho (autosave), então nada se perde.
bool mavCloseProcesses (const wchar_t* exeName)
{
    std::vector<DWORD> pids;
    HANDLE snap = CreateToolhelp32Snapshot (TH32CS_SNAPPROCESS, 0);
    if (snap == INVALID_HANDLE_VALUE) return false;
    PROCESSENTRY32W e {};
    e.dwSize = sizeof (e);
    for (BOOL ok = Process32FirstW (snap, &e); ok; ok = Process32NextW (snap, &e))
        if (_wcsicmp (e.szExeFile, exeName) == 0)
            pids.push_back (e.th32ProcessID);
    CloseHandle (snap);

    bool all = true;
    for (auto pid : pids)
    {
        HANDLE h = OpenProcess (PROCESS_TERMINATE | SYNCHRONIZE, FALSE, pid);
        if (h == nullptr) { all = false; continue; }
        TerminateProcess (h, 0);
        if (WaitForSingleObject (h, 5000) != WAIT_OBJECT_0) all = false;
        CloseHandle (h);
    }
    return all;
}

// Apaga um arquivo (o próprio desinstalador temporário) alguns segundos depois deste processo terminar.
void mavDeleteFileLater (const wchar_t* path)
{
    std::wstring cmd = L"cmd.exe /c ping 127.0.0.1 -n 4 >nul & del /f /q \"";
    cmd += path;
    cmd += L"\"";
    STARTUPINFOW si {};
    si.cb = sizeof (si);
    si.dwFlags = STARTF_USESHOWWINDOW;
    si.wShowWindow = SW_HIDE;
    PROCESS_INFORMATION pi {};
    std::vector<wchar_t> buf (cmd.begin(), cmd.end());
    buf.push_back (0);
    if (CreateProcessW (nullptr, buf.data(), nullptr, nullptr, FALSE, CREATE_NO_WINDOW | DETACHED_PROCESS,
                        nullptr, nullptr, &si, &pi))
    {
        CloseHandle (pi.hThread);
        CloseHandle (pi.hProcess);
    }
}
