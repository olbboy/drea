# Vá Excel và GIF: `drea` nhỏ hơn bao nhiêu

Ngày 30/12/2026, chip Apple, macOS. Phần "Câu hỏi" và "Mốc" viết **trước** khi đo bộ giữ riêng.

## Câu hỏi

[Lần so với paq8px và precomp](benchmark-261230-1156-drea-vs-paq8px-precomp-report.md) cho thấy hai chỗ `drea` còn thua: file Excel, và ảnh GIF mà nó chưa biết mở. Sửa hai chỗ đó thì còn thua không?

Mọi chỉnh sửa chỉ dựa trên 188 file **tune** (file được phép xem khi chỉnh). 84 file **hold** (file giữ riêng, không xem khi chỉnh) chỉ đo một lần, sau khi mã đã xong.

## Mốc

| Việc | Đạt khi |
|---|---|
| Excel, 28 file giữ riêng | nhỏ hơn bản cũ ít nhất 4%, và không file nào lớn thêm quá 1% |
| Word và PowerPoint, 56 file giữ riêng | tổng không lớn thêm |
| `issue_51265_2.docx` (gần như chỉ có một ảnh GIF) | không lớn hơn đối thủ, 247.386 byte |
| An toàn | cả 84 file khôi phục đúng từng byte; archive cũ vẫn giải được |

---

## Kết luận

**Đạt cả bốn mốc.** Trên 84 file giữ riêng, `drea` nhỏ hơn bản cũ 4,7%, không file nào lớn thêm, và tổng Excel chuyển từ thua đối thủ 9,5% sang thắng 5,4%. Đối thủ là precomp mở file rồi paq8px `-8T` nén; số của nó lấy lại từ [báo cáo trước](benchmark-261230-1156-drea-vs-paq8px-precomp-report.md), không đo lại.

| Loại file | Bản cũ (byte) | Bản mới | Thay đổi | Đối thủ | Bản mới so với đối thủ |
|---|---:|---:|---:|---:|---:|
| Excel, 28 file | 600.137 | **518.352** | −13,6% | 547.920 | nhỏ hơn 5,4% |
| Word, 30 file | 1.540.655 | **1.341.309** | −12,9% | 1.552.026 | nhỏ hơn 13,6% |
| PowerPoint, 26 file | 4.223.440 | **4.205.438** | −0,4% | 4.769.726 | nhỏ hơn 11,8% |
| Cả 84 file | 6.364.232 | **6.065.099** | −4,7% | 6.869.672 | nhỏ hơn 11,7% |

| Mốc | Kết quả |
|---|---|
| Excel nhỏ hơn ít nhất 4%, không file nào lớn thêm quá 1% | đạt: 13,6%, không file nào lớn thêm |
| Word và PowerPoint không lớn thêm | đạt |
| `issue_51265_2.docx` không lớn hơn 247.386 byte | đạt: 221.646 |
| Khôi phục đúng 84 file, archive cũ còn giải được | đạt |

Thời gian không đổi: bản mới tốn 85,2 giây CPU để nén và 86,5 giây để giải cả bộ, bản cũ 86,7 và 86,7.

## Đọc con số này thế nào cho đúng

- **Phần lớn lợi nằm ở vài file.** Ba bảng tính (`bug62181.xlsx`, `57181.xlsm`, `65016.xlsx`) chiếm 78% phần Excel giảm được. Bỏ ba file đó, Excel giảm 4,5%; file Excel ở giữa bảng xếp hạng chỉ giảm 2,7%. Phần Word giảm được gần như đều là một ảnh GIF; bỏ file đó thì Word giảm 1,7%.
- **Bộ giữ riêng không còn hoàn toàn mới.** Chính nó cho biết Excel và GIF là chỗ yếu, nên hướng sửa đã được chọn theo nó. Nội dung các file và mọi con số chỉnh thì không lấy từ đó. Muốn chắc hơn cần file từ một nguồn khác.
- **Đối thủ vẫn hơn ở 19 trong 84 file** (trước là 26), trong đó 13 file Excel (trước là 17). `65016.xlsx` còn lớn hơn 24%, `57181.xlsm` 12,7%, `bug62181.xlsx` 6,1%.
- **Lợi thế trên tổng vẫn dựa nhiều vào một file.** `KEY02.pptx` có tấm JPEG lớn mà paq8px không nhận ra, và `drea` biết sẵn khuôn mẫu Office còn paq8px thì không. Báo cáo trước giải thích cả hai. Chưa làm lại phép so "cùng khuôn mẫu" với bản mới.

## Đã sửa gì

1. **Không còn nhận nhầm bảng tính.** `drea` có một bước dò "dữ liệu có hàng dài cố định". Bảng tính lớn trông giống như vậy, nên bị chuyển sang cách nén đó và mất phần hiểu XML (chữ có thẻ, ruột của file Office). Giờ XML trong file Office không qua bước dò này.
2. **Đọc bảng theo cột** (`src/cm_grid.h`). Mô hình biết ô cùng cột ở hàng trên ghi gì, và số kế tiếp nếu cột đang đếm đều. Các con số học cũng nhanh hơn với loại file này.
3. **Mở ảnh GIF** (`src/gif_lzw.c`). Lớp nén LZW của GIF được gỡ ra, điểm ảnh nén bằng mô hình của PNG, và cách bộ nén gốc đã chọn được ghi lại để dựng đúng từng byte. Ảnh nào không dựng lại được thì để nguyên. File `.gif` đứng riêng cũng được tự nhận.

Trên 400 ảnh GIF có sẵn trong máy này (20,0 MB), bản cũ còn 18,5 MB, bản mới 5,9 MB. 19 ảnh không mở được, trong đó 7 ảnh có các khối dữ liệu dài ngắn không đều.

## Đã kiểm gì

- 166 phép thử đạt trên bản thường và bản dò lỗi bộ nhớ. 2.720 archive bị cố ý phá, không cái nào cho ra dữ liệu sai.
- Khoảng 45.000 lượt đưa dữ liệu phá ngẫu nhiên vào phần mở và ghép file, bản dò lỗi bộ nhớ, không lỗi. Đây là bộ phá tự viết, không theo dõi độ phủ, vì trình dịch trên máy này không có libFuzzer.
- 213 file cho archive trùng từng byte giữa bản ARM và bản x86, có và không có lệnh AVX2. Bản x86 chạy qua Rosetta, chưa chạy trên máy x86 thật.
- 351 file khác (PNG, JPEG, zip và gzip không chứa file Office) cho archive y như bản cũ. 12 file nhỏ tự sinh có chứa docx thay đổi: 11 file nhỏ đi 1–66 byte, một file lớn thêm 3 byte.
- Một lượt rà độc lập không thấy lỗi an toàn hay sai dữ liệu. Nó tìm ra một chỗ nén kém đi: dữ liệu nhị phân nằm trong file Office lớn hơn 1,6–4%. Chỗ này đã sửa trước khi đo bộ giữ riêng và có phép thử canh. Ảnh BMP trong docx vẫn lớn hơn bản cũ 0,2%.

**Chưa kiểm:** `make bench-max-check` (bộ file của nó không có trên máy này), libFuzzer, Windows và Linux.

## Tương thích

Archive mới của GIF và file Office cần `drea` từ hôm nay trở đi; bản cũ từ chối chứ không giải sai. Archive cũ vẫn giải như trước.

## Câu hỏi còn mở

- Kết quả có giữ được trên file Office từ một nguồn khác không? Cả 84 file đều từ Apache POI.
- `65016.xlsx` còn kém 24% vì sao? Chưa mở ra xem, vì nó thuộc bộ giữ riêng.

Số từng file: [benchmark-261230-drea-excel-gif.csv](benchmark-261230-drea-excel-gif.csv).
