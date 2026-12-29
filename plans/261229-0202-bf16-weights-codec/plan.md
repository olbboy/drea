# Codec trọng số bf16 trong drea

Ngày: 2026-12-29 · Nhánh: `bf16-codec` · Trạng thái: đã viết xong và đo xong, chưa commit

## Kết quả mong đợi

`drea c model.safetensors out.drea` nhận ra file safetensors có trọng số bfloat16, nén phần trọng số bằng mô hình của bản thử PPW, và `drea d` dựng lại đúng từng byte. Mốc: trên Qwen2.5-1.5B-Instruct, không lớn hơn bản thử PPW quá 0,2% (PPW: 2.032.052.392 byte, 10,504 bit mỗi trọng số).

## Nguồn

- Bản thử PPW và số đo của nó: báo cáo ngày 28/12/2026, giữ ngoài kho này
- dxw đọc từ nguồn gốc: ghi chép nghiên cứu ngày 29/12/2026, giữ ngoài kho này
- Quy tắc mã: [CONTRIBUTING.md](../../CONTRIBUTING.md)

## Các giai đoạn

| # | Giai đoạn | Trạng thái |
|---|---|---|
| 1 | [Thiết kế, test, viết mã, đo](phase-01-bf16-codec.md) | xong |

Quy trình sáu giai đoạn được gộp lại vì phần thăm dò đã xong từ trước: bản thử PPW là phép thử trên dữ liệu thật, và nghiên cứu về dxw cùng các dự án cùng lĩnh vực đã làm trong phiên này. Còn giữ nguyên: test viết trước, test đóng băng khi viết mã, rà soát mã và chạy sanitizer, fuzz trước khi báo xong.

## Quyết định chính

- **Trên đĩa chỉ thêm một mã phương pháp, số 13.** Header vẫn ghi codec `lz`, phiên bản 3. Bộ đọc không cần đổi gì ngoài `bm_decode`.
- **Mỗi khối tự mô tả.** Khối ghi sẵn nó chứa những đoạn nào là trọng số và hàng rộng bao nhiêu, nên bộ giải không cần đọc header safetensors. Bộ đọc header chỉ chạy lúc nén; nó đọc sai thì file lớn hơn chứ không sai.
- **Thang của cột tính trong từng khối,** không tính trên cả ma trận như bản thử, để RAM vẫn chỉ phụ thuộc số luồng nhân cỡ khối.
- **Khối 4 MB, thang của cột từ 256 hàng,** chọn bằng số đo trên Qwen: khối 16 MB chỉ nhỏ hơn 0,04% mà tốn RAM gấp bốn.
- **Số 0, vô cực, NaN và byte không phải trọng số được xử lý trong chính codec** (thêm sau khi rà soát mã), để file thưa hay file trộn không lớn hơn so với đường `lz` cũ.
- **Không chép mã của dxw.** Mô hình lấy từ bản thử PPW, vốn viết mới trên `cm.h` của drea.

## Kết quả

Qwen2.5-1.5B-Instruct: 3.087.467.144 → 2.025.961.275 byte, nhỏ hơn bản thử PPW 0,30%. Chi tiết ở [báo cáo](../reports/benchmark-261229-0251-drea-bf16-weights-codec-report.md).

## Ngoài phạm vi

Phần chạy trên GPU, kiểu float16 và float32, định dạng GGUF.
