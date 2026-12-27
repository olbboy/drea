# Tốc độ của `pp` trên ARM và macOS

Ngày: 2026-12-27. Đo trên máy thật của GitHub Actions, ba lượt: [trước khi sửa](https://github.com/olbboy/pied-piper/actions/runs/52099423409) (`e264ce1`), [bản sửa đầu](https://github.com/olbboy/pied-piper/actions/runs/52102274346) (`aba2eeb`), [bản sửa cuối](https://github.com/olbboy/pied-piper/actions/runs/52104108585) (`bb5ea50`).

## Kết quả

**Dựng bằng gcc trên ARM Linux, các chế độ chậm (`-x`, `mp3`, `jpg`) từng chỉ đạt khoảng 0,65 tốc độ đáng có. Đã sửa: nay nhanh hơn 1,62 lần khi nén và 1,52 lần khi giải, ngang bản `-O3`, không cần thêm cờ. Mac chip Apple không gặp vấn đề này.**

Cùng một máy ARM (Neoverse N2), cùng lượt chạy, MB/s nén / giải, một luồng:

| Trường hợp | Trước | Sau | Cả chương trình ở `-O3` | clang |
|---|---:|---:|---:|---:|
| `-x`, mã nguồn | 0,15 / 0,17 | 0,26 / 0,27 | 0,26 / 0,27 | 0,28 / 0,30 |
| `-x`, bảng số | 0,42 / 4,2 | 0,74 / 6,6 | 0,74 / 6,6 | 0,64 / 5,2 |
| `-x`, bảng số, 4 luồng | 1,46 / 8,1 | 2,43 / 11,4 | 2,42 / 11,4 | 2,08 / 9,6 |
| `-x`, CSV | 0,70 / 0,78 | 0,98 / 1,05 | 0,98 / 1,03 | 1,05 / 1,12 |
| `-x`, video | 0,65 / 0,66 | 0,95 / 0,96 | 0,95 / 0,98 | 0,84 / 0,87 |
| `mp3` | 0,11 / 0,11 | 0,18 / 0,17 | 0,17 / 0,17 | 0,19 / 0,19 |
| `jpg` | 0,19 / 0,20 | 0,33 / 0,33 | 0,32 / 0,33 | 0,32 / 0,32 |
| `vid` | 38 / 67 | 46 / 82 | 45 / 79 | 43 / 81 |
| `ts`, bảng 102 MB | 45 / 132 | 48 / 133 | 48 / 135 | 61 / 133 |
| `ts`, một cột | 76 / 198 | 80 / 198 | 81 / 199 | 86 / 198 |
| `lz` | 1,25 / 61 | 1,24 / 62 | 1,26 / 62 | 1,22 / 65 |

## Đã sửa thế nào

Trên x86-64, gcc dựng các vòng lặp nóng ở `-O3`; trên ARM phần đó tắt, nên chúng chạy từng số một thay vì nhiều số một lúc. Nay `src/cm.h` bật `-O3` cho mọi tệp dùng nó khi dựng bằng gcc trên ARM.

- **Bản sửa đầu** chỉ đánh dấu các vòng lặp nóng, được khoảng 1,5 lần (đo trên Neoverse V3), nhưng bỏ sót bước giải hệ phương trình của `ts -x` và phần `vid`. Bản cuối bật cho cả tệp.
- **Archive không đổi.** Bản dựng gcc trên x86-64 giống hệt từng byte trước và sau. Bản ARM không sinh thêm lệnh gộp nhân-cộng số thực nào, thứ từng làm archive khác nhau.
- **Đã kiểm** bản cuối dưới giả lập ARM (qemu): 127/127 test đạt, 380/380 archive trùng từng byte với x86-64. Trên máy ARM thật mới kiểm 14 archive của bài đo này; bộ test đầy đủ ở đó chạy khi có pull request.

## So giữa các máy

So giữa các máy là so phần cứng, và **kết quả tuỳ máy x86-64 mà GitHub cấp**. Một luồng, trung bình nhân của chế độ chậm (nén / giải), lớn hơn là nhanh hơn, máy x86-64 bản gcc = 1,00:

| Máy | So với Xeon 8370C | So với Xeon 6975P-C (mới hơn) |
|---|---:|---:|
| Mac M1, clang | 1,37 / 1,21 | 0,86 / 0,78 |
| Mac Intel i7-8700B, clang | 0,90 / 0,81 | 0,59 / 0,52 |
| ARM Neoverse N2, gcc trước khi sửa | 0,67 / 0,62 | 0,48 / 0,46 |
| ARM Neoverse N2, gcc sau khi sửa | chưa đo cùng lượt | 0,78 / 0,70 |

Vậy M1 nằm giữa hai đời Xeon; không thể nói chung là nhanh hơn hay chậm hơn x86-64.

## Số đo lượt đầu, trước khi sửa, MB/s (nén / giải, một luồng)

x86-64 ở đây là Xeon 8370C, ARM là Neoverse N2.

| Trường hợp | x86-64 gcc | ARM gcc `-O2` | ARM gcc `-O3` | ARM clang | Mac M1 | Mac Intel |
|---|---:|---:|---:|---:|---:|---:|
| `lz` | 1,28 / 41 | 1,18 / 61 | 1,18 / 62 | 1,15 / 64 | 1,29 / 47 | 0,90 / 34 |
| `ts`, một cột | 78 / 168 | 75 / 195 | 80 / 197 | 85 / 195 | 92 / 192 | 58 / 153 |
| `ts`, bảng 102 MB | 55 / 118 | 43 / 122 | 46 / 129 | 58 / 123 | 62 / 151 | 41 / 86 |
| `vid` | 27 / 49 | 37 / 66 | 45 / 79 | 43 / 81 | 40 / 70 | 30 / 60 |
| `-x`, mã nguồn | 0,26 / 0,32 | 0,15 / 0,16 | 0,26 / 0,26 | 0,28 / 0,29 | 0,34 / 0,33 | 0,28 / 0,29 |
| `-x`, bảng số | 0,44 / 5,1 | 0,41 / 4,2 | 0,72 / 6,5 | 0,63 / 5,1 | 0,63 / 5,4 | 0,51 / 4,8 |
| `-x`, CSV | 0,88 / 1,07 | 0,70 / 0,78 | 0,97 / 1,04 | 1,03 / 1,11 | 1,30 / 1,41 | 0,80 / 0,83 |
| `-x`, video | 1,05 / 1,08 | 0,67 / 0,68 | 0,99 / 1,01 | 0,85 / 0,87 | 1,10 / 1,12 | 0,83 / 0,83 |
| `mp3` | 0,19 / 0,19 | 0,11 / 0,11 | 0,17 / 0,17 | 0,19 / 0,18 | 0,29 / 0,28 | 0,16 / 0,15 |
| `jpg` | 0,33 / 0,33 | 0,19 / 0,18 | 0,32 / 0,32 | 0,30 / 0,30 | 0,49 / 0,47 | 0,23 / 0,23 |

Chạy hết số luồng (Mac M1 có 3 nhân, các máy khác 4):

| Trường hợp | x86-64 gcc | ARM gcc `-O2` | ARM gcc `-O3` | ARM clang | Mac M1 | Mac Intel |
|---|---:|---:|---:|---:|---:|---:|
| `lz` | 2,5 / 74 | 2,8 / 114 | 2,8 / 115 | 2,7 / 125 | 2,0 / 71 | 2,0 / 72 |
| `ts`, bảng | 110 / 163 | 118 / 165 | 125 / 171 | 155 / 168 | 123 / 177 | 101 / 132 |
| `-x`, bảng số | 0,85 / 7,8 | 1,44 / 8,0 | 2,40 / 11,3 | 2,06 / 9,5 | 1,42 / 7,0 | 1,23 / 9,2 |

Các file `lz` và `-x` ở đây chỉ có một hai block, nên số nhiều luồng không nói gì về file lớn.

## Có nên viết tay phần tăng tốc cho ARM (NEON) không

**Chưa nên.** Trên Mac Intel, phần viết tay cho AVX2 chỉ hơn bản clang tự làm khoảng 1,15 lần. Thanh ghi NEON rộng bằng nửa AVX2, nên phần lợi thêm khó lớn hơn thế. Đây là suy ra, chưa thử.

## Cách đo

- 14 trường hợp, cùng một bộ file ở mọi máy, tạo một lần rồi chép đi. File thật lấy theo SHA-256, trừ `ts` một cột là dữ liệu mô phỏng.
- **Chế độ chậm:** `-x` trên mã nguồn, bảng số, CSV, video, và `mp3`, `jpg`. **Chế độ thường:** `lz`, `ts`, `vid`.
- Mỗi lệnh chạy 5 lần, các bản dựng thay phiên nhau; lấy lần nhanh nhất. Tính cả thời gian mở chương trình, bỏ bước tự kiểm.
- Mọi archive được giải lại và so với file gốc. Cả 14 archive trùng hash ở mọi máy và mọi bản dựng.

Đo lại bằng `bench/bench-speed.py`, hoặc bấm chạy "speed" trong tab Actions sau khi vào `main`.

## Giới hạn

- `zip` có đo nhưng không tính vào trung bình: trên một docx 38 KB nó chỉ đạt 0,01–0,03 MB/s, mà nhật ký in hai chữ số, quá thô.
- Máy ảo dùng chung, mỗi loại chỉ đo vài chiếc.
- **Hai máy Mac nhiễu hơn:** trung vị lệch lần nhanh nhất thường 5–8%, có trường hợp tới 50%. Trên Linux thường 0–1%, cao nhất 8%. Chênh lệch dưới 10% trên Mac không có ý nghĩa.
- Mẫu của chế độ chậm nhỏ, 38 KB tới 2,8 MB. Chưa đo trên chip Apple đời mới hơn M1, và chưa đo trên Windows.
