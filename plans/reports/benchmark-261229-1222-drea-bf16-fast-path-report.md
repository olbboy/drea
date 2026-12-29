# Đường nhanh cho trọng số bfloat16, bản trong drea

Ngày 29/12/2026 · nhánh `bf16-fast`, dựng trên `bf16-codec` (pull request olbboy/drea#33), chưa commit · tiếp theo [báo cáo bản thử](benchmark-261229-1046-drea-bf16-fast-path-prototype-report.md) và [báo cáo sáu mô hình](benchmark-261229-0451-drea-bf16-six-models-zipnn-report.md)

**Kết quả:** đường nhanh đã nằm trong drea và là mặc định. Trên sáu mô hình (21,3 GB) nó nén trong 6,7 giây và giải trong 5,1 giây, nhanh hơn cách cũ 3,5 lần và 5,7 lần, file lớn hơn cách cũ 0,54% và vẫn nhỏ hơn ZipNN 0,97%. Cách cũ nằm ở `-x`, cho file nhỏ hơn bản sáng nay 554.632 byte. Cả ba mốc của kế hoạch đều đạt. Mọi file giải ra trùng bản gốc từng byte.

## Từ dùng trong báo cáo

- **Tra bảng (phương pháp 14):** cách mới. Mỗi khối 4 MB đếm tần suất của số mũ ghép với hai bit cao của phần lẻ, rồi mã hoá mỗi trọng số bằng một lần tra bảng. Đây là mặc định.
- **Mô hình (phương pháp 13):** cách có từ sáng 29/12. Nó đoán số mũ theo hàng và cột rồi mã hoá từng bit bằng bộ mã số học. Từ nay chỉ chạy khi gọi `-x`, hoặc khi tra bảng từ chối khối.
- **Mô hình tổng quát:** bộ nén byte bất kỳ của `drea -x` (trộn context). Nó không biết gì về trọng số, chạy khoảng 0,5 MB mỗi giây mỗi luồng.
- **drea trước:** bản ở đầu nhánh `bf16-codec`, nơi phương pháp 13 là mặc định.
- **RAM đỉnh:** lượng bộ nhớ lớn nhất tiến trình chiếm, do `/usr/bin/time -l` báo.

## Cỡ file

Số trong ngoặc là mức nhỏ đi so với file gốc.

| Mô hình | File gốc | Mặc định | `-x` | drea trước | ZipNN 0.5.4 |
|---|---:|---:|---:|---:|---:|
| Qwen2.5-1.5B-Instruct | 3.087.467.144 | 2.033.549.497 (34,14%) | 2.025.960.762 (34,38%) | 2.025.960.762 | 2.052.914.054 (33,51%) |
| SmolVLM-256M-Instruct | 513.028.808 | 339.007.375 (33,92%) | 336.298.398 (34,45%) | 336.298.398 | 342.039.595 (33,33%) |
| TinyLlama-1.1B-Chat-v1.0 | 2.200.119.864 | 1.447.744.784 (34,20%) | 1.442.100.218 (34,45%) | 1.442.119.051 | 1.461.652.872 (33,56%) |
| SmolLM2-1.7B-Instruct | 3.422.777.952 | 2.248.214.100 (34,32%) | 2.243.477.272 (34,45%) | 2.243.588.540 | 2.270.515.697 (33,66%) |
| Qwen2-VL-2B-Instruct | 4.418.050.768 | 2.907.843.412 (34,18%) | 2.896.471.651 (34,44%) | 2.896.485.830 | 2.937.267.516 (33,52%) |
| Phi-4-mini-instruct | 7.672.066.216 | 5.069.043.498 (33,93%) | 5.025.257.162 (34,50%) | 5.025.667.514 | 5.118.192.496 (33,29%) |
| **Tổng** | 21.313.510.752 | **14.045.402.666 (34,10%)** | **13.969.565.463 (34,46%)** | 13.970.120.095 (34,45%) | 14.182.582.230 (33,46%) |

- Mặc định lớn hơn drea trước 0,21–0,86% tuỳ mô hình, 0,54% trên tổng. Nó nhỏ hơn ZipNN 0,89–1,00%, 0,97% trên tổng.
- Mặc định nhỏ hơn bản thử 0,009% (bản thử: 14.046.605.121 byte), vì bản thật ghi bảng tần suất gọn hơn.
- `-x` không lớn hơn drea trước ở mô hình nào. Ở ba mô hình nó nhỏ hơn, vì một số khối tra bảng lại thắng mô hình: 34 khối của TinyLlama, 115 của SmolLM2, 13 của Qwen2-VL, 393 của Phi-4.
- Ở mặc định, cả 5.087 khối của sáu mô hình đều đi phương pháp 14: không khối nào bị từ chối.

## Tốc độ

Giây, đi từ file đến file, 18 luồng, số giữa của ba lượt. Cột nén là nén không tự kiểm (`--no-verify`).

| Mô hình | Mặc định, nén / giải | `-x`, nén / giải | drea trước, nén / giải | ZipNN, nén / giải |
|---|---:|---:|---:|---:|
| Qwen2.5-1.5B-Instruct | 0,99 / 0,75 | 4,20 / 4,55 | 3,45 / 4,14 | 1,32 / 0,51 |
| SmolVLM-256M-Instruct | 0,28 / 0,11 | 0,72 / 0,73 | 0,56 / 0,66 | 0,14 / 0,07 |
| TinyLlama-1.1B-Chat-v1.0 | 0,69 / 0,47 | 2,97 / 3,06 | 2,35 / 2,93 | 0,58 / 0,32 |
| SmolLM2-1.7B-Instruct | 1,04 / 0,86 | 4,72 / 4,81 | 3,87 / 4,70 | 1,32 / 0,62 |
| Qwen2-VL-2B-Instruct | 1,38 / 1,04 | 6,72 / 6,97 | 4,88 / 5,92 | 1,64 / 1,07 |
| Phi-4-mini-instruct | 2,36 / 1,82 | 11,31 / 10,53 | 8,16 / 10,32 | 3,93 / 2,27 |
| **Tổng** | **6,73 / 5,05** | 30,64 / 30,65 | 23,28 / 28,67 | 8,92 / 4,86 |

- **So với drea trước:** nén nhanh hơn 3,5 lần, giải nhanh hơn 5,7 lần. Nén có tự kiểm, là cách drea chạy khi không thêm tuỳ chọn, mất 10,96 giây thay vì 50,83 giây, nhanh hơn 4,6 lần.
- **So với ZipNN:** nén nhanh hơn 1,3 lần trên tổng; ZipNN vẫn nén nhanh hơn ở hai mô hình nhỏ nhất. Giải ngang nhau trên tổng (5,05 và 4,86 giây); ZipNN giải nhanh hơn 1,4–1,7 lần ở bốn mô hình nhỏ, drea nhanh hơn 1,25 lần ở Phi-4.
- **Tính ra dung lượng mỗi giây:** mặc định nén 3,2 GB/s và giải 4,2 GB/s với 18 luồng. Với một luồng là 459 và 946 MB/s (46,5 và 22,5 giây cho cả sáu mô hình).
- **`-x`** nén chậm hơn drea trước 1,15–1,3 lần, vì mỗi khối chạy cả hai cách rồi giữ cái nhỏ hơn (đặt cạnh nhau trên Qwen: 4,5 giây so với 3,9 giây). Giải thì như cũ: đặt cạnh nhau trên cùng một archive của Qwen, bản trước giải trong 4,4–4,7 giây và bản mới 4,6–4,7 giây.
- **Lưu ý về thời điểm đo:** số của drea trước và ZipNN đo lúc 10:34, số mới đo lúc 12:43. Buổi trưa máy chậm hơn khoảng 10% (bản trước nén Qwen mất 3,9 giây thay vì 3,45), nên các tỉ lệ "nhanh hơn" ở trên hơi thiệt cho bản mới.

## Bộ nhớ

| | Nén | Giải |
|---|---:|---:|
| Mặc định | 168–229 MB | 131–132 MB |
| `-x` | 235–237 MB | 128–130 MB |
| drea trước | 130–132 MB | 128–130 MB |
| ZipNN | 1,9–15,3 GB | chưa đo riêng |

Nén dùng nhiều hơn trước vì khối nào có trọng số nằm ở nhiều đoạn (do khối bắt đầu giữa một trọng số, hay chứa ranh giới giữa hai tensor) thì gom chúng vào một vùng tạm 4 MB cho mỗi luồng. Bộ giải đặt trọng số thẳng vào chỗ nên không cần vùng tạm.

## Thời gian đi đâu

Lấy mẫu một luồng trên Qwen, ở bản trước khi sửa theo rà soát (các sửa đổi sau đó không đụng vòng lặp chính):

- **Nén:** 61% trong bộ mã tra bảng, 17% trong luồng làm việc của khối (chủ yếu là CRC-32), 13% trong phép thử nhiễu và chia đoạn, 8% đọc ghi.
- **Giải:** 49% trong bộ giải tra bảng, 42% trong luồng làm việc của khối (chủ yếu là CRC-32), 8% đọc ghi.

So với bản thử, nén chậm hơn 1,6 lần (6,73 và 4,29 giây) còn giải bằng nhau (5,05 và 4,78 giây). Phần chênh là những thứ bản thử không có: CRC, phép thử nhiễu, kiểm biên.

## `-x` chọn thế nào, và vì sao

Trước hôm nay, `-x` trên file trọng số chạy phương pháp 13 và mô hình tổng quát cho mọi khối. Giờ mỗi khối chạy phương pháp 13 và 14; mô hình tổng quát chỉ được thử thêm khi hơn 1/16 khối là byte thường, hoặc hơn 1/4 khối là dữ liệu lặp lại. Căn cứ:

- **Trên trọng số thật, mô hình tổng quát thua và rất chậm.** Tôi cắt 24 khối 4 MB từ sáu mô hình, mỗi mô hình bốn chỗ. Mô hình tổng quát mất khoảng 8 giây mỗi khối mỗi luồng, gấp khoảng 80 lần phương pháp 13. Nó thắng ở 4 khối và thua ở 20 khối; tổng lại lớn hơn phương pháp 13 là 0,05% (66.139.826 và 66.109.607 byte). Nếu chạy cả hai rồi giữ cái nhỏ hơn thì 24 khối đó nhỏ đi 0,12%. Trong phép thử này mỗi khối được gắn một header giả với hàng rộng 1.024, nên phương pháp 13 không có hình dạng thật của tensor.
- **Dữ liệu lặp thì mô hình tổng quát thắng đậm**, vì cả hai cách mã hoá trọng số đều coi nó là nhiễu. File thử gồm 600 hàng giống hệt nhau: 398.727 byte ở mặc định, 930 byte với `-x`. Hai tensor giống hệt nhau: 402.434 và 202.606 byte. Hai con số `-x` này bằng đúng bản trước.
- **Trong mô hình thật, dữ liệu lặp có nhưng ít.** Qwen2.5 có 13 khối lặp 6,7–20,8% (vùng bảng từ vựng), Qwen2-VL có 4 khối, TinyLlama có 1 khối; không khối nào quá 21%. Đặt ngưỡng lặp ở 1/16 thay vì 1/4 thì `-x` trên sáu mô hình nhỏ thêm 0,035% (13.964.712.720 byte), nhưng nén mất 73 giây và giải 76 giây thay vì 31 giây, RAM đỉnh lên 1,17 GB.

Cái giá của cách chọn này, so với `-x` của bản trước:

| File thử tự sinh | `-x` bản trước | `-x` bây giờ |
|---|---:|---:|
| `every-value` (đủ 65.536 giá trị xếp tăng dần) | 560 | 61.471 |
| `column-scales` (cột có thang lặp theo chu kỳ) | 480.982 | 542.144 |

Cả hai là dữ liệu tự sinh có quy luật mà mô hình tổng quát học được; tôi chưa gặp dạng này trong mô hình thật. Ở mặc định, các file có thang theo hàng hay cột rõ rệt cũng lớn hơn cách cũ nhiều hơn mức 0,5%: `row-scales` 172.564 so với 135.117 byte, `column-scales` 602.059 so với 542.144 byte.

## Đã kiểm gì

- `make` không cảnh báo với `-Wall -Wextra`. `make test`: 146 mục đạt; trong 2.600 archive bị cố ý phá, không cái nào cho ra dữ liệu sai.
- `make test-san` (ASan và UBSan): 146 mục đạt, chạy trên bản cuối.
- `make test-fuzz`: 17 nhóm, không sập. Thêm 240.000 khối bị phá qua `fuzz-decode` cho hai chế độ.
- Bộ đột biến ngẫu nhiên có ASan và UBSan (thay cho libFuzzer mà clang của Apple không có): 340.000 vòng nén–giải với file bị sửa, 3,3 triệu lượt giải khối hỏng ép về phương pháp 14 và 13. Không sập, không sai. Các lượt này chạy trước lần đổi ngưỡng cuối cùng.
- Archive trùng từng byte giữa `-O0`, `-O2`, `-O3` và giữa 1, 3, 18 luồng trên 126 archive của 63 file thử.
- Sáu mô hình: `cmp` với bản gốc sau khi giải, ở mặc định (18 luồng và 1 luồng) và ở `-x`.
- Hai archive mẫu, mỗi phương pháp một cái, nằm trong `tests/bf16-v1.b64`. Một bản dựng bị tôi cố ý đổi bước rải của bảng thì không giải được archive mẫu, trong khi vẫn tự nén tự giải đúng: đó là lý do cần archive mẫu.

## Rà soát độc lập

Một trợ lý rà soát đọc mã mà không biết kết luận của tôi, tự viết bộ thử riêng. Nó không tìm ra lỗi bộ nhớ hay lỗi sai dữ liệu, và nêu bốn điểm, đều đã sửa:

1. `-x` lớn hơn bản trước rất nhiều trên dữ liệu lặp. Đã thêm phép dò dữ liệu lặp, mô tả ở trên.
2. Không có archive mẫu, nên đổi định dạng mà kiểm thử vẫn qua. Đã thêm.
3. Một phép nhân tràn trên máy 32 bit khiến máy 32 bit và 64 bit có thể chọn hai phương pháp khác nhau cho cùng một khối. Đã đổi sang phép chia tương đương.
4. Bộ chia trạng thái từ chối khối có rất nhiều ký hiệu hiếm, khiến khối đó rơi về phương pháp 13 dù tra bảng làm được. Đã sửa; file thử `many-rare` giữ việc này.

## Chưa kiểm

- Máy big-endian thật, bản 32 bit, Linux và Windows: chưa chạy, vì chưa đẩy gì lên để CI chạy.
- libFuzzer: máy này không có.
- Mới đo trên một máy (Apple M5 Pro, 18 nhân, 48 GB RAM).
- DFloat11 chưa đo.
- Chỗ ước lượng "luôn thử mô hình tổng quát mất khoảng 38 phút cho sáu mô hình" ở dưới là phép tính từ 8 giây mỗi khối, chưa chạy thật.

## Chỗ trống cần điền

1. **`-x` trên trọng số nên làm tới đâu?**
   - A. Như đã làm: phương pháp 13 và 14, mô hình tổng quát chỉ khi khối có nhiều byte thường hoặc lặp hơn 1/4. Sáu mô hình: 31 giây, 34,46%. *Khuyến nghị.*
   - B. Hạ ngưỡng lặp xuống 1/16: nhỏ thêm 0,035%, chậm gấp 2,4 lần, RAM đỉnh 1,17 GB.
   - C. Luôn thử mô hình tổng quát như bản trước: ước lượng nhỏ thêm khoảng 0,1%, mất khoảng 38 phút cho sáu mô hình.
2. **Đưa thay đổi này vào đâu?**
   - A. Nhánh `bf16-fast` và một pull request mới dựng trên `bf16-codec`. *Khuyến nghị:* pull request #33 đã xanh và đang chờ duyệt.
   - B. Thêm vào pull request #33.
3. **Có commit báo cáo bản thử cùng báo cáo này không?**
   - A. Có. *Khuyến nghị:* báo cáo này dẫn tới nó.
   - B. Không.
