#pragma once

#include <atomic>
#include <cstdint>
#include <functional>
#include <memory>
#include <string>

namespace fl::win {

struct MoveProgress {
    std::uint64_t copiedBytes = 0;
    std::uint64_t totalBytes = 0;
    std::uint64_t copiedFiles = 0;
    std::uint64_t totalFiles = 0;
    double speedMBps = 0.0;
    std::string currentFile;
    std::string phaseText;
};

using MoveProgressCallback = std::function<void(const MoveProgress&)>;

struct FastMoveResult {
    bool success = false;
    bool canceled = false;
    std::uint64_t totalBytes = 0;
    std::uint64_t totalFiles = 0;
    double elapsedSeconds = 0.0;
    double avgSpeedMBps = 0.0;
    std::string engineNote;
    std::string error;
};

FastMoveResult FastMovePath(
    const std::wstring& sourcePath,
    const std::wstring& destPath,
    const std::shared_ptr<std::atomic_bool>& cancelFlag = {},
    const MoveProgressCallback& onProgress = {});

} // namespace fl::win
