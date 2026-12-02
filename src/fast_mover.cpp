#include "fast_mover.h"
#include "BS_thread_pool.hpp"

#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#include <winioctl.h>

#include <algorithm>
#include <chrono>
#include <cwctype>
#include <filesystem>
#include <mutex>
#include <string>
#include <thread>
#include <vector>

namespace fl::win {

namespace fs = std::filesystem;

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

std::wstring NormalizeCleanPath(std::wstring p) {
    std::replace(p.begin(), p.end(), L'/', L'\\');
    if (p.rfind(L"\\\\?\\UNC\\", 0) == 0) {
        p = L"\\\\" + p.substr(8);
    } else if (p.rfind(L"\\\\?\\", 0) == 0 && p.size() > 4) {
        p = p.substr(4);
    }
    while (p.size() > 3 && p.back() == L'\\') {
        p.pop_back();
    }
    return p;
}

std::wstring ToExtendedPath(const std::wstring& cleanPath) {
    if (cleanPath.empty()) {
        return {};
    }
    if (cleanPath.rfind(L"\\\\?\\", 0) == 0) {
        return cleanPath;
    }
    if (cleanPath.rfind(L"\\\\", 0) == 0) {
        return L"\\\\?\\UNC\\" + cleanPath.substr(2);
    }
    return L"\\\\?\\" + cleanPath;
}

std::wstring ToLowerWideLocal(std::wstring s) {
    for (wchar_t& ch : s) {
        ch = static_cast<wchar_t>(std::towlower(ch));
    }
    return s;
}

std::wstring GetExistingAncestor(std::wstring path) {
    while (!path.empty()) {
        const DWORD attrs = GetFileAttributesW(ToExtendedPath(path).c_str());
        if (attrs != INVALID_FILE_ATTRIBUTES) {
            return path;
        }
        const std::size_t pos = path.find_last_of(L'\\');
        if (pos == std::wstring::npos || pos <= 2) {
            if (path.size() >= 2 && path[1] == L':') {
                return path.substr(0, 2) + L"\\";
            }
            break;
        }
        path = path.substr(0, pos);
    }
    return {};
}

bool AreSameVolume(const std::wstring& srcPath, const std::wstring& dstPath) {
    const std::wstring srcExist = GetExistingAncestor(srcPath);
    const std::wstring dstExist = GetExistingAncestor(dstPath);
    if (srcExist.empty() || dstExist.empty()) {
        return false;
    }
    wchar_t volSrc[MAX_PATH] = {};
    wchar_t volDst[MAX_PATH] = {};
    if (!GetVolumePathNameW(srcExist.c_str(), volSrc, MAX_PATH)) {
        return false;
    }
    if (!GetVolumePathNameW(dstExist.c_str(), volDst, MAX_PATH)) {
        return false;
    }
    return ToLowerWideLocal(volSrc) == ToLowerWideLocal(volDst);
}

bool EnsureDirectoryRecursive(const std::wstring& dirClean, std::string& outError) {
    if (dirClean.empty()) {
        return true;
    }
    std::error_code ec;
    const fs::path p(ToExtendedPath(dirClean));
    if (fs::exists(p, ec)) {
        return true;
    }
    if (!fs::create_directories(p, ec)) {
        outError = "无法创建目录: " + WideToUtf8Local(dirClean);
        return false;
    }
    return true;
}

struct ScannedFile {
    std::wstring relPath;
    std::uint64_t size = 0;
    DWORD attributes = FILE_ATTRIBUTE_NORMAL;
};

struct ScannedReparse {
    std::wstring relPath;
    bool isDir = false;
    bool isSymlink = false;
    bool isJunction = false;
    bool isRelative = false;
    std::wstring target;
};

struct ReparseDataHeaderLocal {
    DWORD ReparseTag;
    WORD ReparseDataLength;
    WORD Reserved;
};

struct SymlinkReparseBodyLocal {
    WORD SubstituteNameOffset;
    WORD SubstituteNameLength;
    WORD PrintNameOffset;
    WORD PrintNameLength;
    ULONG Flags;
    WCHAR PathBuffer[1];
};

struct MountPointReparseBodyLocal {
    WORD SubstituteNameOffset;
    WORD SubstituteNameLength;
    WORD PrintNameOffset;
    WORD PrintNameLength;
    WCHAR PathBuffer[1];
};

bool ReadReparseInfoLocal(const std::wstring& extPath, ScannedReparse& out) {
    HANDLE hFile = CreateFileW(
        extPath.c_str(), 0, FILE_SHARE_READ | FILE_SHARE_WRITE | FILE_SHARE_DELETE,
        nullptr, OPEN_EXISTING, FILE_FLAG_BACKUP_SEMANTICS | FILE_FLAG_OPEN_REPARSE_POINT, nullptr);
    if (hFile == INVALID_HANDLE_VALUE) {
        return false;
    }
    std::vector<unsigned char> buf(MAXIMUM_REPARSE_DATA_BUFFER_SIZE, 0);
    DWORD bytesRet = 0;
    const BOOL ok = DeviceIoControl(hFile, FSCTL_GET_REPARSE_POINT, nullptr, 0,
                                    buf.data(), static_cast<DWORD>(buf.size()), &bytesRet, nullptr);
    CloseHandle(hFile);
    if (!ok || bytesRet < sizeof(ReparseDataHeaderLocal)) {
        return false;
    }
    const auto* hdr = reinterpret_cast<const ReparseDataHeaderLocal*>(buf.data());
    const unsigned char* body = buf.data() + sizeof(ReparseDataHeaderLocal);
    const std::size_t bodyBytes = bytesRet - sizeof(ReparseDataHeaderLocal);

    auto stripPrefix = [](std::wstring s) {
        if (s.rfind(L"\\??\\", 0) == 0 || s.rfind(L"\\\\?\\", 0) == 0) {
            s = s.substr(4);
        }
        return s;
    };

    if (hdr->ReparseTag == IO_REPARSE_TAG_SYMLINK && bodyBytes >= sizeof(SymlinkReparseBodyLocal)) {
        const auto* sym = reinterpret_cast<const SymlinkReparseBodyLocal*>(body);
        const std::size_t baseOff = offsetof(SymlinkReparseBodyLocal, PathBuffer);
        if (baseOff + sym->PrintNameOffset + sym->PrintNameLength <= bodyBytes && sym->PrintNameLength > 0) {
            out.target.assign(reinterpret_cast<const wchar_t*>(body + baseOff + sym->PrintNameOffset),
                              sym->PrintNameLength / sizeof(wchar_t));
        } else if (baseOff + sym->SubstituteNameOffset + sym->SubstituteNameLength <= bodyBytes) {
            out.target.assign(reinterpret_cast<const wchar_t*>(body + baseOff + sym->SubstituteNameOffset),
                              sym->SubstituteNameLength / sizeof(wchar_t));
        }
        out.target = stripPrefix(out.target);
        out.isSymlink = true;
        out.isRelative = (sym->Flags & 1u) != 0;
        return true;
    }
    if (hdr->ReparseTag == IO_REPARSE_TAG_MOUNT_POINT && bodyBytes >= sizeof(MountPointReparseBodyLocal)) {
        const auto* mp = reinterpret_cast<const MountPointReparseBodyLocal*>(body);
        const std::size_t baseOff = offsetof(MountPointReparseBodyLocal, PathBuffer);
        if (baseOff + mp->PrintNameOffset + mp->PrintNameLength <= bodyBytes && mp->PrintNameLength > 0) {
            out.target.assign(reinterpret_cast<const wchar_t*>(body + baseOff + mp->PrintNameOffset),
                              mp->PrintNameLength / sizeof(wchar_t));
        } else if (baseOff + mp->SubstituteNameOffset + mp->SubstituteNameLength <= bodyBytes) {
            out.target.assign(reinterpret_cast<const wchar_t*>(body + baseOff + mp->SubstituteNameOffset),
                              mp->SubstituteNameLength / sizeof(wchar_t));
        }
        out.target = stripPrefix(out.target);
        out.isJunction = true;
        return true;
    }
    return false;
}

bool RecreateReparseAtDest(const std::wstring& dstExtPath, const ScannedReparse& entry) {
    if (entry.isSymlink && !entry.target.empty()) {
        DWORD flags = entry.isDir ? SYMBOLIC_LINK_FLAG_DIRECTORY : 0;
        flags |= SYMBOLIC_LINK_FLAG_ALLOW_UNPRIVILEGED_CREATE;
        if (CreateSymbolicLinkW(dstExtPath.c_str(), entry.target.c_str(), flags)) {
            return true;
        }
    }
    if (entry.isJunction && !entry.target.empty()) {
        const std::wstring cleanDst = NormalizeCleanPath(dstExtPath);
        const std::wstring cmdLine = L"cmd.exe /c mklink /J \"" + cleanDst + L"\" \"" + entry.target + L"\"";
        std::vector<wchar_t> cmdBuf(cmdLine.begin(), cmdLine.end());
        cmdBuf.push_back(L'\0');
        STARTUPINFOW si{};
        si.cb = sizeof(si);
        si.dwFlags = STARTF_USESHOWWINDOW;
        si.wShowWindow = SW_HIDE;
        PROCESS_INFORMATION pi{};
        if (CreateProcessW(nullptr, cmdBuf.data(), nullptr, nullptr, FALSE,
                           CREATE_NO_WINDOW, nullptr, nullptr, &si, &pi)) {
            WaitForSingleObject(pi.hProcess, INFINITE);
            DWORD code = 1;
            GetExitCodeProcess(pi.hProcess, &code);
            CloseHandle(pi.hThread);
            CloseHandle(pi.hProcess);
            return code == 0;
        }
    }
    return false;
}

bool RemoveDirectoryTreeSafe(const std::wstring& rootClean) {
    const std::wstring rootExt = ToExtendedPath(rootClean);
    const DWORD attrs = GetFileAttributesW(rootExt.c_str());
    if (attrs == INVALID_FILE_ATTRIBUTES) {
        return true;
    }
    if ((attrs & FILE_ATTRIBUTE_REPARSE_POINT) != 0) {
        if ((attrs & FILE_ATTRIBUTE_DIRECTORY) != 0) {
            return RemoveDirectoryW(rootExt.c_str()) != FALSE;
        }
        return DeleteFileW(rootExt.c_str()) != FALSE;
    }
    if ((attrs & FILE_ATTRIBUTE_DIRECTORY) == 0) {
        if ((attrs & FILE_ATTRIBUTE_READONLY) != 0) {
            SetFileAttributesW(rootExt.c_str(), attrs & ~FILE_ATTRIBUTE_READONLY);
        }
        return DeleteFileW(rootExt.c_str()) != FALSE;
    }

    WIN32_FIND_DATAW ffd{};
    const std::wstring pattern = rootExt + L"\\*";
    HANDLE hFind = FindFirstFileExW(pattern.c_str(), FindExInfoBasic, &ffd,
                                    FindExSearchNameMatch, nullptr, FIND_FIRST_EX_LARGE_FETCH);
    if (hFind != INVALID_HANDLE_VALUE) {
        do {
            if (wcscmp(ffd.cFileName, L".") == 0 || wcscmp(ffd.cFileName, L"..") == 0) {
                continue;
            }
            const std::wstring childClean = rootClean + L"\\" + ffd.cFileName;
            const std::wstring childExt = ToExtendedPath(childClean);
            const bool isDir = (ffd.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY) != 0;
            const bool isReparse = (ffd.dwFileAttributes & FILE_ATTRIBUTE_REPARSE_POINT) != 0;
            if (isReparse) {
                if (isDir) {
                    RemoveDirectoryW(childExt.c_str());
                } else {
                    DeleteFileW(childExt.c_str());
                }
            } else if (isDir) {
                RemoveDirectoryTreeSafe(childClean);
            } else {
                if ((ffd.dwFileAttributes & FILE_ATTRIBUTE_READONLY) != 0) {
                    SetFileAttributesW(childExt.c_str(), ffd.dwFileAttributes & ~FILE_ATTRIBUTE_READONLY);
                }
                DeleteFileW(childExt.c_str());
            }
        } while (FindNextFileW(hFind, &ffd));
        FindClose(hFind);
    }

    if ((attrs & FILE_ATTRIBUTE_READONLY) != 0) {
        SetFileAttributesW(rootExt.c_str(), attrs & ~FILE_ATTRIBUTE_READONLY);
    }
    return RemoveDirectoryW(rootExt.c_str()) != FALSE;
}

struct Copy2Context {
    std::atomic<std::uint64_t>* copiedBytes = nullptr;
    std::shared_ptr<std::atomic_bool> cancelFlag;
    std::uint64_t lastReportedForFile = 0;
    std::function<void()> onTick;
};

COPYFILE2_MESSAGE_ACTION CALLBACK Copy2ProgressRoutine(
    const COPYFILE2_MESSAGE* message,
    PVOID callbackContext) {
    auto* ctx = static_cast<Copy2Context*>(callbackContext);
    if (!ctx) {
        return COPYFILE2_PROGRESS_CONTINUE;
    }
    if (ctx->cancelFlag && ctx->cancelFlag->load(std::memory_order_relaxed)) {
        return COPYFILE2_PROGRESS_CANCEL;
    }
    if (message->Type == COPYFILE2_CALLBACK_CHUNK_FINISHED) {
        const std::uint64_t totalTransferred = message->Info.ChunkFinished.uliTotalBytesTransferred.QuadPart;
        if (totalTransferred > ctx->lastReportedForFile) {
            const std::uint64_t delta = totalTransferred - ctx->lastReportedForFile;
            ctx->lastReportedForFile = totalTransferred;
            if (ctx->copiedBytes) {
                ctx->copiedBytes->fetch_add(delta, std::memory_order_relaxed);
            }
        }
        if (ctx->onTick) {
            ctx->onTick();
        }
    }
    return COPYFILE2_PROGRESS_CONTINUE;
}

bool CopyFileBuffered(
    const std::wstring& srcExt,
    const std::wstring& dstExt,
    std::uint64_t fileSize,
    DWORD srcAttrs,
    const std::shared_ptr<std::atomic_bool>& cancelFlag,
    std::atomic<std::uint64_t>& copiedBytes,
    const std::function<void()>& onTick,
    std::string& outError) {
    HANDLE hSrc = CreateFileW(
        srcExt.c_str(), GENERIC_READ, FILE_SHARE_READ | FILE_SHARE_WRITE | FILE_SHARE_DELETE,
        nullptr, OPEN_EXISTING, FILE_FLAG_SEQUENTIAL_SCAN, nullptr);
    if (hSrc == INVALID_HANDLE_VALUE) {
        outError = "无法读取源文件 (Code " + std::to_string(GetLastError()) + ")";
        return false;
    }

    const DWORD dstExisting = GetFileAttributesW(dstExt.c_str());
    if (dstExisting != INVALID_FILE_ATTRIBUTES && (dstExisting & FILE_ATTRIBUTE_READONLY) != 0) {
        SetFileAttributesW(dstExt.c_str(), dstExisting & ~FILE_ATTRIBUTE_READONLY);
    }

    HANDLE hDst = CreateFileW(
        dstExt.c_str(), GENERIC_WRITE, 0, nullptr, CREATE_ALWAYS,
        FILE_ATTRIBUTE_NORMAL | FILE_FLAG_SEQUENTIAL_SCAN, nullptr);
    if (hDst == INVALID_HANDLE_VALUE) {
        const DWORD err = GetLastError();
        CloseHandle(hSrc);
        outError = "无法写入目标文件 (Code " + std::to_string(err) + ")";
        return false;
    }

    if (fileSize > 0) {
        FILE_ALLOCATION_INFO allocInfo{};
        allocInfo.AllocationSize.QuadPart = static_cast<LONGLONG>(fileSize);
        SetFileInformationByHandle(hDst, FileAllocationInfo, &allocInfo, sizeof(allocInfo));
    }

    constexpr std::size_t kBufSize = 1024 * 1024;
    thread_local std::vector<char> buffer(kBufSize);

    bool ok = true;
    DWORD bytesRead = 0;
    while (ReadFile(hSrc, buffer.data(), static_cast<DWORD>(buffer.size()), &bytesRead, nullptr) && bytesRead > 0) {
        if (cancelFlag && cancelFlag->load(std::memory_order_relaxed)) {
            ok = false;
            outError = "用户已取消搬家操作。";
            break;
        }
        DWORD offset = 0;
        while (offset < bytesRead) {
            DWORD bytesWritten = 0;
            if (!WriteFile(hDst, buffer.data() + offset, bytesRead - offset, &bytesWritten, nullptr)) {
                ok = false;
                outError = "写入文件失败 (Code " + std::to_string(GetLastError()) + ")";
                break;
            }
            offset += bytesWritten;
        }
        if (!ok) {
            break;
        }
        copiedBytes.fetch_add(bytesRead, std::memory_order_relaxed);
        if (onTick) {
            onTick();
        }
    }

    if (ok) {
        FILETIME ftCreate{}, ftAccess{}, ftWrite{};
        if (GetFileTime(hSrc, &ftCreate, &ftAccess, &ftWrite)) {
            SetFileTime(hDst, &ftCreate, &ftAccess, &ftWrite);
        }
    }

    CloseHandle(hDst);
    CloseHandle(hSrc);

    if (ok) {
        const DWORD cleanAttrs = srcAttrs & (FILE_ATTRIBUTE_READONLY | FILE_ATTRIBUTE_HIDDEN | FILE_ATTRIBUTE_SYSTEM | FILE_ATTRIBUTE_ARCHIVE);
        SetFileAttributesW(dstExt.c_str(), cleanAttrs == 0 ? FILE_ATTRIBUTE_NORMAL : cleanAttrs);
    } else {
        DeleteFileW(dstExt.c_str());
    }
    return ok;
}

bool CopySingleFileFast(
    const std::wstring& srcExt,
    const std::wstring& dstExt,
    std::uint64_t fileSize,
    DWORD srcAttrs,
    const std::shared_ptr<std::atomic_bool>& cancelFlag,
    std::atomic<std::uint64_t>& copiedBytes,
    const std::function<void()>& onTick,
    std::string& outError) {
    constexpr std::uint64_t kLargeThreshold = 8ULL * 1024ULL * 1024ULL;
    if (fileSize >= kLargeThreshold) {
        const DWORD dstExisting = GetFileAttributesW(dstExt.c_str());
        if (dstExisting != INVALID_FILE_ATTRIBUTES && (dstExisting & FILE_ATTRIBUTE_READONLY) != 0) {
            SetFileAttributesW(dstExt.c_str(), dstExisting & ~FILE_ATTRIBUTE_READONLY);
        }

        BOOL nativeCancel = FALSE;
        Copy2Context ctx;
        ctx.copiedBytes = &copiedBytes;
        ctx.cancelFlag = cancelFlag;
        ctx.onTick = onTick;

        COPYFILE2_EXTENDED_PARAMETERS params{};
        params.dwSize = sizeof(params);
        params.dwCopyFlags = COPY_FILE_NO_BUFFERING;
        params.pfCancel = &nativeCancel;
        params.pProgressRoutine = Copy2ProgressRoutine;
        params.pvCallbackContext = &ctx;

        const HRESULT hr = CopyFile2(srcExt.c_str(), dstExt.c_str(), &params);
        if (SUCCEEDED(hr)) {
            if (fileSize > ctx.lastReportedForFile) {
                copiedBytes.fetch_add(fileSize - ctx.lastReportedForFile, std::memory_order_relaxed);
            }
            if (onTick) {
                onTick();
            }
            return true;
        }
        if (cancelFlag && cancelFlag->load(std::memory_order_relaxed)) {
            outError = "用户已取消搬家操作。";
            return false;
        }
        if (ctx.lastReportedForFile > 0) {
            // Roll back partial byte count before falling back to buffered copy
            copiedBytes.fetch_sub(ctx.lastReportedForFile, std::memory_order_relaxed);
        }
    }

    return CopyFileBuffered(srcExt, dstExt, fileSize, srcAttrs, cancelFlag, copiedBytes, onTick, outError);
}

} // namespace

FastMoveResult FastMovePath(
    const std::wstring& sourcePathRaw,
    const std::wstring& destPathRaw,
    const std::shared_ptr<std::atomic_bool>& cancelFlag,
    const MoveProgressCallback& onProgress) {
    FastMoveResult res;
    const auto tStart = std::chrono::steady_clock::now();

    const std::wstring srcClean = NormalizeCleanPath(sourcePathRaw);
    const std::wstring dstClean = NormalizeCleanPath(destPathRaw);
    const std::wstring srcExt = ToExtendedPath(srcClean);
    const std::wstring dstExt = ToExtendedPath(dstClean);

    const DWORD srcAttrs = GetFileAttributesW(srcExt.c_str());
    if (srcAttrs == INVALID_FILE_ATTRIBUTES) {
        res.error = "源路径不存在或无法访问。";
        return res;
    }

    const fs::path dstParent = fs::path(dstClean).parent_path();
    if (!dstParent.empty()) {
        std::string mkErr;
        if (!EnsureDirectoryRecursive(dstParent.wstring(), mkErr)) {
            res.error = mkErr;
            return res;
        }
    }

    // 1. Same-volume O(1) instant atomic move
    if (AreSameVolume(srcClean, dstClean)) {
        if (MoveFileExW(srcExt.c_str(), dstExt.c_str(), MOVEFILE_WRITE_THROUGH)) {
            const auto tEnd = std::chrono::steady_clock::now();
            res.success = true;
            res.elapsedSeconds = std::chrono::duration<double>(tEnd - tStart).count();
            res.engineNote = "同卷原子瞬时移动 (MoveFileExW)";
            if (onProgress) {
                MoveProgress mp;
                mp.copiedBytes = 1;
                mp.totalBytes = 1;
                mp.copiedFiles = 1;
                mp.totalFiles = 1;
                mp.phaseText = "同卷瞬时迁移完成";
                onProgress(mp);
            }
            return res;
        }
    }

    // 2. Cross-volume high-speed parallel engine (BS::thread_pool + CopyFile2 / 1MB buffered I/O)
    const bool isDir = (srcAttrs & FILE_ATTRIBUTE_DIRECTORY) != 0;
    std::vector<std::wstring> subDirs;
    std::vector<ScannedFile> files;
    std::vector<ScannedReparse> reparseEntries;
    std::uint64_t totalBytes = 0;

    if (!isDir) {
        WIN32_FILE_ATTRIBUTE_DATA fad{};
        std::uint64_t fsize = 0;
        if (GetFileAttributesExW(srcExt.c_str(), GetFileExInfoStandard, &fad)) {
            fsize = (static_cast<std::uint64_t>(fad.nFileSizeHigh) << 32) | fad.nFileSizeLow;
        }
        files.push_back({L"", fsize, srcAttrs});
        totalBytes = fsize;
    } else {
        std::vector<std::wstring> stack;
        stack.push_back(L"");
        while (!stack.empty()) {
            if (cancelFlag && cancelFlag->load(std::memory_order_relaxed)) {
                res.canceled = true;
                res.error = "用户已取消搬家操作。";
                return res;
            }
            const std::wstring relDir = std::move(stack.back());
            stack.pop_back();
            const std::wstring fullDirExt = ToExtendedPath(relDir.empty() ? srcClean : (srcClean + L"\\" + relDir));

            WIN32_FIND_DATAW ffd{};
            HANDLE hFind = FindFirstFileExW((fullDirExt + L"\\*").c_str(), FindExInfoBasic, &ffd,
                                            FindExSearchNameMatch, nullptr, FIND_FIRST_EX_LARGE_FETCH);
            if (hFind == INVALID_HANDLE_VALUE) {
                continue;
            }
            do {
                if (wcscmp(ffd.cFileName, L".") == 0 || wcscmp(ffd.cFileName, L"..") == 0) {
                    continue;
                }
                const std::wstring childRel = relDir.empty() ? std::wstring(ffd.cFileName)
                                                             : (relDir + L"\\" + ffd.cFileName);
                const bool childDir = (ffd.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY) != 0;
                const bool childReparse = (ffd.dwFileAttributes & FILE_ATTRIBUTE_REPARSE_POINT) != 0;

                if (childReparse) {
                    ScannedReparse sr;
                    sr.relPath = childRel;
                    sr.isDir = childDir;
                    if (ReadReparseInfoLocal(ToExtendedPath(srcClean + L"\\" + childRel), sr)) {
                        reparseEntries.push_back(std::move(sr));
                    }
                    continue;
                }

                if (childDir) {
                    subDirs.push_back(childRel);
                    stack.push_back(childRel);
                } else {
                    const std::uint64_t fsize = (static_cast<std::uint64_t>(ffd.nFileSizeHigh) << 32) | ffd.nFileSizeLow;
                    totalBytes += fsize;
                    files.push_back({childRel, fsize, ffd.dwFileAttributes});
                }
            } while (FindNextFileW(hFind, &ffd));
            FindClose(hFind);
        }

        std::string mkErr;
        if (!EnsureDirectoryRecursive(dstClean, mkErr)) {
            res.error = mkErr;
            return res;
        }
        for (const auto& relDir : subDirs) {
            if (!EnsureDirectoryRecursive(dstClean + L"\\" + relDir, mkErr)) {
                res.error = mkErr;
                return res;
            }
        }
    }

    res.totalBytes = totalBytes;
    res.totalFiles = files.size();

    std::atomic<std::uint64_t> copiedBytes{0};
    std::atomic<std::uint64_t> copiedFiles{0};
    std::atomic_bool hasFailure{false};
    std::mutex errMutex;
    std::string firstError;
    std::mutex progressMutex;
    auto lastProgressTick = std::chrono::steady_clock::now() - std::chrono::milliseconds(200);
    std::string activeFileName;

    auto emitProgress = [&](bool force, const std::string& fileUtf8) {
        if (!onProgress) {
            return;
        }
        std::lock_guard<std::mutex> lk(progressMutex);
        if (!fileUtf8.empty()) {
            activeFileName = fileUtf8;
        }
        const auto now = std::chrono::steady_clock::now();
        if (!force && (now - lastProgressTick) < std::chrono::milliseconds(80)) {
            return;
        }
        lastProgressTick = now;
        const double elapsed = std::max(0.001, std::chrono::duration<double>(now - tStart).count());
        const std::uint64_t doneBytes = copiedBytes.load(std::memory_order_relaxed);
        MoveProgress mp;
        mp.copiedBytes = doneBytes;
        mp.totalBytes = totalBytes;
        mp.copiedFiles = copiedFiles.load(std::memory_order_relaxed);
        mp.totalFiles = files.size();
        mp.speedMBps = (static_cast<double>(doneBytes) / (1024.0 * 1024.0)) / elapsed;
        mp.currentFile = activeFileName;
        mp.phaseText = "多线程高速迁移中";
        onProgress(mp);
    };

    emitProgress(true, "");

    if (!files.empty()) {
        const unsigned int hw = std::thread::hardware_concurrency();
        const unsigned int threadCount = files.size() == 1 ? 1u : std::clamp(hw == 0 ? 4u : hw, 4u, 16u);
        BS::thread_pool pool(threadCount);

        pool.submit_loop<std::size_t>(0, files.size(), [&](std::size_t idx) {
            if (hasFailure.load(std::memory_order_relaxed) ||
                (cancelFlag && cancelFlag->load(std::memory_order_relaxed))) {
                return;
            }
            const ScannedFile& sf = files[idx];
            const std::wstring fSrcExt = sf.relPath.empty() ? srcExt : ToExtendedPath(srcClean + L"\\" + sf.relPath);
            const std::wstring fDstExt = sf.relPath.empty() ? dstExt : ToExtendedPath(dstClean + L"\\" + sf.relPath);
            const std::string fNameUtf8 = WideToUtf8Local(sf.relPath.empty() ? fs::path(srcClean).filename().wstring() : sf.relPath);

            std::string fileErr;
            const bool ok = CopySingleFileFast(
                fSrcExt, fDstExt, sf.size, sf.attributes, cancelFlag, copiedBytes,
                [&]() { emitProgress(false, fNameUtf8); }, fileErr);

            if (!ok) {
                hasFailure.store(true, std::memory_order_relaxed);
                std::lock_guard<std::mutex> lk(errMutex);
                if (firstError.empty()) {
                    firstError = fNameUtf8 + ": " + fileErr;
                }
                return;
            }
            copiedFiles.fetch_add(1, std::memory_order_relaxed);
            emitProgress(false, fNameUtf8);
        }).wait();
    }

    if (cancelFlag && cancelFlag->load(std::memory_order_relaxed)) {
        RemoveDirectoryTreeSafe(dstClean);
        res.canceled = true;
        res.error = "已取消搬家，已自动清理目标残留，原数据完好无损。";
        return res;
    }

    if (hasFailure.load(std::memory_order_relaxed)) {
        RemoveDirectoryTreeSafe(dstClean);
        res.error = "迁移过程中出现错误（已回滚清理目标目录，原数据未删除）：\n" + firstError;
        return res;
    }

    for (const auto& rp : reparseEntries) {
        RecreateReparseAtDest(ToExtendedPath(dstClean + L"\\" + rp.relPath), rp);
    }

    if (!RemoveDirectoryTreeSafe(srcClean)) {
        res.error = "数据已复制到目标路径，但清理源路径失败（可能有文件突然被占用），为安全起见未自动创建链接。";
        return res;
    }

    const auto tEnd = std::chrono::steady_clock::now();
    res.elapsedSeconds = std::max(0.001, std::chrono::duration<double>(tEnd - tStart).count());
    res.avgSpeedMBps = (static_cast<double>(totalBytes) / (1024.0 * 1024.0)) / res.elapsedSeconds;
    res.success = true;
    res.engineNote = "BS::thread_pool 多线程引擎 + CopyFile2 无缓冲直写";
    emitProgress(true, "");
    return res;
}

} // namespace fl::win
