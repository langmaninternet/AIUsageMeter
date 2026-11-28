# CLAUDE.md

Toàn bộ quy ước chung của dự án nằm trong AGENTS.md (dùng chung cho mọi AI agent):

@AGENTS.md

## Ghi chú riêng cho Claude Code

- Dự án đang ở giai đoạn thiết kế. Nếu được yêu cầu code mà docs chưa có thiết kế cho phần đó, hãy đề xuất cập nhật docs trước.
- Claude Code vừa là công cụ phát triển vừa là **một provider mà app theo dõi**. Khi cần kiểm chứng định dạng dữ liệu của Claude Code (`~/.claude/projects/**/*.jsonl`, credential, endpoint usage), chỉ đọc, và **không in nội dung token ra output**.
- **Được phép tự commit và push** sau mỗi đơn vị công việc hoàn chỉnh, không cần hỏi lại. Đây là chỉ thị lâu dài của người dùng; quy tắc chi tiết ở mục [Tự động commit & push](AGENTS.md#tự-động-commit--push).
- Khi viết docs, dùng tiếng Việt, giữ nguyên thuật ngữ kỹ thuật tiếng Anh (provider, window, reset, prime…).
