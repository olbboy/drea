# Tốc độ của `pp` trên ARM và macOS

Ngày: 2026-12-27. Đo trên máy của GitHub Actions, commit `e264ce1`, [lượt chạy 52099423409](https://github.com/olbboy/pied-piper/actions/runs/52099423409).

## Kết quả

**Mac chip Apple nhanh hơn máy Linux x86-64 dùng để so, ở cả chế độ thường và chế độ chậm. ARM Linux cũng ngang hoặc hơn, trừ một trường hợp: dựng bằng gcc với cờ mặc định thì chế độ chậm chỉ đạt khoảng 0,65 lần. Thêm `-O3` là hết.**

So với Linux x86-64 gcc (Xeon 8370C) = 1,00, một luồng, trung bình nhân; lớn hơn là nhanh hơn:

| Máy và bản dựng | Chế độ chậm, nén | Chế độ chậm, giải | Chế độ thường, nén | Chế độ thường, giải |
|---|---:|---:|---:|---:|
| Mac chip Apple (M1), clang | 1,37 | 1,21 | 1,20 | 1,24 |
| Mac Intel (i7-8700B), clang | 0,90 | 0,81 | 0,82 | 0,90 |
| Linux ARM64 (Neoverse N2), gcc `-O2` (mặc định) | **0,67** | **0,62** | 0,99 | 1,24 |
| Linux ARM64, gcc `-O3` | 1,07 | 0,97 | 1,07 | 1,33 |
| Linux ARM64, clang `-O2` | 1,05 | 0,93 | 1,13 | 1,33 |
| Linux x86-64, gcc, tắt AVX2 | 0,53 | 0,49 | 0,88 | 0,99 |
| Linux x86-64, clang | 0,91 | 0,82 | 1,01 | 1,06 |

- **Chế độ chậm:** `-x` trên chữ, bảng số, CSV, video, và `mp3`, `jpg`. **Chế độ thường:** `lz`, `ts` một cột, `ts` bảng, `vid`.
- `zip` có đo nhưng không tính vào trung bình: tốc độ chỉ 0,01–0,03 MB/s trên một docx 38 KB, bảng in hai chữ số nên quá thô.

## Số đo, MB/s (nén / giải, một luồng)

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

## Vì sao gcc trên ARM chậm

Trên x86-64, gcc dựng các vòng lặp nóng của chế độ chậm ở mức `-O3` cho AVX2, cộng thêm phần viết tay cho AVX2. Trên ARM cả hai đều tắt, nên gcc chỉ còn `-O2`.

- **`-O3` trên ARM:** chế độ chậm nhanh thêm 1,59 lần khi nén và 1,55 lần khi giải (từng trường hợp 1,33–1,78). Chế độ thường thêm 7–8%.
- **`-O3` trên Mac chip Apple:** không đổi gì ngoài mức nhiễu (0,99 và 1,01 lần).
- **AVX2 trên x86-64 gcc:** chế độ chậm nhanh thêm 1,89 và 2,03 lần.

## Có nên viết tay phần tăng tốc cho ARM (NEON) không

**Chưa nên.** Mac Intel cho thấy phần viết tay cho AVX2 chỉ hơn bản clang tự làm khoảng 1,15 lần. Thanh ghi NEON rộng bằng nửa AVX2, nên phần lợi thêm khó lớn hơn thế. Đây là suy ra, chưa thử.

Việc đáng làm trước là để gcc trên ARM tự dùng `-O3` cho các vòng lặp nóng. Tới lúc đó, người dùng ARM Linux có thể tự thêm cờ:

```bash
make CFLAGS="-O3 -std=c99 -pthread"
```

## Cách đo

- 14 trường hợp, cùng một bộ file ở mọi máy, tạo một lần rồi chép đi. File thật lấy theo SHA-256, trừ `ts` một cột là dữ liệu mô phỏng.
- Mỗi lệnh chạy 5 lần, các bản dựng thay phiên nhau; lấy lần nhanh nhất. Tính cả thời gian mở chương trình, bỏ bước tự kiểm.
- Mọi archive được giải lại và so với file gốc. Cả 14 archive trùng hash ở mọi máy và mọi bản dựng.

Đo lại bằng `bench/bench-speed.py`, hoặc bấm chạy "speed" trong tab Actions sau khi vào `main`.

## Giới hạn

- **Mỗi loại máy chỉ đo một chiếc**, là máy ảo dùng chung. So giữa các máy là so cả phần cứng; `xz` trên cùng file nén nhanh hơn 1,44 lần trên Mac M1, 1,14 lần trên ARM và 1,04 lần trên Mac Intel so với máy x86-64 này.
- **Hai máy Mac nhiễu hơn:** trung vị lệch lần nhanh nhất thường 5–8%, có trường hợp tới 50%. Trên Linux thường 0–1%, cao nhất 8%. Chênh lệch dưới 10% trên Mac không có ý nghĩa.
- Mẫu của chế độ chậm nhỏ, 38 KB tới 2,8 MB. Chưa đo trên chip Apple đời mới hơn M1, và chưa đo trên Windows.
