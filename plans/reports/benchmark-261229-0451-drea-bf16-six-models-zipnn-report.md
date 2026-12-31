# Codec trọng số bfloat16: sáu mô hình, so với ZipNN

Ngày 29/12/2026 · nhánh `bf16-codec`, commit `50f7acd` · tiếp theo [báo cáo trên một mô hình](benchmark-261229-0251-drea-bf16-weights-codec-report.md)

**Kết quả:** trên sáu mô hình thuộc năm họ, tổng 21,3 GB, drea làm file nhỏ đi 34,38–34,49%, ZipNN 33,29–33,66%. File của drea nhỏ hơn của ZipNN từ 1,19% đến 1,81%, tính gộp là 1,50%. Đổi lại ZipNN nén nhanh hơn 2,1–4,1 lần và giải nhanh hơn 4,6–9,8 lần; drea dùng 130 MB RAM bất kể cỡ file, ZipNN dùng từ 1,9 đến 15,3 GB. Mọi file giải ra đều trùng bản gốc.

## Từ dùng trong báo cáo

- **Trọng số, bfloat16, safetensors, tensor, archive:** như ở báo cáo trước. Trọng số là các con số mô hình học được; bfloat16 là cách ghi mỗi số trong 16 bit; safetensors là định dạng file mô hình; tensor là một mảng số; archive là file đã nén.
- **ZipNN:** thư viện nén mô hình không mất dữ liệu của IBM và các cộng tác viên, kho `github.com/zipnn/zipnn`. Nó tách mỗi trọng số thành byte chứa số mũ và byte còn lại, rồi nén byte số mũ bằng mã Huffman (mã ngắn cho giá trị hay gặp).
- **RAM đỉnh:** lượng bộ nhớ lớn nhất chương trình dùng trong lúc chạy.

## Đo trên gì

| | |
|---|---|
| Mô hình | sáu mô hình dưới đây, tải từ huggingface.co ngày 29/12/2026; SHA-256 của bảy file mới tải trùng số Hugging Face công bố |
| drea | bản dựng tại commit `50f7acd`, lệnh `drea c --no-verify file out`, mọi thứ mặc định |
| ZipNN | bản 0.5.4 từ PyPI, dựng từ mã nguồn trên Python 3.12 với torch 2.5.1 (bản torch mới nhất, 2.16.0, làm ZipNN lỗi khi nạp) |
| Cách gọi ZipNN | đúng như script `scripts/zipnn_compress_file.py` của họ: `ZipNN(bytearray_dtype="bfloat16", is_streaming=False, streaming_chunk=1 MiB, method="HUFFMAN", threads=None)`, nén cả file như một dãy byte |
| Máy | Apple M5 Pro, 18 nhân, 48 GB RAM |

| Mô hình | Số file | Tensor | Trong đó ma trận | Trọng số | drea: bit mỗi trọng số | ZipNN: bit mỗi trọng số |
|---|---:|---:|---:|---:|---:|---:|
| Qwen2.5-1.5B-Instruct | 1 | 338 | 197 | 1.543.714.304 | 10,499 | 10,639 |
| SmolVLM-256M-Instruct (có phần nhìn ảnh) | 1 | 471 | 287 | 256.484.928 | 10,489 | 10,669 |
| TinyLlama-1.1B-Chat-v1.0 | 1 | 201 | 156 | 1.100.048.384 | 10,488 | 10,630 |
| SmolLM2-1.7B-Instruct | 1 | 218 | 169 | 1.711.376.384 | 10,488 | 10,614 |
| Qwen2-VL-2B-Instruct (có phần nhìn ảnh) | 2 | 729 | 328 | 2.208.985.600 | 10,490 | 10,638 |
| Phi-4-mini-instruct | 2 | 194 | 129 | 3.836.021.760 | 10,481 | 10,674 |

Mọi tensor trong cả tám file đều là bfloat16. drea tự nhận ra cả tám file mà không cần tuỳ chọn, và mọi khối đều dùng phương pháp 13.

## Cỡ file

Số trong ngoặc là mức nhỏ đi so với file gốc.

| Mô hình | File gốc (byte) | drea | ZipNN | drea trước đây (`-k lz`) | drea nhỏ hơn ZipNN |
|---|---:|---:|---:|---:|---:|
| Qwen2.5-1.5B-Instruct | 3.087.467.144 | 2.025.960.762 (34,38%) | 2.052.914.054 (33,51%) | 2.164.946.567 (29,88%) | 1,31% |
| SmolVLM-256M-Instruct | 513.028.808 | 336.298.398 (34,45%) | 342.039.595 (33,33%) | 360.953.444 (29,64%) | 1,68% |
| TinyLlama-1.1B-Chat-v1.0 | 2.200.119.864 | 1.442.119.051 (34,45%) | 1.461.652.872 (33,56%) | 1.543.217.759 (29,86%) | 1,34% |
| SmolLM2-1.7B-Instruct | 3.422.777.952 | 2.243.588.540 (34,45%) | 2.270.515.697 (33,66%) | 2.399.829.451 (29,89%) | 1,19% |
| Qwen2-VL-2B-Instruct | 4.418.050.768 | 2.896.485.830 (34,44%) | 2.937.267.516 (33,52%) | 3.095.195.995 (29,94%) | 1,39% |
| Phi-4-mini-instruct | 7.672.066.216 | 5.025.667.514 (34,49%) | 5.118.192.496 (33,29%) | 5.391.216.992 (29,73%) | 1,81% |
| **Cộng sáu mô hình** | 21.313.510.752 | **13.970.120.095 (34,45%)** | 14.182.582.230 (33,46%) | 14.955.360.208 (29,83%) | **1,50%** |

Ba điều rút ra:

- **Kết quả trên Qwen không phải may mắn.** Mức giảm của drea nằm trong một dải rất hẹp, 34,38–34,49%, trên cả sáu mô hình, kể cả hai mô hình có phần nhìn ảnh.
- **drea thắng ZipNN ở cả sáu mô hình, nhưng ít:** 1,2–1,8%, tức khoảng 0,13–0,19 bit mỗi trọng số. Với Phi-4-mini, đó là 92,5 MB trên 7,67 GB.
- **Cả hai đều sát trần.** Phần drea lấy thêm được đến từ việc đoán số mũ theo hàng và cột; phần dấu và phần lẻ thì không công cụ nào nén được.

## Tốc độ và bộ nhớ

Đo lúc máy rảnh (tải trung bình 2,9 trước khi đo), cả hai công cụ đều đi từ file đến file: đọc file, nén, ghi archive; rồi đọc archive, giải, ghi file. Mỗi file chạy ba lượt, lấy lượt giữa; thời gian tính bằng giây. File gốc đã nằm sẵn trong bộ nhớ đệm của hệ điều hành cho cả hai. drea dùng 18 luồng, ZipNN tự chọn 16 luồng.

| Mô hình | drea nén | drea nén, có kiểm lại | drea giải | ZipNN nén | ZipNN giải | ZipNN nhanh hơn khi nén | ZipNN nhanh hơn khi giải | RAM đỉnh drea | RAM đỉnh ZipNN |
|---|---:|---:|---:|---:|---:|---:|---:|---:|---:|
| Qwen2.5-1.5B-Instruct | 3,45 | 7,36 | 4,14 | 1,32 | 0,51 | 2,6 lần | 8,1 lần | 130 MB | 10,6 GB |
| SmolVLM-256M-Instruct | 0,56 | 1,24 | 0,66 | 0,14 | 0,07 | 4,1 lần | 9,8 lần | 130 MB | 1,9 GB |
| TinyLlama-1.1B-Chat-v1.0 | 2,35 | 5,24 | 2,93 | 0,58 | 0,32 | 4,1 lần | 9,0 lần | 131 MB | 7,6 GB |
| SmolLM2-1.7B-Instruct | 3,87 | 8,41 | 4,70 | 1,32 | 0,62 | 2,9 lần | 7,6 lần | 131 MB | 11,7 GB |
| Qwen2-VL-2B-Instruct | 4,88 | 10,54 | 5,92 | 1,64 | 1,07 | 3,0 lần | 5,5 lần | 132 MB | 13,6 GB |
| Phi-4-mini-instruct | 8,16 | 18,05 | 10,32 | 3,93 | 2,27 | 2,1 lần | 4,6 lần | 132 MB | 15,3 GB |
| **Cộng** | 23,28 | 50,83 | 28,67 | 8,92 | 4,86 | 2,6 lần | 5,9 lần | | |

Cách đọc bảng:

- **"drea nén"** là lệnh có `--no-verify`. **Lệnh mặc định** của drea giải lại archive vừa ghi và so với bản gốc trước khi báo xong, nên mất gấp khoảng hai lần; đó là cột "có kiểm lại", đo một lượt.
- **Thời gian của ZipNN** không gồm việc khởi động Python và nạp thư viện, đo riêng là 0,9 giây mỗi lần chạy. ZipNN không tự kiểm lại sau khi nén.
- **Tính gộp 21,3 GB:** drea nén 0,92 GB mỗi giây và giải 0,74 GB mỗi giây; ZipNN nén 2,39 GB mỗi giây và giải 4,38 GB mỗi giây.

Ba điều rút ra:

- **ZipNN nén nhanh hơn 2,1–4,1 lần và giải nhanh hơn 4,6–9,8 lần.** drea mã hoá từng bit bằng bộ mã số học; ZipNN tra bảng Huffman cho một nửa số byte và chép nửa còn lại.
- **Với ZipNN, phần lớn thời gian là đọc và ghi đĩa.** Trên Qwen, lượt giữa của ZipNN giải mất 0,05 giây để giải, 0,11 giây để đọc và 0,35 giây để ghi. Nghĩa là không công cụ nào đi từ file đến file nhanh hơn ZipNN bao nhiêu nữa; khoảng cách còn lại là phần drea có thể rút ngắn.
- **drea dùng 130–132 MB bất kể cỡ file**, vì nó xử lý từng khối 4 MB. ZipNN, gọi theo script của họ, nạp cả file: 1,9 GB cho file 0,5 GB và 15,3 GB cho file 4,9 GB. ZipNN có chế độ đọc theo dòng (`is_streaming`); RAM ở chế độ đó chưa đo.

Lượt đo đầu tiên, lúc máy đang bận việc khác, cho cùng thứ bậc nhưng chậm hơn và thất thường hơn (drea giải Qwen mất 17 giây thay vì 4); các con số đó không dùng trong báo cáo này.

## Phép thử nhiễu trên mô hình thật

drea coi sáu bit thấp của mỗi trọng số là nhiễu và chép nguyên; đoạn nào không giống nhiễu thì nó để như byte thường. Trên sáu mô hình, số byte bị coi là không phải nhiễu là:

| Mô hình | Tensor không qua phép thử | Số byte | Là gì |
|---|---:|---:|---|
| Qwen2.5-1.5B-Instruct | 2 | 6.144 | vectơ chuẩn hoá lớp |
| SmolVLM-256M-Instruct | 4 | 6.144 | vectơ chuẩn hoá lớp |
| TinyLlama-1.1B-Chat-v1.0 | 11 | 45.056 | vectơ chuẩn hoá lớp |
| SmolLM2-1.7B-Instruct | 17 | 69.632 | vectơ chuẩn hoá lớp |
| Qwen2-VL-2B-Instruct | 12 | 54.272 | vectơ chuẩn hoá lớp và ba vectơ bias của phần nhìn ảnh |
| Phi-4-mini-instruct | 29 | 178.176 | vectơ chuẩn hoá lớp |

Tổng cộng 359.424 byte trên 21,3 GB, dưới 0,002%. Các vectơ này chỉ có vài chục đến vài trăm giá trị khác nhau, nên việc đẩy chúng sang đường `lz` là đúng. Bảng này tính trên cả tensor bằng một script riêng; drea thì xét từng đoạn trong mỗi khối, nên con số của nó có thể lệch chút ít.

## Chưa kiểm

- **Thời gian trên máy khác và trên đĩa chậm hơn;** mới đo trên một máy, file đã nằm trong bộ nhớ đệm.
- **ZipNN ở các chế độ khác:** `method="ZSTD"` (cần thêm gói `zstandard`, chưa cài), chế độ đọc theo dòng, và chế độ giữ file ở dạng safetensors nạp được. `method="AUTO"` đã thử trên Qwen và cho đúng cùng cỡ với `HUFFMAN`.
- **`zstd` và `xz`** trên năm mô hình mới; mới có trên Qwen ở báo cáo trước.
- **Mô hình không phải mô hình ngôn ngữ:** mô hình khuếch tán, mô hình giọng nói. Hai mô hình có phần nhìn ảnh là gần nhất.
- **Mô hình lớn hơn 8 GB,** và mô hình mà bfloat16 không chiếm toàn bộ file.
- **DFloat11** vẫn chưa chạy. dxw đã được so trên Qwen2.5-3B-Instruct, xem [báo cáo ngày 31/12](benchmark-261231-0259-drea-bf16-dxw-qwen3b-report.md).

## Chỗ trống cần điền

1. **Hướng tiếp theo, biết rằng ZipNN nhanh hơn 2–10 lần?**
   - A. Giữ hướng "nhỏ nhất, ít RAM, một file thực thi không phụ thuộc gì"; không đuổi theo tốc độ.
   - B. Làm thêm một đường nhanh (mã hoá số mũ bằng bảng thay cho từng bit) để gần tốc độ ZipNN, chấp nhận lớn hơn khoảng 1,5%.
   - C. Thêm kiểu float16 và float32 trước.
2. **Nếu làm đường nhanh, có làm bản thử để đo trước khi đụng tới định dạng không?**
   - A. Có: đo tốc độ và cỡ thật của bản thử, rồi mới quyết. *(khuyến nghị)*
   - B. Không: làm thẳng vào drea.
