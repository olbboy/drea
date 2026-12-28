# PNG kèm lớp vẽ: tìm ra chỗ chậm và sửa

Ngày: 2026-12-28. Tiếp theo [báo cáo tốc độ PNG](benchmark-261228-1300-pied-piper-png-speed-report.md). Số từng ảnh: [CSV](benchmark-261228-png-layers.csv).

## Kết luận

**Nhóm pokerth chậm không phải vì điểm ảnh.** Đó là file lưu từ Adobe Fireworks. Ngoài ảnh nhìn thấy, mỗi file còn chứa mọi lớp vẽ, chia thành ô 128×128 điểm ảnh và nén riêng. Ở một file cùng loại, 81 KB bung ra 2,4 MB, phần lớn là ô gần như trống. `pp` cho từng byte trống đó chạy qua mô hình.

Nay nhóm này nén nhanh hơn **2,63 lần** và giải nhanh hơn 1,80 lần. Nhờ vậy cả bộ 87 ảnh giữ riêng **đạt mốc nhanh gấp đôi**:

| Bộ ảnh, giây CPU | Trước đợt tăng tốc | Bản trên `main` | Bản này | So với đầu đợt |
|---|---:|---:|---:|---:|
| 87 ảnh giữ riêng (`hold`), nén | 171,7 | 92,8 | **83,1** | **2,07 lần** |
| 87 ảnh giữ riêng (`hold`), giải | 109,1 | 80,6 | **75,4** | 1,45 lần |
| 55 ảnh từ PyPI (`other`), nén | 90,7 | 48,8 | 49,2 | 1,84 lần |
| 55 ảnh từ PyPI (`other`), giải | 54,6 | 43,1 | 42,8 | 1,27 lần |
| riêng nhóm pokerth, nén | 19,35 | 18,81 | **7,14** | 2,71 lần |
| riêng nhóm pokerth, giải | 12,18 | 11,95 | **6,63** | 1,84 lần |

Ba bản chạy xen kẽ trên từng ảnh, ba tiến trình một lúc. Hai lần đo cùng một bản lệch nhau khoảng 5–10%.

**Đọc số 2,07 cho đúng:** tôi biết có nhóm chậm này là nhờ đo `hold`. Không ảnh nào của `hold` được dùng để chỉnh, nhưng việc chọn sửa gì thì có chịu ảnh hưởng của nó. `other` không có ảnh Fireworks nào, nên ở đó không được lợi gì và mốc gấp đôi chưa đạt. Với ảnh PNG nói chung, hãy tin số 1,84.

## Hai nguyên nhân

Tìm và chỉnh trên hai ảnh Fireworks khác, lấy từ gói npm `mediaelement`, không nằm trong bộ đo nào:

| | Nén | Giải |
|---|---:|---:|
| Trước | 9,88 | 6,75 |
| Tìm độ dài hàng bằng phép so 128 byte một lượt | 6,60 | 6,71 |
| Chép cả đoạn lặp dài, không chạy mô hình | 3,22 | 3,02 |

1. **Tìm độ dài hàng.** Với mỗi luồng từ 16 KB trở lên, `pp` thử hơn 4.000 độ dài hàng, mỗi lần so tới 48 KB, từng byte một. File Fireworks có hàng chục luồng như thế, nên bước này chiếm 34–40% thời gian nén. Nay vòng so được viết để trình dịch đổi thành lệnh vector. Kết quả không đổi.
2. **Đoạn lặp dài.** Từ 26/12/2026 `pp` đã biết chép cả đoạn lặp, nhưng chỉ làm vậy cho file Office và file bung ra quá lớn. Nay làm thêm khi hơn 1/8 văn bản nằm trong đoạn lặp dài.

## Archive nào thay đổi

- Ảnh PNG đo ở đây: 8 trong 142 ảnh đổi, đúng là 8 ảnh Fireworks, nhỏ đi 537 byte tổng cộng (0,37%).
- 191 file khác (75 ảnh của bộ chỉnh, 103 file mẫu của bộ test, 13 file zip, docx, pptx, whl, tgz và ảnh): 189 file không đổi một byte; hai gói `.tgz` nhỏ đi 26 và 29 byte và nén nhanh hơn.
- **Không cần `pp` mới để giải.** Định dạng không đổi, chỉ là dùng cách đã có cho nhiều file hơn. Bản trước đợt này giải đúng mọi archive mới đã đo.

Ngưỡng 1/8 là chọn bằng tay: dưới mức đó thời gian gần như không đổi, còn archive có khi lớn thêm 2–4 byte.

## Kiểm

| Phép kiểm | Kết quả |
|---|---|
| 217 ảnh PNG nén rồi giải bằng bản mới | đúng hết |
| Archive nào khác bản trước thì giải lại bằng bản cũ | đúng hết |
| gcc, clang, không AVX2, ARM64 và IBM Z giả lập, 20 file có đoạn lặp dài (hai máy giả lập: 18 file) | trùng từng byte |
| `make bench-max-check`, nhóm tổng quát và nhóm gói nén | 28/28 archive trùng bản công bố |
| `make test` | 131/131 (thêm một test, bản trước trượt test này) |
| Cùng bộ test, bản AddressSanitizer + UBSan | 131/131 (test mới chạy riêng) |
| `make test-fuzz` | 40 vòng mỗi mẫu, không lỗi |
| Fuzz có dẫn hướng, 2 × 5 phút, có mẫu ảnh nhiều lớp, 31.830 lượt | không lỗi |

**Fuzz trên CI tìm ra một lỗi của bản trước.** Khi luồng deflate mở đầu bằng một khối rỗng, còn phần sau do Zopfli hoặc 7-Zip nén, `dfl_path.c` tính "con trỏ rỗng + 0". Trên máy thật phép tính này không gây hại, nhưng C không cho phép. Lỗi có từ PR 28. Các lượt chạy ở máy tôi không thấy, một phần vì bản dò lỗi dựng bằng gcc không báo loại này; nay dựng bằng clang như CI. Đã sửa và thêm bốn file gây đúng lỗi này vào bộ test. Archive không đổi trên 75 ảnh và 4 gói đã so. Fuzz lại 3 × 4 phút với các file đó làm mẫu, 39.723 lượt: không lỗi. Một archive hỏng cần 47 giây trong bản fuzz, tức 3,7 giây trên bản thường, ngang bản trước và nằm trong giới hạn an toàn 25n + 4 MB.

## Giới hạn

- `pp` vẫn phải mô hình hoá hết phần lớp vẽ không trống. WebP và JPEG XL bỏ hẳn phần đó, nên với file Fireworks chúng vẫn cho kết quả nhỏ hơn nhiều.
- Chưa mô hình hoá ô vẽ như ảnh thật. Có thể còn lợi về kích thước, nhưng loại file này hiếm: 8 trong 142 ảnh, đều từ một trò chơi.
- Chỉ đo tốc độ trên một máy ảo x86-64. Chưa đo ảnh chụp cỡ lớn.
