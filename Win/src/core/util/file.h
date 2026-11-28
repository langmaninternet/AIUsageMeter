#pragma once

// Đọc file bằng C++ chuẩn (std::filesystem / fstream), dùng chung cho Win và Mac.

#include "model/error.h"

#include <cstdint>
#include <filesystem>
#include <functional>
#include <string>
#include <string_view>

namespace aum::fileutil {

namespace fs = std::filesystem;

// Đọc cả file (giới hạn maxBytes để tránh đọc nhầm file khổng lồ).
Result<std::string> readFile(const fs::path& path, std::uintmax_t maxBytes = 16u << 20);

// Ghi file an toàn: ghi ra file tạm rồi rename.
Result<void> writeFileAtomic(const fs::path& path, std::string_view content);

// Đọc phần cuối file (tối đa `bytes`), bỏ dòng đầu bị cắt dở. Dùng để tìm event mới nhất trong JSONL lớn.
Result<std::string> readTail(const fs::path& path, std::uintmax_t bytes);

// Gọi `fn` cho từng dòng không rỗng (bỏ '\r' cuối dòng). `fn` trả false để dừng sớm.
void forEachLine(std::string_view text, const std::function<bool(std::string_view)>& fn);

} // namespace aum::fileutil
