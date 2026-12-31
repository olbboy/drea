# Sáu mô hình bfloat16 bằng bản drea chính thức, so với ZipNN

Ngày 1/1/2027 · drea tại `c7b7cc6` ([pull request 41](https://github.com/olbboy/drea/pull/41)), so với `fdd9f2d` và ZipNN 0.5.4 · tiếp theo [báo cáo đưa cách mới vào drea](benchmark-261231-2210-drea-bf16-row-column-default-report.md)

**Kết quả:** trên sáu mô hình, 21,3 GB, drea mặc định làm file nhỏ đi 34,39%, đúng như bản thử đã cho thấy. File nhỏ hơn ZipNN 1,40% và nhỏ hơn drea trước đó 0,44%. Về tốc độ từ file đến file, drea nén nhanh hơn rõ ở mô hình lớn nhất và chậm hơn ở mô hình nhỏ nhất; các trường hợp còn lại, cả nén lẫn giải, chênh lệch nằm trong mức dao động. Mọi file giải ra trùng bản gốc từng byte.

## Từ dùng trong báo cáo

- **Mặc định, `-x`:** hai chế độ của drea. Mặc định tra bảng theo hàng và cột (phương pháp 15). `-x` chạy thêm một mô hình tự học (phương pháp 13) rồi giữ cách nhỏ hơn cho từng khối.
- **ZipNN:** thư viện nén mô hình không mất dữ liệu, `github.com/zipnn/zipnn`.
- **Từ file đến file:** tính cả đọc file vào và ghi file ra đĩa.

## Dung lượng

Byte; số trong ngoặc là mức nhỏ đi so với file gốc. Hai cột cuối so drea mới với drea cũ và với ZipNN.

| Mô hình | drea cũ | drea mới | drea mới, `-x` | ZipNN | So với cũ | So với ZipNN |
|---|---:|---:|---:|---:|---:|---:|
| SmolVLM-256M-Instruct | 339.007.375 (33,92%) | 336.584.834 (34,39%) | 336.291.567 (34,45%) | 342.039.595 (33,33%) | −0,71% | −1,59% |
| TinyLlama-1.1B-Chat-v1.0 | 1.447.744.784 (34,20%) | 1.443.422.070 (34,39%) | 1.442.119.051 (34,45%) | 1.461.652.872 (33,56%) | −0,30% | −1,25% |
| Qwen2.5-1.5B-Instruct | 2.033.549.497 (34,14%) | 2.027.952.212 (34,32%) | 2.025.931.273 (34,38%) | 2.052.914.054 (33,51%) | −0,28% | −1,22% |
| SmolLM2-1.7B-Instruct | 2.248.214.100 (34,32%) | 2.245.517.765 (34,39%) | 2.243.588.248 (34,45%) | 2.270.515.697 (33,66%) | −0,12% | −1,10% |
| Qwen2-VL-2B-Instruct | 2.907.843.412 (34,18%) | 2.900.458.926 (34,35%) | 2.896.464.735 (34,44%) | 2.937.267.516 (33,52%) | −0,25% | −1,25% |
| Phi-4-mini-instruct | 5.069.043.498 (33,93%) | 5.029.524.522 (34,44%) | 5.025.638.447 (34,49%) | 5.118.192.496 (33,29%) | −0,78% | −1,73% |
| **Cộng** | 14.045.402.666 (34,10%) | 13.983.460.329 (34,39%) | 13.970.033.321 (34,45%) | 14.182.582.230 (33,46%) | −0,44% | −1,40% |

- Mọi khối của cả sáu mô hình (5.087 khối) dùng phương pháp 15.
- Bản chính thức nhỏ hơn bản thử 0,003% (13.983.845.273 byte).
- Mặc định chỉ còn lớn hơn `-x` 0,10%.
- **`-x` lớn hơn trước 0,003%** (467.858 byte trên 14 GB). `-x` cũ còn được chọn bảng lớn của phương pháp 14 cho từng khối; bản mới không ghi phương pháp đó nữa. Trên Qwen2.5-3B thì `-x` mới nhỏ hơn 0,14%.

## Tốc độ

Giây, từ file đến file, số giữa của năm lượt, trong ngoặc là lượt nhanh nhất và chậm nhất. Ba chương trình chạy xen kẽ trong từng lượt.

| Mô hình | drea cũ, nén | drea mới, nén | ZipNN, nén | drea cũ, giải | drea mới, giải | ZipNN, giải |
|---|---:|---:|---:|---:|---:|---:|
| SmolVLM-256M-Instruct | 0,17 (0,16–0,18) | 0,19 (0,18–0,22) | 0,13 (0,13–0,13) | 0,11 (0,10–0,11) | 0,11 (0,11–0,21) | 0,11 (0,10–0,15) |
| TinyLlama-1.1B-Chat-v1.0 | 0,60 (0,59–0,60) | 0,71 (0,68–0,76) | 0,71 (0,67–1,97) | 0,69 (0,60–0,94) | 0,67 (0,61–0,95) | 0,63 (0,58–0,92) |
| Qwen2.5-1.5B-Instruct | 1,00 (0,85–1,23) | 1,13 (1,12–1,18) | 2,10 (1,09–13,93) | 0,87 (0,85–1,35) | 0,92 (0,83–1,08) | 0,98 (0,82–14,02) |
| SmolLM2-1.7B-Instruct | 0,93 (0,90–1,01) | 1,05 (1,03–1,17) | 1,13 (0,98–1,37) | 1,11 (0,91–1,23) | 1,04 (0,83–1,64) | 0,88 (0,83–1,10) |
| Qwen2-VL-2B-Instruct | 1,41 (1,28–1,72) | 1,71 (1,63–1,76) | 2,24 (1,44–3,70) | 1,12 (1,03–1,35) | 1,29 (1,03–1,58) | 1,24 (1,14–1,31) |
| Phi-4-mini-instruct | 3,30 (2,70–6,11) | 3,45 (2,84–3,88) | 6,28 (5,54–8,10) | 4,38 (2,14–6,58) | 4,48 (3,01–11,05) | 5,23 (4,55–6,20) |
| **Cộng số giữa** | 7,41 | 8,24 | 12,59 | 8,28 | 8,51 | 9,08 |

**Các số này dao động nhiều,** có lượt chậm gấp vài lần lượt giữa, vì phần lớn thời gian là ghi đĩa. Lần này ổ đĩa đầy khoảng 95% và máy đang chạy việc khác. ZipNN chậm hơn hẳn lần đo ngày 29/12, khi nó nén cả sáu trong 8,92 giây và giải trong 4,86 giây. Nó cần tới 12 GB RAM và ghi cả file một lần, nên có thể chịu thiệt nhiều hơn drea khi máy bận; tôi chưa kiểm điều này. Vì vậy đừng đọc bảng trên là drea giải nhanh hơn ZipNN. Ở Qwen2.5-1.5B, SmolLM2 và Qwen2-VL, số giữa khi nén nghiêng về drea nhưng khoảng dao động của hai bên chồng lên nhau.

Khi không ghi đĩa, số ổn định hơn (cộng sáu mô hình):

| | Nén | Giải |
|---|---:|---:|
| drea cũ | 4,93 s | 2,62 s |
| drea mới | 5,76 s | 2,64 s |
| ZipNN, chỉ phần tính toán | 5,80 s | 1,67 s |

- So với bản cũ, drea nén chậm hơn 17%, giải như cũ.
- Dòng ZipNN không gồm thời gian đọc file, còn hai dòng drea thì có, nên không so trực tiếp được. Dù vậy, phần tính toán khi giải của ZipNN nhanh hơn drea. Đĩa càng nhanh thì ZipNN càng có lợi khi giải.
- `-x`: nén 28,3 giây, giải 29,9 giây cho cả sáu, đo một lượt.

## Bộ nhớ

RAM đỉnh, thấp nhất và cao nhất trong sáu mô hình:

| | Nén | Giải |
|---|---:|---:|
| drea cũ | 168–229 MB | 131–133 MB |
| drea mới | 221–290 MB | 131–132 MB |
| ZipNN | 1,9–12,3 GB | 1,1–8,4 GB |

ZipNN được gọi theo script của họ, tức nạp cả file vào bộ nhớ. Chế độ đọc theo dòng của ZipNN chưa đo.

## Đo thế nào

- Sáu mô hình tải theo phiên bản cố định, SHA-256 cả tám file trùng số Hugging Face công bố. Mỗi mô hình được xoá ngay sau khi đo.
- drea chạy với `--no-verify`, vì ZipNN không tự kiểm lại sau khi nén. ZipNN không tính thời gian khởi động Python và nạp thư viện.
- Cỡ của drea cũ và ZipNN trùng từng byte với [báo cáo ngày 29/12](benchmark-261229-1222-drea-bf16-fast-path-report.md).
- Máy Apple M5 Pro, 18 nhân, 48 GB RAM.

## Chưa kiểm

- Tốc độ trên máy khác, và trên ổ đĩa còn trống nhiều.
- Mô hình không phải mô hình ngôn ngữ, và mô hình lớn hơn 8 GB.
