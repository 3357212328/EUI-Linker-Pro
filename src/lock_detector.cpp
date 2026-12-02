#include "lock_detector.h"

#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#include <restartmanager.h>
#include <tlhelp32.h>

#include <algorithm>
#include <chrono>
#include <cwctype>
#include <map>
#include <set>
#include <string>
#include <vector>

namespace fl::win {

namespace {

std::string WideToUtf8Local(const std::wstring& wide) {
    if (wide.empty()) {
        return {};
    }
    const int needed = WideCharToMultiByte(CP_UTF8, 0, wide.data(), static_cast<int>(wide.size()),
                                           nullptr, 0, nullptr, nullptr);
    if (needed <= 0) {
        return {};
    }
    std::string out(static_cast<std::size_t>(needed), '\0');
    WideCharToMultiByte(CP_UTF8, 0, wide.data(), static_cast<int>(wide.size()),
                        &out[0], needed, nullptr, nullptr);
    return out;
}

std::wstring ToLowerWide(std::wstring s) {
    for (wchar_t& ch : s) {
        ch = static_cast<wchar_t>(std::towlower(ch));
    }
    return s;
}

std::wstring NormalizeWinPath(std::wstring path) {
    std::replace(path.begin(), path.end(), L'/', L'\\');
    if (path.rfind(L"\\\\?\\", 0) == 0 && path.size() > 4) {
        path = path.substr(4);
    }
    while (path.size() > 3 && path.back() == L'\\') {
        path.pop_back();
    }
    return path;
}

bool IsPathUnderRoot(const std::wstring& candidateLower, const std::wstring& rootLower) {
    if (rootLower.empty() || candidateLower.empty()) {
        return false;
    }
    if (candidateLower == rootLower) {
        return true;
    }
    if (candidateLower.size() <= rootLower.size()) {
        return false;
    }
    if (candidateLower.compare(0, rootLower.size(), rootLower) != 0) {
        return false;
    }
    return rootLower.back() == L'\\' || candidateLower[rootLower.size()] == L'\\';
}

std::wstring FileNameFromPath(const std::wstring& path) {
    const std::size_t pos = path.find_last_of(L"\\/");
    return pos == std::wstring::npos ? path : path.substr(pos + 1);
}

bool IsCriticalSystemProcessName(const std::wstring& nameLower) {
    static const wchar_t* const kCritical[] = {
        L"system", L"idle", L"smss.exe", L"csrss.exe", L"wininit.exe",
        L"services.exe", L"lsass.exe", L"winlogon.exe", L"dwm.exe",
        L"svchost.exe", L"fontdrvhost.exe", L"sihost.exe", L"memory compression"
    };
    for (const wchar_t* item : kCritical) {
        if (nameLower == item) {
            return true;
        }
    }
    return false;
}

std::wstring QueryProcessImagePath(DWORD pid) {
    HANDLE hProc = OpenProcess(PROCESS_QUERY_LIMITED_INFORMATION, FALSE, pid);
    if (!hProc) {
        return {};
    }
    std::wstring buf(1024, L'\0');
    DWORD len = static_cast<DWORD>(buf.size());
    if (QueryFullProcessImageNameW(hProc, 0, buf.data(), &len)) {
        buf.resize(len);
    } else {
        buf.clear();
    }
    CloseHandle(hProc);
    return buf;
}

void ClassifyProcessFlags(LockingProcessInfo& info, const std::wstring& nameLower, DWORD selfPid) {
    info.isCritical = IsCriticalSystemProcessName(nameLower);
    info.isExplorer = (nameLower == L"explorer.exe");
    info.canTerminate = !info.isCritical && !info.isExplorer && info.pid > 4 && info.pid != selfPid;
}

void AppendReason(std::string& existing, const std::string& extra) {
    if (extra.empty()) {
        return;
    }
    if (existing.empty()) {
        existing = extra;
        return;
    }
    if (existing.find(extra) == std::string::npos) {
        existing += " / " + extra;
    }
}

void AddLockedFileToProcess(LockingProcessInfo& info, const std::string& fileUtf8) {
    if (fileUtf8.empty() || info.lockedFiles.size() >= 64) {
        return;
    }
    if (std::find(info.lockedFiles.begin(), info.lockedFiles.end(), fileUtf8) == info.lockedFiles.end()) {
        info.lockedFiles.push_back(fileUtf8);
    }
}

} // namespace

LockCheckReport CheckPathLocks(const std::wstring& rootPathRaw) {
    LockCheckReport report;
    const std::wstring rootNorm = NormalizeWinPath(rootPathRaw);
    if (rootNorm.empty()) {
        return report;
    }

    const DWORD attrs = GetFileAttributesW(rootNorm.c_str());
    if (attrs == INVALID_FILE_ATTRIBUTES) {
        return report;
    }

    const std::wstring rootLower = ToLowerWide(rootNorm);
    const DWORD selfPid = GetCurrentProcessId();
    std::map<DWORD, LockingProcessInfo> procMap;
    std::set<std::wstring> lockedFilesSet;
    std::vector<std::wstring> lockedFilesW;

    auto recordGlobalLockedFile = [&](const std::wstring& pathW) {
        const std::wstring key = ToLowerWide(pathW);
        if (lockedFilesSet.insert(key).second) {
            if (lockedFilesW.size() < 256) {
                lockedFilesW.push_back(pathW);
            }
            if (report.lockedFiles.size() < 500) {
                report.lockedFiles.push_back(WideToUtf8Local(pathW));
            }
        }
    };

    auto ensureProc = [&](DWORD pid, const std::wstring& fallbackName, const std::wstring& exePathW) -> LockingProcessInfo& {
        auto it = procMap.find(pid);
        if (it == procMap.end()) {
            LockingProcessInfo info;
            info.pid = pid;
            std::wstring resolvedExe = exePathW.empty() ? QueryProcessImagePath(pid) : exePathW;
            std::wstring baseName = !resolvedExe.empty() ? FileNameFromPath(resolvedExe) : fallbackName;
            if (baseName.empty()) {
                baseName = L"PID " + std::to_wstring(pid);
            }
            info.name = WideToUtf8Local(baseName);
            info.exePath = WideToUtf8Local(resolvedExe);
            ClassifyProcessFlags(info, ToLowerWide(baseName), selfPid);
            it = procMap.emplace(pid, std::move(info)).first;
        } else if (it->second.exePath.empty() && !exePathW.empty()) {
            it->second.exePath = WideToUtf8Local(exePathW);
        }
        return it->second;
    };

    // 1. Scan running processes and loaded DLL/EXE modules under rootPath
    HANDLE hSnap = CreateToolhelp32Snapshot(TH32CS_SNAPPROCESS, 0);
    if (hSnap != INVALID_HANDLE_VALUE) {
        PROCESSENTRY32W pe{};
        pe.dwSize = sizeof(pe);
        if (Process32FirstW(hSnap, &pe)) {
            do {
                const DWORD pid = pe.th32ProcessID;
                if (pid <= 4 || pid == selfPid) {
                    continue;
                }
                const std::wstring exePath = QueryProcessImagePath(pid);
                if (!exePath.empty()) {
                    const std::wstring exeLower = ToLowerWide(NormalizeWinPath(exePath));
                    if (IsPathUnderRoot(exeLower, rootLower)) {
                        LockingProcessInfo& info = ensureProc(pid, pe.szExeFile, exePath);
                        AppendReason(info.reason, "程序正在目录内运行");
                        AddLockedFileToProcess(info, WideToUtf8Local(exePath));
                        recordGlobalLockedFile(exePath);
                    }
                }

                HANDLE hModSnap = CreateToolhelp32Snapshot(TH32CS_SNAPMODULE | TH32CS_SNAPMODULE32, pid);
                if (hModSnap != INVALID_HANDLE_VALUE) {
                    MODULEENTRY32W me{};
                    me.dwSize = sizeof(me);
                    if (Module32FirstW(hModSnap, &me)) {
                        do {
                            const std::wstring modPath = NormalizeWinPath(me.szExePath);
                            if (IsPathUnderRoot(ToLowerWide(modPath), rootLower)) {
                                LockingProcessInfo& info = ensureProc(pid, pe.szExeFile, exePath);
                                AppendReason(info.reason, "已加载目录内模块");
                                AddLockedFileToProcess(info, WideToUtf8Local(modPath));
                                recordGlobalLockedFile(modPath);
                            }
                        } while (Module32NextW(hModSnap, &me));
                    }
                    CloseHandle(hModSnap);
                }
            } while (Process32NextW(hSnap, &pe));
        }
        CloseHandle(hSnap);
    }

    // 2. Exclusive DELETE open probe across files to catch active read/write file locks
    auto probeFileLock = [&](const std::wstring& filePath) {
        ++report.scannedFiles;
        HANDLE hFile = CreateFileW(filePath.c_str(), DELETE, 0, nullptr, OPEN_EXISTING,
                                   FILE_ATTRIBUTE_NORMAL, nullptr);
        if (hFile != INVALID_HANDLE_VALUE) {
            CloseHandle(hFile);
            return;
        }
        const DWORD err = GetLastError();
        if (err == ERROR_SHARING_VIOLATION || err == ERROR_LOCK_VIOLATION) {
            recordGlobalLockedFile(filePath);
        }
    };

    const bool isDir = (attrs & FILE_ATTRIBUTE_DIRECTORY) != 0;
    if (!isDir) {
        probeFileLock(rootNorm);
    } else {
        const auto startTime = std::chrono::steady_clock::now();
        constexpr int kMaxProbeFiles = 25000;
        std::vector<std::wstring> stack;
        stack.push_back(rootNorm);

        while (!stack.empty() && report.scannedFiles < kMaxProbeFiles) {
            if (std::chrono::steady_clock::now() - startTime > std::chrono::milliseconds(4000)) {
                break;
            }
            const std::wstring cur = std::move(stack.back());
            stack.pop_back();

            WIN32_FIND_DATAW ffd{};
            const std::wstring pattern = cur + L"\\*";
            HANDLE hFind = FindFirstFileExW(pattern.c_str(), FindExInfoBasic, &ffd,
                                            FindExSearchNameMatch, nullptr, FIND_FIRST_EX_LARGE_FETCH);
            if (hFind == INVALID_HANDLE_VALUE) {
                continue;
            }

            do {
                if (wcscmp(ffd.cFileName, L".") == 0 || wcscmp(ffd.cFileName, L"..") == 0) {
                    continue;
                }
                const std::wstring child = cur + L"\\" + ffd.cFileName;
                const bool childReparse = (ffd.dwFileAttributes & FILE_ATTRIBUTE_REPARSE_POINT) != 0;
                const bool childDir = (ffd.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY) != 0;
                if (childReparse) {
                    continue;
                }
                if (childDir) {
                    stack.push_back(child);
                } else {
                    probeFileLock(child);
                    if (report.scannedFiles >= kMaxProbeFiles) {
                        break;
                    }
                }
            } while (FindNextFileW(hFind, &ffd));

            FindClose(hFind);
        }
    }

    // 3. Query Windows Restart Manager for processes locking the detected files
    if (!lockedFilesW.empty()) {
        DWORD sessionHandle = 0;
        WCHAR sessionKey[CCH_RM_SESSION_KEY + 1] = {};
        if (RmStartSession(&sessionHandle, 0, sessionKey) == ERROR_SUCCESS) {
            constexpr std::size_t kChunk = 64;
            for (std::size_t offset = 0; offset < lockedFilesW.size(); offset += kChunk) {
                const std::size_t count = std::min(kChunk, lockedFilesW.size() - offset);
                std::vector<LPCWSTR> ptrs;
                ptrs.reserve(count);
                for (std::size_t i = 0; i < count; ++i) {
                    ptrs.push_back(lockedFilesW[offset + i].c_str());
                }
                RmRegisterResources(sessionHandle, static_cast<UINT>(ptrs.size()), ptrs.data(),
                                    0, nullptr, 0, nullptr);
            }

            UINT needed = 0;
            UINT procCount = 0;
            DWORD rebootReasons = RmRebootReasonNone;
            DWORD rmStatus = RmGetList(sessionHandle, &needed, &procCount, nullptr, &rebootReasons);
            if (rmStatus == ERROR_MORE_DATA && needed > 0) {
                std::vector<RM_PROCESS_INFO> rmInfos(needed);
                procCount = needed;
                rmStatus = RmGetList(sessionHandle, &needed, &procCount, rmInfos.data(), &rebootReasons);
                if (rmStatus == ERROR_SUCCESS) {
                    for (UINT i = 0; i < procCount; ++i) {
                        const DWORD pid = rmInfos[i].Process.dwProcessId;
                        if (pid <= 4 || pid == selfPid) {
                            continue;
                        }
                        const std::wstring appName = rmInfos[i].strAppName;
                        LockingProcessInfo& info = ensureProc(pid, appName, L"");
                        AppendReason(info.reason, "正在占用目录内文件");
                    }
                }
            }
            RmEndSession(sessionHandle);
        }
    }

    for (auto& [pid, info] : procMap) {
        report.processes.push_back(std::move(info));
    }

    std::sort(report.processes.begin(), report.processes.end(), [](const LockingProcessInfo& a, const LockingProcessInfo& b) {
        if (a.canTerminate != b.canTerminate) {
            return a.canTerminate > b.canTerminate;
        }
        if (a.isExplorer != b.isExplorer) {
            return a.isExplorer > b.isExplorer;
        }
        return a.pid < b.pid;
    });

    report.hasLocks = !report.processes.empty() || !report.lockedFiles.empty();
    if (report.hasLocks) {
        if (!report.processes.empty() && !report.lockedFiles.empty()) {
            report.summary = "检测到 " + std::to_string(report.processes.size()) + " 个占用/运行中进程、" +
                             std::to_string(report.lockedFiles.size()) + " 个被占用文件。";
        } else if (!report.processes.empty()) {
            report.summary = "检测到 " + std::to_string(report.processes.size()) + " 个程序正在目标目录内运行或加载模块。";
        } else {
            report.summary = "检测到 " + std::to_string(report.lockedFiles.size()) +
                             " 个被外部进程占用的文件（可能是系统服务或已提权进程持有）。";
        }
    } else {
        report.summary = "未检测到文件占用或运行中进程，可以安全执行搬家。";
    }

    return report;
}

TerminateResult TerminateLockingProcesses(const std::vector<unsigned long>& pids) {
    TerminateResult res;
    const DWORD selfPid = GetCurrentProcessId();
    std::set<unsigned long> seen;
    bool accessDenied = false;

    for (unsigned long pid : pids) {
        if (!seen.insert(pid).second) {
            continue;
        }
        if (pid <= 4 || pid == selfPid) {
            ++res.skippedCount;
            continue;
        }

        const std::wstring exePath = QueryProcessImagePath(pid);
        const std::wstring nameLower = ToLowerWide(FileNameFromPath(exePath));
        if (IsCriticalSystemProcessName(nameLower) || nameLower == L"explorer.exe") {
            ++res.skippedCount;
            continue;
        }

        HANDLE hProc = OpenProcess(PROCESS_TERMINATE | SYNCHRONIZE, FALSE, pid);
        if (!hProc) {
            if (GetLastError() == ERROR_ACCESS_DENIED) {
                accessDenied = true;
            }
            ++res.failedCount;
            continue;
        }

        const BOOL killed = TerminateProcess(hProc, 1);
        if (killed) {
            WaitForSingleObject(hProc, 3000);
            ++res.terminatedCount;
        } else {
            if (GetLastError() == ERROR_ACCESS_DENIED) {
                accessDenied = true;
            }
            ++res.failedCount;
        }
        CloseHandle(hProc);
    }

    res.detail = "已终止 " + std::to_string(res.terminatedCount) + " 个进程";
    if (res.failedCount > 0) {
        res.detail += "，失败 " + std::to_string(res.failedCount) + " 个";
        if (accessDenied) {
            res.detail += "（部分进程权限受限，建议以管理员身份重启本程序后再试）";
        }
    }
    if (res.skippedCount > 0) {
        res.detail += "，跳过受保护/资源管理器进程 " + std::to_string(res.skippedCount) + " 个";
    }
    return res;
}

} // namespace fl::win
