# Giai đoạn 3: đo, rà soát, tài liệu

## Liên quan

[plan.md](plan.md) · [giai đoạn 2](phase-02-container-cli.md)

## Tổng quan

Ưu tiên vừa, làm một phần. Trả lời câu hỏi: người dùng thật được lợi bao nhiêu, và khi nào thì không.

## Phân tích giả định

| Giả định | Rủi ro | Cách kiểm |
|---|---|---|
| Độ lệch tăng gấp đôi thì tốn thêm khoảng 1 bit | **đã sai** với YarnGPT2 | tìm số đo khác để báo trước mức lợi, hoặc không hứa trước |
| Tốc độ từ file đến file bị đĩa giới hạn, không phải codec | vừa | đo ba lượt |

## Cần đo

1. **Cỡ:** SmolLM2-360M (đã có đủ cặp), Qwen2.5-3B trọn hai file, một bản tinh chỉnh của cộng đồng. So với drea không có `--base`.
2. **So với công cụ khác:** `xz -9` trên XOR của hai file làm mốc đơn giản. Tìm và đọc tài liệu gốc của ZipLLM trước khi nói cách nào mới hay tốt hơn.
3. **Tốc độ và RAM** từ file đến file, ba lượt, gồm lượt tự đọc lại.
4. **Ca xấu:** bản gốc không liên quan (mốc 3), mô hình cắt tỉa, bản thêm từ mới.

Đo Qwen2.5-3B trọn file cần tải khoảng 6,2 GB bản gốc: phải hỏi Leo trước.

## File

- **Sửa:** `docs/max-mode.md` (định dạng khối 16, container 4), `README.md` (lệnh, bảng, ngày định dạng, lời nhắc giữ bản gốc), `ROADMAP.md` mục 10.
- **Tạo:** một báo cáo đo trong `plans/reports/`.

## Các bước

1. Đo theo danh sách trên.
2. Rà soát mã độc lập, tập trung vào bộ giải và việc ghi đè bản gốc.
3. Kiểm trên x86-64.
4. Viết tài liệu từ số đo.

## Việc cần làm

- [x] Đo cỡ, tốc độ, RAM trên bốn cặp
- [x] Đo Qwen2.5-3B trọn hai file
- [x] So với `xz` trên XOR, ZipNN và BitX của ZipLLM
- [x] Rà soát độc lập
- [x] x86-64
- [x] Tài liệu (số đo nằm ở `spikes/spike-results.md`, chưa có báo cáo riêng)

## Tiêu chí xong

Năm mốc trong plan.md đều có số đo hoặc test đi kèm; tài liệu nói rõ mô hình lẻ không được lợi.

## Rủi ro

| Rủi ro | Cách giảm |
|---|---|
| Họ mô hình khác hoặc mô hình lớn lợi ít hơn | đo thêm trước khi công bố con số chung |

## An toàn

Chỉ tải mô hình từ nguồn công khai, kiểm SHA-256 với mã nơi đó công bố.
