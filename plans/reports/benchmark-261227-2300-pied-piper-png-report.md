# PNG: mô hình riêng cho điểm ảnh

Ngày: 2026-12-27. Mục 1 của [ROADMAP](../../ROADMAP.md). Số từng file: [CSV](benchmark-261227-png.csv). Danh sách ảnh có SHA-256: [png-corpus.json](../../bench/png-corpus.json).

## Kết luận

**Đạt mốc.** `pp -k zip` nhỏ hơn WebP lossless 28% trên 87 ảnh giữ riêng, mà vẫn dựng lại đúng từng byte của file PNG. Đo một lần, sau khi chốt mã:

| Cách nén | Tổng (gốc 5.548.314) | Giảm | Giữ lại |
|---|---:|---:|---|
| **`pp` mới** | **2.770.335** | **50,07%** | cả file |
| `pp` trước đợt này | 3.441.639 | 37,97% | cả file |
| JPEG XL (`cjxl -d 0 -e 9`) | 3.599.016 | 35,13% | chỉ điểm ảnh |
| WebP (`cwebp -lossless -exact -m 6 -q 100`) | 3.852.652 | 30,56% | chỉ điểm ảnh |

Hai đối thủ không ghi lại cách bộ nén PNG gốc đã làm việc, nên cuộc so này nghiêng về phía chúng.

- Cả 87 file khôi phục đúng từng byte.
- So với WebP: nhỏ hơn ở 73 file. So với JPEG XL: 75 file. Nhỏ hơn cả hai: 72 file.
- So với `pp` cũ: nhỏ hơn 19,5%. Hai file lớn hơn, mỗi file dưới 14 byte.
- Tính trung bình nhân từng file thì sát hơn: nhỏ hơn WebP 7,0%, JPEG XL 4,8%, `pp` cũ 18,0%. Các file bị phần ngoài điểm ảnh chi phối (xem dưới) kéo số này xuống.

## Theo loại ảnh

| Gói nguồn, 12 ảnh mỗi gói (R: 3) | PNG | `pp` cũ | WebP | JPEG XL | `pp` mới |
|---|---:|---:|---:|---:|---:|
| marble (bản đồ, vệ tinh) | 2.643.912 | 1.536.403 | 1.933.726 | 1.876.505 | **1.290.973** |
| plasma (xem trước hình nền) | 963.719 | 699.416 | 743.494 | 639.086 | **554.087** |
| gnome (ảnh chụp màn hình) | 623.541 | 365.164 | 395.456 | 385.612 | **293.563** |
| opencv (tài liệu) | 556.267 | 383.278 | 416.270 | 346.406 | **251.599** |
| gimp (ảnh chụp màn hình) | 257.539 | 146.744 | 171.856 | 175.831 | **120.646** |
| pokerth (nút bấm) | 255.419 | 163.843 | 27.744 | **26.353** | 154.275 |
| hedgewars (hình trò chơi) | 204.130 | 126.721 | 137.308 | 121.346 | **87.419** |
| R (đồ thị) | 43.787 | 20.070 | 26.798 | 27.877 | **17.773** |

**Chỗ thua là pokerth.** Tám file lớn nhất trong nhóm này kèm 21–28 KB dữ liệu lớp riêng của Adobe Fireworks, đã nén sẵn; phần điểm ảnh chỉ 1–4 KB. WebP và JPEG XL bỏ dữ liệu đó đi, còn `pp` phải giữ. Các file thua còn lại đều nhỏ hơn 1,2 KB, hoặc có siêu dữ liệu lớn.

## Trong file Office

84 file văn phòng giữ riêng của [báo cáo trước](benchmark-261226-1100-pied-piper-office-report.md), 20 file trong đó chứa PNG:

| | Trước | Nay |
|---|---:|---:|
| 20 file có PNG (gốc 11.647.838) | 4.942.896 | **4.447.009** (−10,0%) |
| Cả 84 file (gốc 16.752.069) | 6.858.831, giảm 59,06% | **6.362.944, giảm 62,02%** |

19 trong 20 file nhỏ hơn, có file nhỏ hơn 39,7%. Một file lớn hơn 1,9% (bug62513.pptx). 64 file không có PNG cho archive bằng đúng cỡ cũ.

## Đã làm gì

1. **Gỡ bộ lọc của PNG**, rồi mới mã hoá giá trị điểm ảnh. Trước đây mô hình byte phải đoán phần hiệu, thứ khó đoán hơn nhiều. Bộ lọc của từng hàng được đoán theo luật của libpng.
2. **Mô hình riêng**, `src/codec_pix.c`: 20 ngữ cảnh, tám phép ngoại suy (một là bình phương tối thiểu), 80 đầu vào trộn cho mỗi bit. Hiểu mọi loại màu và độ sâu 1–16 bit.
3. **Bảng màu được xếp theo độ sáng** trước khi mã hoá. Trên bộ chỉnh, riêng bước này làm nhóm ảnh bảng màu nhỏ thêm 9,5%.
4. **Vùng phẳng và đoạn lặp** mã hoá cả điểm ảnh bằng một quyết định.
5. **Trọng số khởi đầu** học từ bộ chỉnh, để ảnh nhỏ không phải học lại từ đầu.

Bộ chỉnh là 75 ảnh của sáu gói khác. Trên bộ đó: 1.512.417 → 1.236.594 byte, nhỏ hơn WebP 19,3%.

## Tốc độ và bộ nhớ

Đo trên 87 ảnh giữ riêng, một luồng mỗi tiến trình, hai tiến trình cùng lúc. Điểm ảnh đã bung là 43,7 MB:

| | Nén | Giải |
|---|---:|---:|
| `pp` mới | 0,14 MB/s | 0,24 MB/s |
| WebP, cùng thiết lập trên | 0,21 MB/s | không đo |
| JPEG XL, cùng thiết lập trên | 0,12 MB/s | không đo |

Nén chậm hơn giải vì còn phải tìm lại các lựa chọn của zlib. Hai đối thủ chỉ chậm ở chiều nén; chúng giải nhanh hơn `pp` rất nhiều. So với `pp` cũ thì tuỳ ảnh: ảnh 504 KB nén 11,6 → 11,2 giây và giải 11,8 → 8,5 giây; ảnh xem trước hình nền nén 2,2 → 5,3 giây và giải 4,0 → 4,4 giây.

Bảng ngữ cảnh lên tới 128 MB cho ảnh lớn. Đo một luồng trên ảnh 504 KB: tối đa 148 MB RAM, bản cũ 82 MB.

## Kiểm

| Phép kiểm | Kết quả |
|---|---|
| `make test` | 130/130 |
| Cùng bộ test, bản AddressSanitizer + UBSan | 130/130 |
| 51 file PNG tự sinh, mỗi file hai cỡ: 15 kiểu màu và độ sâu, mỗi bộ lọc, ảnh rộng 1–3 điểm, nhiều khung IDAT, bit thừa, CRC hay Adler sai, bị cắt | mở lại đúng hết |
| 440 archive bị phá, 120 trong đó chứa PNG | không cái nào cho output sai |
| Fuzz có dẫn hướng, chỉ với mẫu PNG, 2 × 10 phút, 33.213 lượt | không lỗi |
| Archive so giữa gcc `-O2` và `-O1`, clang `-O3`, bản không AVX2, ARM64 và IBM Z (big-endian) giả lập, 63 file | trùng từng byte |
| Archive do `pp` cũ tạo, 208 file | giải đúng hết |
| File không chứa PNG | archive không đổi |

**Archive chứa PNG tạo từ bản này cần `pp` mới để giải.** Bản cũ báo lỗi, không cho ra dữ liệu sai.

## Giới hạn

- Ảnh interlace vẫn đi đường cũ.
- PNG ghi hoạ tiết thẳng vào phần hiệu của bộ lọc thì nay nén kém hơn. Tôi chỉ gặp nó ở một ảnh thử tự sinh của bộ test: 17.477 byte, bản cũ còn 2.989, bản mới 16.680. Không ảnh thật nào trong 162 ảnh như vậy. Tôi đã sửa ảnh thử để nó lọc đúng cách.
- Mọi ảnh đều từ gói Ubuntu. Chưa đo ảnh chụp bằng máy ảnh lưu thành PNG cỡ lớn.
- PNG lớn hơn 8 MB vẫn mặc định đi đường nhanh, cần thêm `-k zip`.

## Đã thử, không giữ

Đo trên bộ chỉnh: bộ bình phương tối thiểu thứ hai với cửa sổ dài hơn (nhỏ thêm 0,2%, không đáng thời gian); thêm phân bố rộng hẹp khác nhau; thêm bộ trọng số chọn theo khoảng cách; ngữ cảnh "màu khác gần nhất" và điểm thứ ba bên trái. Cắt từ 28 xuống 20 ngữ cảnh chỉ mất 0,05%.

## Đo lại

```bash
python3 bench/bench-png.py -s hold -o hold.csv
```

Lệnh này tải khoảng 420 MB gói Ubuntu, kiểm SHA-256 từng ảnh, nén, giải và so. `cwebp` và `cjxl` được đo nếu máy có sẵn.
