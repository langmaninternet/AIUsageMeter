#pragma once

// File reading with standard C++ (std::filesystem / fstream), shared by Win and Mac.

#include "model/error.h"

#include <cstdint>
#include <filesystem>
#include <functional>
#include <string>
#include <string_view>

namespace aum::fileutil {

namespace fs = std::filesystem;

// Read a whole file (capped at maxBytes to avoid accidentally reading a huge file).
Result<std::string> readFile(const fs::path& path, std::uintmax_t maxBytes = 16u << 20);

// Safe write: write to a temp file, then rename.
Result<void> writeFileAtomic(const fs::path& path, std::string_view content);

// Read the tail of a file (at most `bytes`), drops the cut first line. Used to find the latest event in a large JSONL.
Result<std::string> readTail(const fs::path& path, std::uintmax_t bytes);

// Call `fn` for each non-empty line (trailing '\r' stripped). `fn` returns false to stop early.
void forEachLine(std::string_view text, const std::function<bool(std::string_view)>& fn);

} // namespace aum::fileutil
