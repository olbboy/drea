# PNG: nén nhanh hơn, archive không đổi

Ngày: 2026-12-28. Mục 1 của [ROADMAP](../../ROADMAP.md). Số từng file: [thời gian](benchmark-261228-png-speed.csv), [kích thước trên bộ mới](benchmark-261228-png-other.csv).

> **Cập nhật cùng ngày:** nhóm pokerth đã tìm ra nguyên nhân và đã sửa; `hold` nay nhanh hơn 2,07 lần. Xem [báo cáo tiếp theo](benchmark-261228-1330-pied-piper-png-layers-report.md). Các số dưới đây là của bản trước đó.

## Kết luận

**Chưa đạt mốc nhanh gấp đôi.** Nén nhanh hơn 1,78 lần trên 87 ảnh giữ riêng và 1,83 lần trên 55 ảnh từ một nguồn mới. Bù lại, archive không đổi một byte nào, nên không phải trả giá gì về kích thước và không archive cũ nào bị ảnh hưởng.

| Bộ ảnh | Nén, giây CPU | | Giải, giây CPU | |
|---|---:|---:|---:|---:|
| 87 ảnh giữ riêng (`hold`) | 177,1 → **99,4** | 1,78 lần | 111,3 → **81,9** | 1,36 lần |
| 55 ảnh từ PyPI (`other`) | 90,6 → **49,5** | 1,83 lần | 54,8 → **43,2** | 1,27 lần |
| 75 ảnh dùng để chỉnh (`tune`) | 97,3 → **33,3** | 2,9 lần | 43,4 → **26,0** | 1,7 lần |

Hai dòng đầu là số nên tin. Dòng cuối cao hơn vì tôi tối ưu theo bộ đó, và nó có nhiều ảnh chụp màn hình.

- Điểm ảnh đã bung chia cho thời gian: `hold` nén 0,44 và giải 0,53 MB/s; `other` nén 1,38 và giải 1,58 MB/s.
- Báo cáo trước ghi 0,14 và 0,24 MB/s. **Đừng so hai số đó với số trên:** máy đo hôm nay nhanh hơn máy hôm trước. Chỉ tỷ lệ cũ/mới ở đây là so được, vì hai bản chạy xen kẽ trên từng ảnh.
- Tính trung bình nhân từng ảnh thì ít hơn: nén 1,48 lần ở `hold`, 1,37 lần ở `other`. Ảnh nhỏ được lợi ít.

## Ảnh nào được lợi

Ở `hold`, thời gian nén tính bằng giây:

| Nhóm | Cũ | Mới | Nhanh hơn |
|---|---:|---:|---:|
| hedgewars (hình trò chơi) | 27,44 | 7,02 | 3,91 lần |
| R (đồ thị) | 7,42 | 2,43 | 3,05 lần |
| gimp (ảnh chụp màn hình) | 15,29 | 6,37 | 2,40 lần |
| marble (bản đồ, vệ tinh) | 63,79 | 32,64 | 1,95 lần |
| plasma (xem trước hình nền) | 27,27 | 17,17 | 1,59 lần |
| opencv (tài liệu) | 7,90 | 5,87 | 1,35 lần |
| gnome (ảnh chụp màn hình) | 8,63 | 7,87 | 1,10 lần |
| pokerth (nút bấm) | 19,31 | 19,99 | không |

Ảnh do bộ nén tìm đường ngắn nhất tạo ra (Zopfli, 7-Zip, các công cụ tối ưu PNG) được lợi nhiều nhất. Ảnh do zlib tạo ra vốn không mất thời gian ở bước đó, nên chỉ được lợi từ phần mô hình điểm ảnh. **pokerth không nhanh lên:** các file đó mang 21–28 KB dữ liệu riêng của Adobe Fireworks, còn điểm ảnh rất ít. Tôi chưa đo thời gian của nhóm này nằm ở đâu.

## Đã làm gì

Thời gian đo trên bộ chỉnh, từng bước một:

| Bước | Nén | Giải |
|---|---:|---:|
| Trước | 93–97 | 41–43 |
| Bảy luật dùng chung một lượt tính lùi; vòng trong chạy bằng AVX2; phát lại lượt thử thắng thay vì nén lần ba | 45,6 | 32,0 |
| Giữ kết quả tìm đoạn lặp giữa các lượt thử, so 8 byte một lần | 39,2 | 32,2 |
| Gọi bộ nhớ sớm hơn, trang nhớ 2 MB trên Linux, phân bố và đoạn lặp bằng AVX2 | 35,5 | 28,3 |
| Học trọng số 16 số một phép nhân, bỏ qua nhóm đầu vào toàn số 0 | 34,6 | 25,2 |
| Thử luật trước, bỏ ngang lượt zlib khi nó đã lớn hơn; lọc ứng viên bằng 8 byte cuối | 32,4 | 24,7 |
| Bỏ lệnh `gather` (chậm trên nhiều chip Intel cũ) | 33,3 | 26,0 |

Các bước cuối nằm sát mức nhiễu của máy ảo, khoảng 5–10%.

## Bộ ảnh mới

`other` gồm 55 ảnh từ gói mã nguồn trên PyPI: matplotlib, orange3, pygame, scikit-image, sphinx. Quy tắc chọn được chốt trước khi đo: mỗi gói lấy tối đa 12 ảnh từ 2 KB tới 1,5 MB, theo thứ tự SHA-256, bỏ ảnh đã có trong bộ cũ. Không ảnh nào được nhìn tới khi viết hay chỉnh mô hình.

Đây cũng là lần đầu kích thước được đo trên ảnh không lấy từ Ubuntu:

| Cách nén | Tổng (gốc 3.703.096) | Giảm |
|---|---:|---:|
| **`pp -k zip`** | **1.626.762** | **56,07%** |
| JPEG XL (`cjxl -d 0 -e 9`), chỉ giữ điểm ảnh | 2.074.389 | 43,98% |
| WebP (`cwebp -lossless -exact -m 6 -q 100`), chỉ giữ điểm ảnh | 2.214.826 | 40,19% |

`pp` nhỏ hơn WebP 26,6% và JPEG XL 21,6%, gần bằng mức trên `hold` (28,1% và 23,0%). Tính theo file, `pp` nhỏ hơn WebP ở 52 và nhỏ hơn JPEG XL ở 52 trong 55 ảnh.

## Trong file Office

20 file văn phòng có PNG, tổng 11.647.838 byte: nén 107,1 → 94,4 giây CPU, nhanh hơn 1,13 lần, file được lợi nhất 1,39 lần. Phần lớn thời gian ở đây thuộc về mô hình văn bản, thứ đợt này không đụng tới. Archive của cả 20 file không đổi, và bản mới giải đúng archive của bản cũ.

## Kiểm

| Phép kiểm | Kết quả |
|---|---|
| Archive của bản cũ và bản mới, 217 ảnh (`hold`, `other`, `tune`) | trùng từng byte |
| 142 ảnh `hold` và `other` được cả hai bản giải lại | đúng hết |
| gcc, clang và bản không AVX2 trên 75 ảnh; ARM64 và IBM Z giả lập trên 16 ảnh | trùng từng byte |
| `make test` | 130/130 |
| Cùng bộ test, bản AddressSanitizer + UBSan | 130/130 |
| Bản bị ép vào các lối thoát hiếm (hết chỗ ghi, không giữ kết quả tìm), 16 ảnh | trùng từng byte |
| `make test-fuzz` | 40 vòng mỗi mẫu, không lỗi |
| Fuzz có dẫn hướng với mẫu PNG, 3 × 7 phút trên mã cuối, 31.769 lượt | không lỗi |

**Fuzz tìm ra một lỗi có từ 25/12/2026.** Luồng deflate mở đầu bằng một khối rỗng khiến mã gọi `memcpy` với con trỏ rỗng và độ dài 0. Trên máy thật nó không gây hại gì, nhưng C không cho phép. Đã sửa và thêm test. Hai ca chạy chậm mà fuzz báo thì bản cũ còn chậm hơn.

## Bộ nhớ

Tối đa khi nén, một luồng: ảnh chụp 478 KB 146 MB, không đổi; ảnh chụp màn hình 59 KB 97 → 110 MB, vì nay giữ lại kết quả tìm và lượt thử. Khi giải: 143 MB, không đổi, và 96 → 101 MB.

## Giới hạn

- Mốc 2 lần chưa đạt trên ảnh giữ riêng. Phần còn lại gần như chỉ là mô hình điểm ảnh; muốn nhanh hơn nhiều thì phải bớt ngữ cảnh, tức là đổi định dạng và file lớn hơn.
- **Thời gian trên `hold` được đo hai lần.** Lần đầu cho 1,67 lần nén và 1,26 lần giải. Sau đó tôi tối ưu tiếp, chỉ theo bộ chỉnh, rồi đo lại. `other` chỉ đo một lần, với mã cuối.
- Chỉ đo tốc độ trên một máy ảo x86-64. Máy không có AVX2, ARM và macOS cũng được lợi từ phần thuật toán, nhưng tôi chưa đo bao nhiêu.
- Chưa đo ảnh chụp cỡ lớn. Ảnh interlace vẫn đi đường cũ.

## Đã thử, không giữ

- Trang nhớ lớn cho codec tổng quát và CSV: nhanh hơn khoảng 3%, nằm trong nhiễu.
- Ghi trắng cả dòng nhớ 64 byte một lượt: chậm hơn 25%.

## Đo lại

```bash
python3 bench/bench-png.py -s other -o other.csv
```
