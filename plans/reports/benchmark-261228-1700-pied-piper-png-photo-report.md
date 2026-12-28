# Ảnh chụp cỡ lớn dạng PNG: pp, JPEG XL và WebP

Ngày: 2026-12-28. Số từng ảnh: [CSV](benchmark-261228-png-photo.csv). Mã nguồn của `pp` không đổi trong lần này, chỉ đo. **Cập nhật:** lỗi chọn mức zlib nêu ở dưới đã sửa cùng ngày, `pp` nay giảm 42,8% trên 14 ảnh ([báo cáo](benchmark-261228-1830-pied-piper-png-level-report.md)).

## Kết luận

Trên 14 ảnh chụp 8 bit, 4–12,5 megapixel, `pp -k zip` giảm **41,2%** so với file PNG. Kết quả nhỏ hơn JPEG XL ở mức nén cao nhất **13,2%** và nhỏ hơn WebP 23,4%, mà vẫn dựng lại đúng từng byte của file. Đổi lại, **giải nén chậm hơn JPEG XL hơn 20 lần**: trung bình 103 giây một ảnh, JPEG XL 4,5 giây.

| 14 ảnh 8 bit, 148.982.415 byte | Kích thước | Giảm | `pp` nhỏ hơn |
|---|---:|---:|---:|
| **`pp -k zip`** | **87.567.488** | **41,2%** | – |
| JPEG XL, `-d 0 -e 9` (cao nhất) | 100.850.354 | 32,3% | 13,2%, ở 13/14 ảnh |
| JPEG XL, `-d 0 -e 7` (mặc định) | 104.834.842 | 29,6% | 16,5%, ở 13/14 ảnh |
| WebP, `-lossless -exact -m 6 -q 100` | 114.274.668 | 23,3% | 23,4%, ở 13/14 ảnh |
| `pp -k lz` (đường mặc định khi file trên 8 MB) | – | dưới 1% | – |

Ảnh thứ 15 là ảnh 16 bit, để riêng vì hai lý do. WebP chỉ giữ 8 bit nên không còn là nén không mất dữ liệu. Còn `pp` thắng JPEG XL ở đây quá đậm (6.887.426 so với 12.433.273 byte): 150 hàng đầu chỉ có 552 giá trị khác nhau, tức là ảnh 8 bit đổi sang 16 bit. Gộp cả ảnh này, `pp` nhỏ hơn JPEG XL 16,6% trên 15 ảnh, nhưng con số đó đẹp hơn thực tế.

**Ảnh chưa từng qua JPEG thì lãi ít hơn.** Ảnh hình nền có thể đã lưu JPEG một lần rồi mới thành PNG; tôi không kiểm được từng ảnh. Để có ảnh sạch, tôi lấy 6 ảnh RAW 12 megapixel của bộ HDR+ (Google) và tự đổi sang PNG:

| 6 ảnh từ RAW, 90.159.461 byte | Kích thước | Giảm | `pp` nhỏ hơn |
|---|---:|---:|---:|
| **`pp -k zip`** | **64.005.515** | **29,0%** | – |
| JPEG XL, `-e 9` | 67.346.154 | 25,3% | 5,0%, ở 6/6 ảnh |
| JPEG XL, `-e 7` | 67.383.771 | 25,3% | 5,0%, ở 6/6 ảnh |
| WebP | 73.516.010 | 18,5% | 12,9%, ở 6/6 ảnh |

## Thời gian và bộ nhớ

Giây CPU cho một ảnh, một luồng, trung bình (thấp nhất–cao nhất). Bộ nhớ là mức cao nhất trong nhóm.

| 15 ảnh hình nền | Nén | Giải | RAM nén | RAM giải |
|---|---:|---:|---:|---:|
| `pp -k zip` | 107 (49–172) | 103 (49–172) | 397 MB | 300 MB |
| JPEG XL `-e 9` | 235 (78–409) | 4,5 (2–8) | 1.628 MB | 212 MB |
| JPEG XL `-e 7` | 25 (7–48) | 4,6 (2–7) | 1.073 MB | 212 MB |
| WebP | 57 (21–76) | 2,3 (1–4) | 558 MB | 117 MB |

| 6 ảnh từ RAW | Nén | Giải | RAM nén | RAM giải |
|---|---:|---:|---:|---:|
| `pp -k zip` | 146 (139–160) | 146 (136–156) | 359 MB | 263 MB |
| JPEG XL `-e 9` | 332 (259–386) | 8,0 (7–10) | 1.692 MB | 309 MB |
| JPEG XL `-e 7` | 47 (39–61) | 8,4 (8–9) | 1.029 MB | 309 MB |
| WebP | 65 (47–72) | 5,1 (4–6) | 590 MB | 117 MB |

`pp` chạy khoảng 0,26 MB điểm ảnh đã bung mỗi giây, cả hai chiều. Bộ 87 ảnh giao diện đo trước đây chạy nhanh khoảng gấp đôi; có lẽ vì ảnh loại đó có nhiều vùng lặp mà mô hình bỏ qua được.

**Đính chính (28/12/2026):** bản đầu của báo cáo này viết rằng gần một nửa thời gian nằm ở phép giải bình phương tối thiểu. Câu đó sai: công cụ đo (`gprof`) gán nhầm thời gian của hàm chính cho hàm đứng cạnh. Đo lại, phép giải đó chỉ chiếm khoảng 1–3%; chỗ tốn nhất là chờ bộ nhớ khi tra bảng ngữ cảnh. Xem [báo cáo tăng tốc](benchmark-261228-2100-pied-piper-png-photo-speed-report.md).

## Vì sao thua ở một ảnh

`Gregorio_001` là ảnh duy nhất `pp` lớn hơn JPEG XL và WebP: 6.740.074 so với 5.822.257 và 6.630.356 byte. **Điểm ảnh không thua**: phần đó chỉ 5.132.604 byte. Phần còn lại, 1.607.401 byte, là để ghi chỗ `pp` đoán sai cách zlib đã nén file.

Nguyên nhân: `dflc_encode` thử lần lượt các mức nén của zlib trên 6.000 ký hiệu đầu, và dừng ngay khi có mức không sai chỗ nào. Ảnh lớn có thể mở đầu bằng vùng mà nhiều mức cho kết quả như nhau, nên mức được chọn không chắc là mức đúng. Thử ép từng mức:

| Ảnh | Mức `pp` chọn | Tốn | Mức tốt nhất đã thử | Tốn |
|---|---:|---:|---:|---:|
| Gregorio_001 | 16 | 1.607.401 | 19 | 45 |
| Gregorio_005 | 6 | 744.691 | 9 | 64 |
| Milkyway | 36 | 52.463 | 7 | 239 |

(Số đơn vị là mức zlib; hàng chục là biến thể của bộ nén.) Chọn đúng ở ba ảnh này sẽ bớt khoảng 2,4 MB, tức 2,5% của cả 15 ảnh, và `Gregorio_001` sẽ nhỏ hơn JPEG XL khoảng 11,8%. **Chưa sửa.** Bộ ảnh này chỉ để đo, nên bản sửa phải được chỉnh trên ảnh khác.

## Mức 8 MB có hợp lý không

File trên 8 MB mặc định đi đường nhanh `lz`. Với ảnh chụp, đường đó gần như vô ích: 9 ảnh trên 8 MB chỉ nhỏ đi 0,16%, trong khi `-k zip` giảm 44,0%.

- 6 ảnh dưới mức: mặc định mất 97–206 giây CPU cho cả nén và kiểm lại.
- 9 ảnh trên mức: nếu tự chọn `-k zip` sẽ mất 182–344 giây.

Tôi **giữ mức 8 MB**: nó đang chặn thời gian chờ ở khoảng 3,5 phút với các ảnh này. Điểm yếu là thời gian PNG đi theo số điểm ảnh, không theo cỡ file. Ảnh 2,8 MB (4 megapixel) mất 97 giây, nên có file nhỏ vẫn chạy rất lâu. Khi vượt mức, `pp` in một dòng nhắc thêm `-k zip`.

## Cách đo

- **Chọn ảnh trước khi đo.** Lấy mọi PNG từ 4 megapixel trong 49 gói hình nền của Ubuntu (159 file), xem bằng mắt và giữ lại ảnh chụp, bỏ tranh vẽ. Việc chọn bằng mắt là chủ quan. Danh sách, đường dẫn và SHA-256 nằm trong `bench/png-corpus.json`, tập `photo`. Chạy lại bằng `python3 bench/bench-png.py -s photo`; script này đo giây đồng hồ và không đo RAM, còn giây CPU và RAM trong báo cáo do một script riêng ghi.
- **6 ảnh RAW** là `merged.dng` trong `gs://hdrplusdata/20171106_subset/results_20171023/`, thư mục `0006_20160722_115157_431`, `0009_20160702_154921_383`, `0030_20151121_161242_822`, `0039_20141005_130438_317`, `0043_20160825_193900_964`, `0047_20160609_110125_873`. Chúng được đổi bằng rawpy 0.28.0 (LibRaw 0.22.3, cân bằng trắng của máy ảnh, 8 bit), rồi lưu bằng Pillow ở mức mặc định. Đây là PNG tôi tự tạo, không phải file gặp ngoài đời.
- `pp` khôi phục đúng từng byte cả 21 ảnh, ở cả `zip` lẫn `lz`. Với JPEG XL và WebP, tôi chỉ kiểm là giải nén chạy được, không so lại điểm ảnh.
- cjxl 0.7.0 và cwebp 1.3.2, bản của Ubuntu 24.04. Bản JPEG XL mới hơn có thể cho số khác.
- Ba tiến trình một lúc trên 4 nhân. Lượt `-e 7` chạy chồng lên một phép đo khác, nên thời gian của nó có thể bị cao hơn thực tế. Mỗi số đo một lần.
- `make test`: 131/131 đạt.
