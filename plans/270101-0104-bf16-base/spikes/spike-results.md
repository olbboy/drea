# Kết quả các phép thử, ngày 01/01/2027

Máy: Mac chip Apple M5 Pro, 18 luồng. Các script trông đợi mô hình ở `models/` và mọi file khác ở thư mục đang đứng; sửa lại cho đúng máy trước khi chạy.

| Mã | Dùng để |
|---|---|
| `delta.c` | bản thử: nén và giải trọng số khi có bản gốc |
| `whole_file.py` | nén, dựng lại cả file safetensors |
| `whole_file_rows.py` | như trên, thêm phần ghép ma trận khác số hàng; hàng bản gốc không có thì nén bằng `drea -k lz` |
| `five_matrices.py` | tải năm ma trận của Qwen2.5-3B, tính lượng thông tin |
| `damage.py` | dữ liệu lạ và file bị phá, dưới ASan và UBSan |
| `structure.py` | tìm quy luật trong một mô hình đứng riêng |
| `shards.py` | so cách chia file của bốn cặp mô hình |
| `other_tools.py`, `other_tools_zipnn.py` | nén cùng các cặp bằng cách của công cụ khác |
| `speed_drea.c`, `speed_zipnn.py`, `speed_bitx.rs`, `speed_bitx_zstd.rs`, `speed_spans.py` | đo tốc độ drea, ZipNN và BitX trong bộ nhớ |

## Cỡ

| | Gốc | drea | drea `-x` | Có bản gốc | Bit mỗi trọng số |
|---|---|---|---|---|---|
| SmolLM2-360M-Instruct, cả file | 723.674.912 | 475.210.043 | 474.753.484 | 319.499.289 | 7,06 |
| Qwen2.5-3B-Instruct, năm ma trận | 152.043.520 | 99.918.439 | 99.817.002 | 39.672.110 | 4,175 |

Trọng số Qwen lệch 1,0–1,3% so với bản gốc, khoảng 15% không đổi. SmolLM2 lệch phần lớn 6–12%, 2,6% không đổi.

Bản gốc SmolLM2-360M: bản `f8027fd0eaeea54caa13c31d31b9fdc459c38b49`, SHA-256 `7aaff6661428bed033abba9522bec81938678642cca3181fe752b6ca9e1e540f`, khớp mã Hugging Face công bố.

## Bản tinh chỉnh của cộng đồng, bản gốc SmolLM2-360M

| | Smol-Hub-tldr | YarnGPT2 |
|---|---|---|
| Bản | `afc3cae2ae5553f06ed2bf4706673cb9e1c70211` | `bf654c72c1abaaa1aae4f1809be7c21708f4effe` |
| Hàng thêm trong bảng từ | 7 | 4.096 |
| Gốc | 723.688.352 | 731.539.240 |
| drea | 474.674.654 | 470.836.396 |
| drea `-x` | 474.217.612 | 469.390.909 |
| Có bản gốc | 102.868.339 | 275.650.666 |
| Trong đó: hàng bản gốc không có | 9.378 | 3.557.091 |
| Bit mỗi trọng số ghép được | 2,274 | 6,016 |
| Trọng số không đổi | 69,2% | 40,4% |
| Độ lệch chung | 1,50% | 22,85% |

Cả hai file dựng lại giống từng byte. SHA-256 của hai file tải về khớp mã Hugging Face công bố.

Độ lệch chung không đủ để đoán cỡ: YarnGPT2 lệch gấp nhiều lần SmolLM2-360M-Instruct mà vẫn nhỏ hơn. Tỉ lệ trọng số không đổi cũng quan trọng.

## Tốc độ, chỉ phần mã hoá trong bộ nhớ

| | Nén | Giải |
|---|---|---|
| SmolLM2, 723,6 MB, 18 luồng | 2,8–3,3 GB/s | 3,3–4,0 GB/s |
| Qwen, 152 MB, 18 luồng | 3,4–3,9 GB/s | 4,2–5,1 GB/s |
| Qwen, 152 MB, 1 luồng | 0,30 GB/s | 0,42 GB/s |

Chưa đo từ file đến file. `shasum -a 256` chạy khoảng 0,57 GB/s.

## Đúng và an toàn

- Hai bộ dữ liệu trên giải lại giống từng byte; bộ Qwen ra cùng một file với 1 và 18 luồng.
- Tám ca khó giải đúng, gồm đủ 65.536 giá trị 16 bit và bản gốc không liên quan.
- 300 file bị phá: 299 bị từ chối, 1 giải đúng, 0 ra dữ liệu sai, 0 lỗi bộ nhớ.

## Cách chia file

| Bản gốc | Bản tinh chỉnh | Số file | Tên và cỡ file | Mục header trùng cả vị trí |
|---|---|---|---|---|
| Qwen2.5-3B | Instruct | 2 và 2 | giống | 436/436 |
| Qwen2.5-7B | Instruct | 4 và 4 | giống | 343/343 |
| Qwen2.5-7B | Coder-7B-Instruct | 4 và 4 | khác | 128/343 |
| SmolLM2-360M | Instruct | 1 và 1 | giống | 291/291 |

Coder được dựng từ bản Coder riêng chứ không trực tiếp từ Qwen2.5-7B (theo trí nhớ, chưa kiểm), nên đây có thể là chọn sai bản gốc.

## Chưa kiểm

Mô hình cộng đồng thuộc họ khác hoặc lớn hơn 0,73 GB; mô hình thật đã cắt tỉa (nhiều số 0).

## Trong drea, ngày 01/01/2027

Máy Mac 18 luồng, từ file đến file, lần nhanh nhất trong ba lần; nén không tính bước tự đọc lại.

| | Có bản gốc | Nén, MB/s | Giải, MB/s |
|---|---|---|---|
| SmolLM2-360M-Instruct | 319.503.466 | 1.424 | 2.180 |
| Smol-Hub-tldr | 102.873.536 | 1.668 | 2.879 |
| YarnGPT2 | 278.185.573 | 1.412 | 2.379 |
| Qwen2.5-3B-Instruct, năm ma trận | 39.672.885 | 1.551 | 2.572 |

RAM cao nhất với SmolLM2-360M-Instruct: nén 342 MB (không có bản gốc: 283), giải 220 MB (không có: 130).

## Giải trên máy x86-64, ngày 01/01/2027

Máy của GitHub, 4 luồng, 128 MB trọng số tự tạo, trung vị của 7 lần, MB/s ([lần chạy](https://github.com/olbboy/drea/actions/runs/53067353885)). "Gần" tốn 2,3 bit mỗi trọng số, "xa" tốn 7,5 bit.

| Máy | Gần | Xa | Không có bản gốc |
|---|---|---|---|
| Linux, Xeon 6975P-C, clang | 612 | 410 | 1.242–1.251 |
| Linux, Xeon 6975P-C, gcc | 488 | 305 | 1.111–1.112 |
| Linux, EPYC 9V45, gcc | 518 | 334 | 1.150–1.154 |
| Windows, EPYC 9V74, gcc | 454 | 296 | 1.009–1.018 |
| macOS, Core i7-8700B, clang | 598 | 413 | 1.237–1.286 |

64 bảng thay vì 128 chỉ nhanh thêm 1–3% với một luồng trên Linux và Windows, và đổi cỡ bốn mô hình từ −0,2% tới +0,13%, nên giữ 128.

## Qwen2.5-3B-Instruct trọn hai file, ngày 01/01/2027

Cùng máy Mac 18 luồng, từ file đến file, nén không tính bước tự đọc lại. Bản gốc Qwen2.5-3B `3aab1f1954e9cc14eb9509a215f9e5ca08227a9b`, bản Instruct `aa8e72537993ba99e69dfaafa59ed015b17504d1`; SHA-256 của cả bốn file khớp mã Hugging Face công bố. Cả hai file giải lại giống từng byte.

| File | Chưa nén | Không có bản gốc | Có bản gốc |
|---|---|---|---|
| 1 | 3.968.658.944 | 2.602.557.168 | 1.115.935.926 |
| 2 | 2.203.268.048 | 1.447.759.965 | 593.937.072 |
| Tổng | 6.171.926.992 | 4.050.317.133 (−34,4%) | **1.709.872.998** (−72,3%) |

| Cả hai file, tổng trung vị của ba lượt | Không có bản gốc | Có bản gốc |
|---|---|---|
| Nén | 3,0 giây | 4,9 giây |
| Giải | 2,2 giây | 3,1 giây |

RAM cao nhất khi có bản gốc: nén 336 MB, giải 220 MB. Lượt giải đầu của file 1 mất 4,3 giây, hai lượt sau khoảng 2 giây.

Giữ cả hai mô hình: bản gốc nén thường còn 4.049.702.912; cộng với bản Instruct là 5.759.575.910, giảm 53,3% so với chưa nén. Nén thường cả hai thì giảm 34,4%.

## So với công cụ khác cũng dùng bản gốc, ngày 01/01/2027

Bản gốc SmolLM2-360M. Byte, trong ngoặc là mức giảm so với file chưa nén. Mọi kết quả đều được giải lại và so trùng.

| | SmolLM2-360M-Instruct | Smol-Hub-tldr | YarnGPT2 |
|---|---|---|---|
| drea `--base` | 319.503.466 (−55,8%) | 102.873.536 (−85,8%) | 278.185.573 (−62,0%) |
| drea `--base -x` | 319.503.466 (−55,8%) | 102.873.536 (−85,8%) | 276.123.643 (−62,3%) |
| ZipNN 0.5.4 trên XOR | 385.322.279 (−46,8%) | 196.710.988 (−72,8%) | 335.559.110 (−54,1%) |
| zstd -19 trên XOR tách hai phần | 383.678.311 (−47,0%) | 181.450.939 (−74,9%) | 335.927.894 (−54,1%) |
| xz -9 trên XOR tách hai phần | 384.652.968 (−46,8%) | 175.560.396 (−75,7%) | 337.453.464 (−53,9%) |
| BitX (ZipLLM), dựng lại | 406.200.327 (−43,9%) | 253.627.057 (−65,0%) | 399.694.109 (−45,4%) |
| BitX, thêm ghép phần hàng chung | 406.200.327 (−43,9%) | 216.895.282 (−70,0%) | 371.487.076 (−49,2%) |
| `zstd -3 --patch-from` | 565.581.040 (−21,8%) | 564.735.698 (−22,0%) | 562.565.417 (−23,1%) |

XOR là phép so từng bit của hai trọng số: bit giống nhau thành 0. "Tách hai phần" là để riêng số mũ, và dấu cùng phần lẻ.

- **BitX** là cách nén theo bản gốc của ZipLLM ([bài báo](https://arxiv.org/html/2505.06252v3), [mã nguồn](https://github.com/ds2-lab/ZipLLM) tại `612924f`). Đây là bản dựng lại bằng Python theo `src/bitx/bitx_bytes.rs`, cùng zstd 1.5.7 mức 3, không phải chương trình của họ. Cỡ có thể lệch chút ít vì họ chạy zstd nhiều luồng. Nó chỉ ghép tensor cùng tên, cùng kích thước, nên bảng từ của hai bản cộng đồng không được ghép; dòng "thêm ghép phần hàng chung" cho nó lợi thế này.
- **ZipNN** chỉ nhận hai file cùng độ dài. Chế độ delta của chính nó chạy được trên bản Instruct: 385.330.408 byte. Với hai cặp kia, XOR được ghép sẵn theo tensor rồi mới đưa cho nó.
- **`-x`** chỉ có lợi ở YarnGPT2.

**Tốc độ:** xem mục dưới.

FM-Delta không được so: bài báo ZipLLM viết nó không hỗ trợ bfloat16.

## Tốc độ so với ZipNN và BitX, ngày 01/01/2027

Cùng máy Mac, từ bộ nhớ tới bộ nhớ, không đọc ghi đĩa. Ba chương trình chạy xen kẽ. Đơn vị là giây, số giữa của các lượt. Mọi lượt đều giải ra đúng dữ liệu ban đầu.

16 luồng, chín lượt; trong ngoặc là lượt nhanh nhất và chậm nhất:

| | drea, nén | BitX, nén | ZipNN, nén | drea, giải | BitX, giải | ZipNN, giải |
|---|---|---|---|---|---|---|
| SmolLM2-360M-Instruct | 0,392 (0,388–0,400) | 0,177 (0,160–0,188) | 0,077 (0,075–0,112) | 0,220 (0,217–0,223) | 0,101 (0,089–0,111) | 0,048 (0,047–0,049) |
| Smol-Hub-tldr | 0,342 (0,340–0,359) | 0,193 (0,185–0,201) | 0,081 (0,080–0,088) | 0,151 (0,148–0,154) | 0,088 (0,085–0,092) | 0,042 (0,041–0,043) |
| YarnGPT2 | 0,411 (0,406–0,424) | 0,224 (0,208–0,235) | 0,080 (0,077–0,085) | 0,208 (0,205–0,212) | 0,090 (0,088–0,101) | 0,044 (0,043–0,046) |

Một luồng, ba lượt:

| | drea, nén | BitX, nén | ZipNN, nén | drea, giải | BitX, giải | ZipNN, giải |
|---|---|---|---|---|---|---|
| SmolLM2-360M-Instruct | 5,040 | 1,403 | 0,773 | 2,784 | 1,100 | 0,628 |
| Smol-Hub-tldr | 4,196 | 1,751 | 0,829 | 1,795 | 1,023 | 0,530 |
| YarnGPT2 | 5,108 | 2,057 | 0,816 | 2,522 | 1,097 | 0,593 |

- **So với drea, 16 luồng:** ZipNN nén nhanh hơn 4,2–5,2 lần, giải nhanh hơn 3,6–4,7 lần. BitX nén nhanh hơn 1,8–2,2 lần, giải nhanh hơn 1,7–2,3 lần.
- **Một luồng:** ZipNN 5,1–6,5 và 3,4–4,4 lần; BitX 2,4–3,6 và 1,8–2,5 lần.
- **Việc làm không y hệt nhau.** drea tính thêm CRC-32 của dữ liệu và của phần bản gốc đã dùng, và thử mỗi khối cả hai cách. Hai bản đo kia không có tổng kiểm.
- **ZipNN:** mặc định dùng tối đa 16 luồng, nên cả ba chạy 16. Thời gian gồm bước XOR, viết bằng C với cùng số luồng, nhanh hơn script delta có sẵn của nó.
- **BitX:** `bitx_bytes.rs` của ZipLLM tại `612924f`, giữ nguyên. Phần gọi nó theo tensor và lớp nối tới zstd 1.5.7 (`speed_bitx_zstd.rs`, thay cho thư viện `zstd` của Rust) là viết riêng cho phép đo. Chỉ đo phần nén và giải, không đo cả chương trình ZipLLM. Cỡ ra lệch dưới 0,01% so với bản dựng lại bằng Python ở mục trên.
- **Khi nào cỡ nhỏ bù được tốc độ:** lấy số byte drea ít hơn ZipNN chia cho thời gian giải lâu hơn, được khoảng 382 MB/s (Instruct), 855 MB/s (Smol-Hub-tldr) và 352 MB/s (YarnGPT2). Đọc hay tải chậm hơn mức đó thì dùng drea xong trước. Đây là số tính ra, chưa đo.
