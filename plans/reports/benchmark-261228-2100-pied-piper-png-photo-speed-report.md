# Nén và giải ảnh chụp PNG nhanh hơn gấp đôi

Ngày: 2026-12-28. Tiếp theo [báo cáo ảnh chụp cỡ lớn](benchmark-261228-1700-pied-piper-png-photo-report.md). Số từng ảnh: [CSV](benchmark-261228-png-photo-speed.csv).

## Kết luận

Ảnh chụp nay có một mô hình gọn riêng. **16 trong 21 ảnh của bộ đo dùng nó, và nhanh hơn 2,1–2,8 lần ở cả hai chiều**, còn file gần như không đổi cỡ. Năm ảnh còn lại vẫn đi đường cũ, chỉ nhanh hơn chút ít.

| Nhóm | Số ảnh | Byte trước | Byte sau | Đổi | Nén, trước → sau | Giải, trước → sau |
|---|---:|---:|---:|---:|---:|---:|
| Ảnh chụp, đường mới | 10 | 72.902.528 | 72.457.467 | −0,61% | 0,22 → **0,50 MB/s** | 0,22 → **0,53 MB/s** |
| Ảnh từ RAW, đường mới | 6 | 64.005.515 | 64.052.631 | +0,07% | 0,21 → **0,54 MB/s** | 0,21 → **0,49 MB/s** |
| Ảnh chụp, đường cũ | 5 | 19.143.567 | 19.143.567 | 0 | 0,20 → 0,24 MB/s | 0,22 → 0,26 MB/s |

MB/s tính theo điểm ảnh đã bung, một luồng. Cột "trước" chỉ đo lại trên 7 ảnh (4, 2 và 1 ảnh theo thứ tự ba hàng), chạy xen kẽ với bản mới; cột "sau" đo trên mọi ảnh. So từng ảnh trong 7 ảnh đó:

| Ảnh | Nén nhanh hơn | Giải nhanh hơn |
|---|---:|---:|
| Gregorio_004 | 2,06 lần | 2,47 lần |
| Gregorio_003 | 2,12 lần | 2,68 lần |
| Gregorio_001 | 2,39 lần | 2,09 lần |
| Haukelivegen | 2,09 lần | 2,07 lần |
| raw-0006 | 2,76 lần | 2,25 lần |
| raw-0030 | 2,17 lần | 2,09 lần |
| Iceland-Dock (đường cũ) | 1,11 lần | 1,06 lần |

- Một ảnh 12 megapixel mất khoảng 60–85 giây mỗi chiều, trước đây khoảng 150–190 giây trong cùng điều kiện.
- Từng ảnh đi đường mới đổi từ −2,13% tới +0,50%. `pp` vẫn nhỏ hơn JPEG XL `-e 9` ở cả 21 ảnh. 14 ảnh 8 bit nay giảm 43,1%, trước là 42,8%.
- RAM giải tối đa của ảnh đi đường mới là 204 MB. RAM nén tối đa 331 MB.
- Cả 21 ảnh khôi phục đúng từng byte.

**JPEG XL vẫn nhanh hơn nhiều khi giải**: dưới 10 giây mỗi ảnh.

## Nhận định cũ bị sai

Báo cáo trước và ROADMAP từng viết rằng gần một nửa thời gian nằm ở một phép giải bình phương tối thiểu. **Câu đó sai.** `gprof` không nhận tên hàm có đuôi `.avx2`, nên gán thời gian của hàm chính cho hàm đứng ngay trước nó. Đo lại bằng cách lấy mẫu địa chỉ lệnh:

| Phần việc (mẩu 900 × 700, nén) | Phần thời gian |
|---|---:|
| Tìm dòng trong bảng ngữ cảnh, chủ yếu là chờ bộ nhớ | 22% |
| Đọc, trộn và học từ 60 đầu vào của bảng đó | 41% |
| Phép giải bình phương tối thiểu | 1% |
| Còn lại | 36% |

Tức chỗ tốn là **bảng ngữ cảnh**, không phải phép giải.

## Đã đổi gì

1. **Bỏ các ngữ cảnh không giúp ảnh chụp.** Ảnh chụp có nhiễu, hầu như không cụm điểm nào lặp lại. Thử tắt từng ngữ cảnh: 6 trong 20 cái là đủ, phần lớn chỉ cần một cách nhìn thay vì ba.
2. **Không hỏi điều đã chắc.** Ở bốn bit cao của mỗi giá trị, nếu các phép ngoại suy cho một phía chắc hơn 1.024 lần thì bit đó đi đường tắt. Làm vậy cả với bốn bit thấp thì file lớn thêm 0,44% thay vì 0,11%, nên không làm.
3. **Căn bảng theo dòng cache.** Mỗi dòng 64 byte trước đây vắt qua hai dòng cache. Phần này giúp cả đường cũ nhanh thêm khoảng 5–10% mà archive không đổi một byte.
4. **Gọi bộ nhớ sớm** cho nửa sau của giá trị, theo dự đoán của nửa đầu.

## Ảnh nào đi đường mới

Ảnh từ 16.384 điểm, 8 hoặc 16 bit, và quá nửa số cặp (điểm bên trái, điểm phía trên) chưa gặp gần đây. Ảnh xám ít giá trị nên xét thêm hai điểm nữa. Tranh vẽ, ảnh màn hình và biểu tượng vẫn đi đường cũ, vì ở đó các ngữ cảnh bị bỏ rất có ích: thử ép đi đường mới thì chúng lớn thêm tới 44%.

**Năm ảnh chụp không qua ngưỡng** (Iceland-Dock, Atlantic_wave, Rainbow_lightbulb, Yellow_Jacket, Fuji_san): chúng có nhiều cặp điểm lặp lại. Trên ảnh dùng để chỉnh, loại này lớn thêm khoảng 1–4% nếu ép đi đường mới. Ngưỡng được chọn trước khi đo và không sửa theo bộ đo.

## Chỉnh trên ảnh nào

Ngữ cảnh, ngưỡng và trọng số khởi đầu được chọn trên 20 mẩu cắt từ ảnh ngoài bộ đo (12 ảnh JPEG đã bung và 8 ảnh RAW khác của bộ HDR+), cùng 71 mẩu tranh và ảnh giao diện từ bộ `tune` và 143 hình nền PNG khác. Trên 20 mẩu đó file nhỏ đi 0,06%.

## Các bộ khác

Vài ảnh giao diện có nhiễu hay bóng đổ cũng đi đường mới. Số byte trước và sau:

| Bộ | Số file | Trước | Sau | Đổi | File đổi archive |
|---|---:|---:|---:|---:|---:|
| 87 ảnh giao diện giữ riêng | 87 | 2.769.426 | 2.779.976 | +0,38% | 10 |
| 55 ảnh từ PyPI | 55 | 1.626.762 | 1.628.723 | +0,12% | 5 |
| Bộ dùng để chỉnh | 75 | 1.236.594 | 1.236.224 | −0,03% | 4 |
| File Office thật | 87 | 6.447.288 | 6.448.576 | +0,02% | 4 |

Bộ 87 ảnh giao diện vì thế giảm 49,90% thay vì 50,09%. Ảnh lớn thêm nhiều nhất là `plasma-09`, 4,0%. Ở 15 ảnh có archive đổi trong hai bộ đầu, `pp` vẫn nhỏ hơn JPEG XL và WebP. Mọi file có archive đổi đều khôi phục đúng.

## Định dạng và kiểm tra

- **Archive cũ vẫn giải được.** Archive ghi rõ ảnh nào dùng mô hình nào. Bản `pp` cũ không giải được archive có ảnh đi đường mới.
- 133/133 test đạt, thêm một test so với trước: ảnh có nhiễu ở mọi loại màu, và một archive ảnh chụp tạo bằng bản cũ. Bản dò lỗi bộ nhớ (clang, ASan và UBSan) cũng đạt 133/133.
- Năm bản dựng (gcc có và không AVX2, clang, ARM64, s390x big-endian; hai bản sau qua giả lập) cho archive trùng từng byte trên 15 file.
- Fuzz phần này: khoảng 43.600 lượt, không lỗi. Bốn archive hỏng cỡ 300 byte giải mất 1,6–2,7 giây; giới hạn này có từ trước, archive chậm nhất đã biết mất 4,5 giây. Bản fuzz cho cả ảnh nhỏ đi đường mới, vì đầu vào của nó tối đa 6.000 byte.

## Giới hạn của phép đo

- Máy ảo 4 nhân, chạy 4 việc cùng lúc; thời gian sai số khoảng 5–10%. Hôm nay máy chậm hơn lúc viết báo cáo trước, nên chỉ so tốc độ trong bảng trên, đừng so giữa hai báo cáo.
- Chưa đo tốc độ trên ARM và macOS.
