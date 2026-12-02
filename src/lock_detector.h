#pragma once

#include <string>
#include <vector>

namespace fl::win {

struct LockingProcessInfo {
    unsigned long pid = 0;
    std::string name;
    std::string exePath;
    std::string reason;
    std::vector<std::string> lockedFiles;
    bool isCritical = false;
    bool isExplorer = false;
    bool canTerminate = true;
};

struct LockCheckReport {
    bool hasLocks = false;
    std::vector<LockingProcessInfo> processes;
    std::vector<std::string> lockedFiles;
    int scannedFiles = 0;
    std::string summary;
};

struct TerminateResult {
    int terminatedCount = 0;
    int failedCount = 0;
    int skippedCount = 0;
    std::string detail;
};

LockCheckReport CheckPathLocks(const std::wstring& rootPath);
TerminateResult TerminateLockingProcesses(const std::vector<unsigned long>& pids);

} // namespace fl::win
