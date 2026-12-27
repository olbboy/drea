# `pp` trên Windows

Ngày: 2026-12-27. Chạy trên máy Windows Server 2025 (x86-64) thật của GitHub Actions, commit `a9e422b` và `7512a9a`.

## Kết quả

**`pp` dựng và chạy đúng trên Windows. Cùng một file thì Windows và Linux cho cùng một archive, trùng từng byte.**

| Trình dịch (MSYS2) | Bộ test | Giải archive của Linux | Archive tự nén so với Linux |
|---|---:|---:|---:|
| gcc 16.2, UCRT64 | 108/108 | 380/380 | 380/380 trùng |
| clang 23.1, CLANG64 | 108/108 | 380/380 | 380/380 trùng |

- Bộ test đủ có 129 test. Trên Windows thiếu 21 test cần ffmpeg để tạo mẫu MP3 và video, như trên macOS. MP3 và video thô vẫn được kiểm qua 380 archive.
- **File 3 GB** (3.219.840.000 byte, bảng 3 cột): nén còn 231.144.602 byte, khôi phục đúng, archive cùng SHA-256 với bản nén trên Linux.
- **Dùng từ PowerShell và cmd**, không qua MSYS2: tên thư mục và tên file có dấu, ghi đè file đã có đều đúng. Khi file ra chính là file vào nhưng khác chữ hoa, `pp` từ chối.
- `pp.exe` là một file duy nhất, chỉ cần DLL có sẵn trong Windows.

## Lỗi tìm ra và đã sửa

Chỉ một lệnh (`sysconf`) làm mã cũ không dựng được. Vá riêng lệnh đó thì dựng xong nhưng dùng hỏng. Ba lỗi đầu đã thấy xảy ra trên bản chỉ vá như vậy, chạy bằng Wine:

1. **Không ghi đè được file đã có.** Windows không cho `stat` số hiệu file, nên hai file bất kỳ bị coi là một.
2. **Không mở được tên có dấu.** Tham số dòng lệnh đi qua bảng mã cũ của Windows.
3. **Từ chối file trên 2 GB.** `long` và cỡ file của `stat` chỉ có 32 bit.
4. **Có thể sập khi dùng AVX2 với gcc.** gcc cho Windows không căn ngăn xếp đủ cho thanh ghi 32 byte ([GCC 54412](https://gcc.gnu.org/bugzilla/show_bug.cgi?id=54412)). Lỗi này chưa thấy xảy ra ở đây, chỉ chặn trước: `Makefile` bảo trình hợp dịch dùng lệnh không cần căn. Ai dựng bằng gcc mà không qua `Makefile` thì `pp` tự bỏ AVX2, chậm hơn nhưng an toàn.

Mọi thứ `pp` hỏi hệ điều hành nay nằm trong `src/os.c`. Trên Linux, 380 archive không đổi một byte so với trước, và đủ 129 test đạt.

Hai sửa nhỏ không phải lỗi của `pp`: gcc 16 cảnh báo nhầm một biến chưa gán, và một test truyền tham số theo cách MSYS2 tự đổi mất.

## Tốc độ

Một luồng, bỏ tự kiểm, MB/s, nén / giải. Lấy vòng nhanh nhất trong 5 vòng, tính cả thời gian khởi động chương trình và ghi file. Windows chạy trên hai CPU khác nhau:

| Loại | EPYC 7763, gcc | EPYC 7763, clang | Xeon 8573C, gcc | Xeon 8573C, clang |
|---|---:|---:|---:|---:|
| `ts`, một cột | 51,9 / 159,1 | 60,7 / 157,0 | 50,4 / 149,7 | 56,6 / 150,9 |
| `ts`, bảng | 33,9 / 76,4 | 43,7 / 80,8 | 33,6 / 79,1 | 41,2 / 85,3 |
| `lz` | 1,28 / 40,8 | 1,19 / 41,1 | 1,38 / 33,7 | 1,41 / 34,6 |
| `-x`, file chung | 0,29 / 0,29 | 0,33 / 0,34 | 0,32 / 0,33 | 0,33 / 0,35 |
| `-x`, bảng cảm biến | 0,46 / 3,84 | 0,53 / 4,56 | 0,39 / 3,01 | 0,42 / 3,42 |
| `-x`, CSV | 0,75 / 0,77 | 0,76 / 0,79 | 0,73 / 0,76 | 0,75 / 0,78 |
| `mp3` | 0,12 / 0,12 | 0,14 / 0,14 | 0,12 / 0,13 | 0,13 / 0,13 |
| `jpg` | 0,25 / 0,25 | 0,26 / 0,25 | 0,25 / 0,26 | 0,26 / 0,26 |

- **Chưa biết Windows chậm hơn Linux bao nhiêu trên cùng một máy.** Cùng lượt đo, máy Linux của GitHub là Xeon 6975P-C, đời khác, và nhanh hơn ở mọi loại, từ khoảng 1,1 lần khi nén `lz` đến 2,4 lần khi nén bảng `ts` (gcc, một luồng). Phần nào do CPU, phần nào do Windows thì chưa tách được.
- **clang nhanh hơn gcc khoảng 10–30%** khi nén `ts`; ở phần lớn các loại khác chênh ít hơn.
- **Bật `-O3` cho gcc** chỉ thêm khoảng 0–15% ở `-x`, `mp3`, `jpg` trên EPYC 7763, không như 1,5 lần trên ARM, nên giữ `-O2`.

## Giữ cho đúng về sau

CI chạy trên Windows với cả gcc và clang: dựng không cảnh báo, giải archive của Linux, so 380 archive, và bộ test. Việc này có hiệu lực từ pull request đầu tiên chứa nó. `speed.yml` cũng đo thêm Windows.

## Chưa kiểm

- Trình dịch MSVC của Visual Studio. Mã dùng pthread và cú pháp của gcc, nên cần MinGW-w64.
- Windows trên ARM, Windows 10 và 11 bản cá nhân.
- Đường dẫn dài hơn 260 ký tự.
- ASan và fuzz trên Windows. Trên Linux thì bộ test vẫn chạy với ASan và UBSan, nhưng phần riêng của Windows trong `src/os.c` không nằm trong đó.
