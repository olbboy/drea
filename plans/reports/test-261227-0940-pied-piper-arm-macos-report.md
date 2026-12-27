# `pp` trên ARM và macOS

Ngày: 2026-12-27. Chạy trên máy thật của GitHub Actions, commit `f1afc3a`.

## Kết quả

**`pp` chạy đúng trên ARM Linux, Mac chip Apple và Mac Intel. Cùng một file thì mọi máy cho cùng một archive, trùng từng byte.**

| Máy | Trình dịch | Bộ test | Archive so với Linux x86-64 |
|---|---|---:|---:|
| Linux ARM64 | gcc | 127/127 | 380/380 trùng |
| Linux ARM64 | clang | 127/127 | 380/380 trùng |
| macOS 15, chip Apple | clang | 106/106 | 380/380 trùng |
| macOS 15, Intel | clang | 106/106 | 380/380 trùng |
| Linux x86-64 | clang | 127/127 | 380/380 trùng |

- **380 archive** là 190 file mẫu, mỗi file nén thường và nén `-x`: chữ, bảng, CSV, video thô, MP3, JPEG, PNG, zip, docx. Máy nào cũng giải được 380 archive tạo trên Linux x86-64.
- **Trên macOS thiếu 21 test** dùng ffmpeg để tạo mẫu MP3 và video, vì cài ffmpeg ở đó mất hơn 19 phút. MP3 và video thô vẫn được kiểm qua các archive ở trên.
- Thêm 202 file cảm biến thật, chế độ thường: bản ARM chạy giả lập (qemu, clang) cho archive trùng từng byte với x86-64.

## Lỗi tìm ra và đã sửa

1. **clang trên ARM cho archive khác.** Nó gộp phép nhân và phép cộng số thực thành một, làm tròn một lần thay vì hai, nên bộ nén có khi chọn cách mã hoá khác. Ở lần đo đầu, chạy giả lập, 4 trên 370 archive bị khác. **Không mất dữ liệu:** phần gộp chỉ nằm ở phía nén, và hai máy vẫn đọc đúng archive của nhau. Nay `src/cm.h` và `src/rangecoder.h` cấm gộp.
2. **Cảnh báo khi dựng trên macOS:** tên `NSIG` trong `src/codec_mp3.c` trùng macro của hệ thống. Đã đổi tên.
3. **Bộ test dùng `sha256sum` và `timeout`**, có máy Mac không có sẵn. Nay có cách thay thế.

Archive tạo trên Linux x86-64 không đổi một byte nào.

## Giữ cho đúng về sau

CI nay chạy bộ test trên cả bốn loại máy ở mỗi lần push, và job `same-archives` so archive giữa các máy. Tự chạy bằng `tests/cross.py`.

## Chưa kiểm

- **Tốc độ trên ARM và Mac.** Phần tăng tốc AVX2 chỉ có trên x86-64, nên `-x` trên ARM nhiều khả năng chậm hơn. Chưa đo.
- **Bộ nén dùng `log2` của hệ điều hành** khi so các cách mã hoá. Hai hệ có thể lệch nhau ở chữ số cuối, nên về lý thuyết vẫn có file cho archive khác nhau giữa macOS và Linux. 380 archive chưa gặp trường hợp nào, và nếu có thì vẫn giải được ở cả hai bên.
- `make bench-max-check` trên ARM64, máy big-endian, Windows, và ASan hay fuzz trên ARM.
