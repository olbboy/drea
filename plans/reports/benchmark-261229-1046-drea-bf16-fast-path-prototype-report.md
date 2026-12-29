# Bản thử đường nhanh cho trọng số bfloat16

Ngày 29/12/2026 · bản thử nằm ngoài kho, chưa có dòng mã nào vào drea · tiếp theo [báo cáo sáu mô hình](benchmark-261229-0451-drea-bf16-six-models-zipnn-report.md)

**Kết quả:** một cách mã hoá tra bảng cho file chỉ lớn hơn drea hiện tại 0,55%, vẫn nhỏ hơn ZipNN 0,96%, mà nén nhanh hơn drea 5,4 lần và giải nhanh hơn 6,0 lần. So với ZipNN, nó nén nhanh gấp đôi và giải ngang bằng, với 153 MB RAM. Đây là số của một bản thử chưa có các lớp bảo vệ của drea; đặt vào drea sẽ chậm hơn một ít, chưa đo.

## Từ dùng trong báo cáo

- **drea hiện tại:** cách nén trọng số đang nằm trong pull request olbboy/drea#33. Nó đoán số mũ theo hàng và cột, rồi mã hoá từng bit bằng bộ mã số học.
- **Bộ mã tra bảng:** thay vì mã hoá từng bit, mỗi trọng số được mã hoá bằng một lần tra bảng. Bản thử dùng loại bảng cùng họ với bộ mã trong `zstd`, cho mã dài không cần tròn bit như Huffman.
- **Ký hiệu:** phần của mỗi trọng số được đưa qua bảng. Ở bản thử là 10 bit: 8 bit số mũ và 2 bit cao nhất của phần lẻ. Dấu và 5 bit thấp còn lại là nhiễu, được chép nguyên.

## Bản thử làm gì

Một file C 284 dòng, không dùng thư viện ngoài. Nó chép nguyên phần header của file safetensors, cắt phần trọng số thành các khối 4 MB, và với mỗi khối:

1. Đếm tần suất của 1.024 ký hiệu có thể có trong khối đó.
2. Dựng một bảng 16.384 ô theo tần suất và ghi bảng tần suất vào đầu khối.
3. Mã hoá mỗi trọng số bằng một lần tra bảng; 6 bit nhiễu của bốn trọng số được gói vào ba byte.

Các khối chạy song song, mỗi luồng một khối, giống cách drea đang làm. Bản thử không đọc bản đồ tensor, không đoán theo hàng và cột.

## Cỡ file

Số trong ngoặc là mức nhỏ đi so với file gốc. Mọi file giải ra trùng bản gốc từng byte, cả với 18 luồng và 1 luồng.

| Mô hình | drea hiện tại | Bản thử | ZipNN | Bản thử so với drea | Bản thử so với ZipNN |
|---|---:|---:|---:|---:|---:|
| Qwen2.5-1.5B-Instruct | 2.025.960.762 (34,38%) | 2.033.707.666 (34,13%) | 2.052.914.054 (33,51%) | lớn hơn 0,38% | nhỏ hơn 0,94% |
| SmolVLM-256M-Instruct | 336.298.398 (34,45%) | 339.086.480 (33,90%) | 342.039.595 (33,33%) | lớn hơn 0,83% | nhỏ hơn 0,86% |
| TinyLlama-1.1B-Chat-v1.0 | 1.442.119.051 (34,45%) | 1.447.871.828 (34,19%) | 1.461.652.872 (33,56%) | lớn hơn 0,40% | nhỏ hơn 0,94% |
| SmolLM2-1.7B-Instruct | 2.243.588.540 (34,45%) | 2.248.355.254 (34,31%) | 2.270.515.697 (33,66%) | lớn hơn 0,21% | nhỏ hơn 0,98% |
| Qwen2-VL-2B-Instruct | 2.896.485.830 (34,44%) | 2.908.106.479 (34,18%) | 2.937.267.516 (33,52%) | lớn hơn 0,40% | nhỏ hơn 0,99% |
| Phi-4-mini-instruct | 5.025.667.514 (34,49%) | 5.069.477.414 (33,92%) | 5.118.192.496 (33,29%) | lớn hơn 0,87% | nhỏ hơn 0,95% |
| **Cộng** | 13.970.120.095 (34,45%) | 14.046.605.121 (34,10%) | 14.182.582.230 (33,46%) | lớn hơn 0,55% | nhỏ hơn 0,96% |

Bản thử nhỏ hơn ZipNN vì nó đưa cả 2 bit cao của phần lẻ vào ký hiệu và dùng mã không cần tròn bit. Nó lớn hơn drea hiện tại vì không đoán theo hàng và cột.

## Tốc độ và bộ nhớ

Thời gian tính bằng giây, đi từ file đến file, lượt giữa của ba lượt, file gốc đã nằm trong bộ nhớ đệm. Số của drea và ZipNN lấy từ lượt đo cùng buổi sáng, khoảng 15 phút trước, ở báo cáo sáu mô hình. drea và bản thử dùng 18 luồng, ZipNN 16 luồng.

| Mô hình | Nén: drea | Nén: bản thử | Nén: ZipNN | Giải: drea | Giải: bản thử | Giải: ZipNN | RAM đỉnh bản thử | Bản thử nén, 1 luồng | Bản thử giải, 1 luồng |
|---|---:|---:|---:|---:|---:|---:|---:|---:|---:|
| Qwen2.5-1.5B-Instruct | 3,45 | 0,52 | 1,32 | 4,14 | 0,57 | 0,51 | 153 MB | 3,9 | 2,0 |
| SmolVLM-256M-Instruct | 0,56 | 0,10 | 0,14 | 0,66 | 0,09 | 0,07 | 153 MB | 0,7 | 0,3 |
| TinyLlama-1.1B-Chat-v1.0 | 2,35 | 0,43 | 0,58 | 2,93 | 0,55 | 0,32 | 154 MB | 2,9 | 1,5 |
| SmolLM2-1.7B-Instruct | 3,87 | 0,61 | 1,32 | 4,70 | 0,76 | 0,62 | 153 MB | 4,4 | 2,3 |
| Qwen2-VL-2B-Instruct | 4,88 | 0,97 | 1,64 | 5,92 | 0,92 | 1,07 | 154 MB | 5,7 | 3,0 |
| Phi-4-mini-instruct | 8,16 | 1,66 | 3,93 | 10,32 | 1,89 | 2,27 | 155 MB | 10,2 | 5,2 |
| **Cộng** | 23,28 | 4,29 | 8,92 | 28,67 | 4,78 | 4,86 | | 27,8 | 14,4 |

- **So với drea hiện tại:** nén nhanh hơn 5,4 lần, giải nhanh hơn 6,0 lần, tính gộp. Bản thử nén 5,0 GB mỗi giây và giải 4,5 GB mỗi giây.
- **So với ZipNN:** nén nhanh hơn 2,1 lần, giải ngang bằng (4,78 so với 4,86 giây). Ở mức này cả hai đều bị giới hạn bởi việc đọc và ghi file.
- **Với 1 luồng:** bản thử nén 0,77 GB mỗi giây và giải 1,48 GB mỗi giây. drea hiện tại với 1 luồng mất 49 giây để nén Qwen và 59 giây để giải (báo cáo đầu tiên); bản thử mất 3,9 và 2,0 giây.
- **RAM:** 153–155 MB khi nén, 130–132 MB khi giải, không phụ thuộc cỡ file.

## Bản thử còn thiếu gì so với drea

Các mục dưới đây đều làm bản thật chậm hơn hoặc lớn hơn bản thử một ít; chưa đo là bao nhiêu.

- **Không có mã kiểm lỗi.** drea ghi CRC-32 của file gốc và kiểm khi giải.
- **Bộ giải tin tưởng dữ liệu vào.** drea phải từ chối archive hỏng mà không đọc tràn bộ nhớ, nên cần thêm kiểm biên ở mỗi bước.
- **Không tự kiểm lại sau khi nén.** Mặc định của drea là giải lại rồi so.
- **Không có phép thử nhiễu và không xử lý riêng số 0, vô cực, NaN.** Với file thưa hoặc có mặt nạ, bản thử sẽ thua xa; drea hiện tại đã xử lý các trường hợp này.
- **Chỉ chạy trên máy little-endian** và chưa qua fuzz, sanitizer hay bộ kiểm thử nào ngoài phép so từng byte trên tám file.

## Chưa kiểm

- **Tốc độ sau khi đặt vào drea,** với đủ các lớp bảo vệ ở trên.
- **Có lấy lại được 0,55% không** nếu thêm việc đoán theo hàng vào ký hiệu. Một ước lượng nhanh trên SmolVLM cho thấy cách đơn giản nhất (trừ đi số mũ trung bình của hàng) không giúp gì.
- **Tăng tốc drea hiện tại mà không đổi định dạng** được bao nhiêu; chưa thử.
- **Máy khác, đĩa chậm hơn, mô hình không phải mô hình ngôn ngữ.**

## Chỗ trống cần điền

1. **Có đưa đường nhanh vào drea không?**
   - A. Có. *(khuyến nghị)*
   - B. Không, giữ một cách nén.
2. **Nếu có, cách nào là mặc định?**
   - A. Đường nhanh là mặc định; cách hiện tại chuyển sang `-x`, tuỳ chọn "nhỏ nhất" mà drea đã có. *(khuyến nghị)*
   - B. Cách hiện tại vẫn là mặc định; đường nhanh bật bằng một tuỳ chọn mới.
3. **Làm ở đâu?**
   - A. Một nhánh và pull request mới, dựng trên nhánh `bf16-codec`. *(khuyến nghị)*
   - B. Thêm thẳng vào pull request olbboy/drea#33.
