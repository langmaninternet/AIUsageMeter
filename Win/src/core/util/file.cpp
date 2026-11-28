#include "util/file.h"

#include <fstream>
#include <system_error>

namespace aum::fileutil {

Result<std::string> readFile(const fs::path& path, std::uintmax_t maxBytes) {
    std::error_code ec;
    auto size = fs::file_size(path, ec);
    if (ec) {
        return fail(ErrorCode::Io, "cannot stat file: " + path.filename().string());
    }
    if (size > maxBytes) {
        return fail(ErrorCode::Io, "file too large: " + path.filename().string());
    }
    std::ifstream in(path, std::ios::binary);
    if (!in) {
        return fail(ErrorCode::Io, "cannot open file: " + path.filename().string());
    }
    std::string data(static_cast<std::size_t>(size), '\0');
    in.read(data.data(), static_cast<std::streamsize>(size));
    data.resize(static_cast<std::size_t>(in.gcount()));
    return data;
}

Result<void> writeFileAtomic(const fs::path& path, std::string_view content) {
    std::error_code ec;
    fs::create_directories(path.parent_path(), ec);
    auto tmp = path;
    tmp += ".tmp";
    {
        std::ofstream out(tmp, std::ios::binary | std::ios::trunc);
        if (!out) {
            return fail(ErrorCode::Io, "cannot write file: " + tmp.filename().string());
        }
        out.write(content.data(), static_cast<std::streamsize>(content.size()));
        if (!out) {
            return fail(ErrorCode::Io, "write failed: " + tmp.filename().string());
        }
    }
    fs::rename(tmp, path, ec);
    if (ec) {
        fs::remove(tmp, ec);
        return fail(ErrorCode::Io, "rename failed: " + path.filename().string());
    }
    return {};
}

Result<std::string> readTail(const fs::path& path, std::uintmax_t bytes) {
    std::error_code ec;
    auto size = fs::file_size(path, ec);
    if (ec) {
        return fail(ErrorCode::Io, "cannot stat file: " + path.filename().string());
    }
    std::ifstream in(path, std::ios::binary);
    if (!in) {
        return fail(ErrorCode::Io, "cannot open file: " + path.filename().string());
    }
    std::uintmax_t start = size > bytes ? size - bytes : 0;
    in.seekg(static_cast<std::streamoff>(start));
    std::string data(static_cast<std::size_t>(size - start), '\0');
    in.read(data.data(), static_cast<std::streamsize>(data.size()));
    data.resize(static_cast<std::size_t>(in.gcount()));
    if (start > 0) {
        auto nl = data.find('\n');
        data.erase(0, nl == std::string::npos ? data.size() : nl + 1);
    }
    return data;
}

void forEachLine(std::string_view text, const std::function<bool(std::string_view)>& fn) {
    std::size_t pos = 0;
    while (pos < text.size()) {
        auto nl = text.find('\n', pos);
        auto end = nl == std::string_view::npos ? text.size() : nl;
        auto line = text.substr(pos, end - pos);
        if (!line.empty() && line.back() == '\r') {
            line.remove_suffix(1);
        }
        if (!line.empty() && !fn(line)) {
            return;
        }
        pos = end + 1;
    }
}

} // namespace aum::fileutil
