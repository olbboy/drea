# Chọn đúng mức zlib cho ảnh lớn

Ngày: 2026-12-28. Tiếp theo [báo cáo ảnh chụp cỡ lớn](benchmark-261228-1700-pied-piper-png-photo-report.md). Số từng ảnh: [CSV](benchmark-261228-png-level.csv).

## Kết luận

Để dựng lại đúng file PNG, `pp` phải đoán file đó được zlib nén ở mức nào. Với ảnh lớn, nó đôi khi đoán nhầm và phải ghi lại từng chỗ sai. Nay lỗi này đã sửa: **`pp` nhỏ hơn JPEG XL ở cả 15 ảnh chụp**, trước đây là 14.

| Kích thước | Trước | Sau | JPEG XL `-e 9` | `pp` nhỏ hơn JPEG XL |
|---|---:|---:|---:|---:|
| 14 ảnh chụp 8 bit | 87.567.488 (giảm 41,2%) | **85.158.669 (giảm 42,8%)** | 100.850.354 | 15,6% (trước: 13,2%) |
| 6 ảnh từ RAW | 64.005.515 | không đổi | 67.346.154 | 5,0% |

Ảnh 16 bit tính riêng, như báo cáo trước, và không đổi. Bốn ảnh đổi archive:

| Ảnh | Trước | Sau |
|---|---:|---:|
| Gregorio_001 (ảnh từng thua) | 6.740.074 | 5.132.718 |
| Gregorio_005 | 9.822.220 | 9.077.595 |
| Milkyway | 10.381.134 | 10.328.789 |
| Gregorio_004 | 12.997.843 | 12.993.350 |

17 ảnh còn lại cho archive trùng từng byte với trước.

## Nguyên nhân và cách sửa

`dflc_encode` thử các mức trên 6.000 ký hiệu đầu và nhận mức đầu tiên không sai chỗ nào. Ảnh có thể mở đầu bằng vùng mà mọi mức đều nén như nhau; khi đó nó nhận mức 6 dù file dùng mức 9.

Nay mức tìm được phải qua thêm một lượt kiểm ở tối đa 32 chỗ rải khắp luồng, mỗi chỗ 1.000 ký hiệu. Trước mỗi chỗ, bảng tìm kiếm được nạp lại từ một cửa sổ dữ liệu, nên kết quả đúng như khi chạy từ đầu. Nếu mức đó không sai ở đâu thì dừng. Nếu có, 17 thiết lập còn lại được thử trên cùng những chỗ ấy.

File không do zlib tạo (7-Zip, Zopfli) đi đường cũ. Định dạng archive không đổi: bản `pp` trước khi sửa giải đúng mọi archive mới có khác biệt.

## Chỉnh trên ảnh nào

Bộ ảnh chụp chỉ để đo. Các số 32 và 1.000 được chọn trên 144 file PNG tự tạo: 8 ảnh RAW khác của bộ HDR+, mỗi ảnh nén ở 9 mức zlib và 2 chiến lược, nên biết trước đáp án.

| Cách dò | Byte ghi thừa do chọn nhầm, 144 file | Thời gian dò cho cả 144 file |
|---|---:|---:|
| Trước đây | 1.226.761 | 0,03 giây |
| 8 chỗ × 4.000 | 12.378 | 3,8 giây |
| **32 chỗ × 1.000** | **8.817** | **5,1 giây** |
| 32 chỗ × 4.000 | 2.566 | 8,8 giây |
| 100 chỗ × 1.000 | 2.377 | 11,2 giây |

144 file đó nặng 863 MB, nên phần còn thừa không đáng kể.

**Đọc số cho đúng:** lỗi này được tìm thấy nhờ chính bộ ảnh chụp, và tôi có chạy thử `Gregorio_001` một lần khi viết bản sửa. Các hằng số thì không chỉnh theo bộ đó. Trên 142 PNG lớn khác (tranh vẽ trong các gói hình nền), bản sửa chỉ đổi lựa chọn ở 2 file. Vì vậy đừng chờ mức lợi 2,8% này ở mọi ảnh: đa số ảnh vốn đã được đoán đúng.

## Các bộ khác

| Bộ | Trước | Sau | Nén, giây CPU | Đổi |
|---|---:|---:|---:|---|
| `hold`, 87 ảnh | 2.769.798 | 2.769.426 | 88,9 → 88,0 | 1 ảnh, nhỏ đi 372 byte |
| `other`, 55 ảnh | 1.626.762 | 1.626.762 | 51,0 → 50,2 | không |
| `tune`, 75 ảnh | 1.236.594 | 1.236.594 | 34,8 → 34,9 | không |
| 87 file Office thật (bộ `office`) | 6.447.288 | 6.447.288 | 178,0 → 176,5 | không |

Hai bản chạy xen kẽ trên từng file. Trên 21 ảnh cỡ lớn, việc dò thêm tốn dưới 0,3 giây mỗi ảnh, trong khi nén một ảnh mất 1–3 phút.

## Kiểm

- `make test`: **132/132**, thêm một test cho lỗi này. Ở test đó bản cũ tốn thêm 752 byte, bản mới không thừa byte nào. Test bỏ qua phép so khi Python dùng zlib-ng, vì các mức của nó không phải của zlib; file vẫn được nén và giải.
- Bản dựng bằng clang với AddressSanitizer và UBSan: 132/132.
- Năm bản dựng (gcc, clang, không AVX2, ARM64 và s390x qua qemu) cho cùng archive trên 4 file, gồm file của test mới.
- Fuzz theo độ phủ: 73.860 lượt trên hai lần chạy, không lỗi. Một file 429 byte mất 56 giây ở bản dò lỗi; bản trước khi sửa cũng mất 56 giây với file đó, nên đây không phải do lần sửa này.
- Dữ liệu cố ý chọn để việc tìm kiếm tốn nhất (chuỗi ngẫu nhiên từ 2 hoặc 4 chữ cái): chậm hơn nhiều nhất 0,13 giây, tức 13%, trên file 300 KB.
