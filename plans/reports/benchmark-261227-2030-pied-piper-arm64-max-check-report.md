# `make bench-max-check` trên ARM64

Ngày: 2026-12-27. Máy ARM64 thật của GitHub Actions (Neoverse N2, Ubuntu 24.04), commit `46e6299`.

## Kết quả

**Trên ARM64, cả 254 archive của các chế độ chậm trùng hash với bản đã công bố, và đều khôi phục đúng.**

| Máy | Trình dịch | File lấy được | Archive khác |
|---|---|---:|---:|
| ARM64 | gcc 13.3 | 127/127 | 0/254 |
| ARM64 | clang 18.1 | 127/127 | 0/254 |

Đó là 142 MB file: MP3, JPEG, video quay thật, zip, bảng cảm biến tổng hợp và byte tổng quát, mỗi file nén ở chế độ nhanh và chế độ tốt nhất. Máy ARM tự tải và tự tạo toàn bộ corpus rồi đối chiếu SHA-256, và cả lệnh mất khoảng 7 phút trên 4 nhân.

## Lỗi tìm ra và đã sửa

Cả hai nằm ở phần đo, không ở `pp`:

1. **Bản công bố đã cũ 5 dòng.** Lệnh này báo `5 differ` cả trên x86-64. Từ ngày công bố, `ts` với `-x` đã được cải tiến, nên năm bảng cảm biến tổng hợp nay nhỏ hơn mà bảng kết quả không được cập nhật theo:

| File | Byte công bố cũ | Byte nay |
|---|---:|---:|
| battery-soc | 13.434 | 6.615 |
| historian-timestamped | 123.035 | 122.884 |
| pv-power | 341.011 | 328.745 |
| scada-interleaved | 171.389 | 171.247 |
| sensor-nan-gaps | 281.366 | 281.199 |

   Nay `benchmark-261225-max-results.csv` có số mới, đo trên x86-64. Cả nhóm 8 file giảm 90,71% thay vì 90,64%. Đổi lại, ba trong năm file nén lâu hơn: từ 1–2 giây lên 13–20 giây.

2. **Có máy không lấy được hai file `.whl`.** Khi một gói vừa là file đo vừa là nơi lấy ra file khác, script có thể nhầm thư mục giải nén với gói, tuỳ thứ tự liệt kê của ổ đĩa. Đã sửa trong `bench/bench-max.py`.

## Giữ cho đúng về sau

CI nay so nhóm bảng cảm biến với bản công bố ở mỗi lần chạy, mất dưới một phút. Các nhóm còn lại không so trong CI vì tốn khoảng 24 phút CPU.

## Chưa kiểm

`make bench-max-check` trên macOS, Windows và máy big-endian. Ở đó mới so 382 archive của `tests/cross.py`.
