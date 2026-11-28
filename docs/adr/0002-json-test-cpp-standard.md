# ADR 0002: JSON tự viết, test harness tự viết, chuẩn C++23

- **Trạng thái:** Đã chấp nhận
- **Ngày:** 2026-11-28

## Bối cảnh

[02-architecture.md](../02-architecture.md#dependency-dự-kiến) để ngỏ việc chọn nlohmann/json hay glaze, và dùng Catch2 cho test. Khi bắt đầu M1 cần chốt ba việc:

1. Thư viện JSON.
2. Framework unit test.
3. Chuẩn C++: AGENTS.md yêu cầu trả lỗi bằng `std::expected`, nhưng `std::expected` thuộc **C++23**, không có trong C++20.

Nhu cầu JSON của app rất hẹp: đọc vài trường từ response usage, từ credential file, từ từng dòng JSONL; ghi `config.json`, `state.json` và output `--status --json` (vài KB). Không cần reflection, không cần tốc độ cao, không cần schema.

## Các phương án

| Phương án | Ưu | Nhược |
|-----------|----|-------|
| nlohmann/json | Phổ biến, API dễ dùng | Header rất lớn, compile chậm; kéo theo nhiều template vào binary |
| glaze | Nhanh, reflection | Cần C++23 đầy đủ, nặng template; thế mạnh (map struct ↔ JSON tốc độ cao) không cần ở đây |
| **Tự viết DOM JSON tối giản (`aum::json`)** | Không dependency, vài trăm dòng, kiểm soát được kích thước binary; build không cần mạng | Phải tự test kỹ parser (escape, unicode, số) |

Với test: Catch2 qua vcpkg cần tải mạng lúc configure và thêm thời gian build; nhu cầu test hiện chỉ là `CHECK` / `REQUIRE` trên các hàm parse thuần.

## Quyết định

- **JSON:** tự viết `Win/src/core/util/json.{h,cpp}`: kiểu `json::Value` (null, bool, number, string, array, object giữ thứ tự key), `json::parse()` trả `std::expected<Value, Error>`, `json::dump()`. Hỗ trợ đầy đủ escape `\uXXXX` (kể cả surrogate pair). Mọi parse lỗi trả về lỗi, không ném exception.
- **Test:** harness tối giản `Win/tests/test.h` (`TEST_CASE`, `CHECK`, `REQUIRE`), chạy qua `ctest`.
- **Chuẩn C++:** **C++23** (`CMAKE_CXX_STANDARD 23`), chủ yếu để có `std::expected`. MSVC 19.4x và Apple Clang 16+ đều có. Phần còn lại của code vẫn viết theo phong cách C++20, không phụ thuộc tính năng C++23 nào khác nếu không cần.
- Hiện tại **không có dependency bên thứ ba**. Vẫn giữ `vcpkg.json` (manifest rỗng) để thêm dependency sau này đúng quy ước.

## Hệ quả

- Build offline được, configure nhanh.
- Phải có test cho parser JSON (escape, số âm/mũ, lồng sâu, input hỏng).
- Nếu sau này nhu cầu JSON tăng (ví dụ map nhiều struct phức tạp), xem xét lại nlohmann/json bằng ADR mới, kèm số đo kích thước binary.
