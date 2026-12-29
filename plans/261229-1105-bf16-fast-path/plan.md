# Đường nhanh cho trọng số bfloat16

Ngày: 2026-12-29 · Nhánh: `bf16-fast` (dựng trên `bf16-codec`) · Trạng thái: xong, chưa commit

## Kết quả mong đợi

`drea c model.safetensors out.drea` mặc định dùng một bộ mã tra bảng cho trọng số: lớn hơn cách hiện tại khoảng 0,5%, nén và giải nhanh hơn khoảng năm lần. Cách hiện tại (đoán số mũ theo hàng và cột, mã số học) chuyển sang `-x`. Mọi archive đã ghi bằng phương pháp 13 vẫn giải được.

Mốc, đo trên sáu mô hình của [báo cáo bản thử](../reports/benchmark-261229-1046-drea-bf16-fast-path-prototype-report.md):

- cỡ mặc định không lớn hơn bản thử quá 0,1% (bản thử: 14.046.605.121 byte);
- `-x` không lớn hơn cỡ hôm nay (13.970.120.095 byte);
- giải nhanh hơn cách hiện tại ít nhất 3 lần, đi từ file đến file.

## Các giai đoạn

| # | Giai đoạn | Trạng thái |
|---|---|---|
| 1 | [Thiết kế, test, viết mã, đo](phase-01-fast-path.md) | xong |

Quy trình sáu giai đoạn được gộp lại như lần trước: phần thăm dò và phép thử trên dữ liệu thật là bản thử đã đo ngày 29/12. Còn giữ nguyên: test viết trước và phải đỏ, test đóng băng khi viết mã, rà soát mã độc lập, sanitizer và fuzz trước khi báo xong.

## Quyết định chính

- **Trên đĩa thêm một mã phương pháp, số 14.** Mã 13 giữ nguyên. Header vẫn ghi codec `lz`, phiên bản 3.
- **Mặc định là 14, `-x` là 13.** Với `-x`, mỗi khối giữ cái nhỏ nhất trong 13, 14 và, chỉ khi byte thường chiếm hơn 1/16 khối hoặc hơn 1/4 khối lặp lại, mô hình tổng quát. Điều kiện về dữ liệu lặp được thêm sau rà soát; ngưỡng 1/4 chọn bằng số đo (xem báo cáo). Không có giới hạn 1/16 thì `-x` trên một mô hình vài GB mất nhiều phút vì mô hình tổng quát chỉ chạy 0,2–1 MB mỗi giây mỗi luồng.
- **Khối có nhiều số 0, vô cực, NaN vẫn đi phương pháp 13 ở chế độ mặc định** (hơn 1 trên 1.024 trọng số). Bộ mã tra bảng chép nguyên 6 bit của mọi trọng số, mà 6 bit của các số này không phải nhiễu. Đổi lại các khối đó chậm như hôm nay.
- **Khung của khối dùng lại của phương pháp 13:** bảng đoạn, phép thử nhiễu, byte thường qua `lz`. Bộ mã tra bảng nằm ở file riêng, chỉ biết một dãy trọng số liền nhau.
- **Một bảng cho mỗi khối,** 16.384 trạng thái, ký hiệu là số mũ và 2 bit cao của phần lẻ: đúng cấu hình đã đo ở bản thử.

## Kết quả

Cả ba mốc đạt: mặc định 14.045.402.666 byte (nhỏ hơn bản thử 0,009%), `-x` 13.969.565.463 byte (nhỏ hơn 554.632 byte), giải nhanh hơn 5,7 lần. Chi tiết ở [báo cáo](../reports/benchmark-261229-1222-drea-bf16-fast-path-report.md).

## Ngoài phạm vi

Kiểu float16 và float32, định dạng GGUF, tăng tốc phương pháp 13, đổi cách drea đọc và ghi file.
