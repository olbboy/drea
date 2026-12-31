# Codec trọng số bfloat16 trong drea: số đo

Ngày 29/12/2026 · nhánh `bf16-codec`, chưa commit · kế hoạch: [plan.md](../261229-0202-bf16-weights-codec/plan.md)

**Kết quả:** `drea c model.safetensors out.drea` nay nhận ra file trọng số và nén riêng. Mô hình Qwen2.5-1.5B-Instruct từ 3.087.467.144 byte còn 2.025.960.762 byte (nhỏ đi 34,38%), nén trong khoảng 4 giây, giải trong khoảng 5 giây, dùng 130 MB RAM, và file giải ra trùng SHA-256 với bản gốc. Trước hôm nay drea nén file này còn 2.164.946.567 byte trong 93 giây. Bản mới nhỏ hơn bản thử PPW ngày 28/12 0,30% và nhỏ hơn `xz -9` 6,5%.

## Từ dùng trong báo cáo

- **Trọng số:** các con số mà mô hình học được. Một mô hình là vài tỷ con số như vậy.
- **bfloat16:** cách ghi một trọng số trong 16 bit: 1 bit dấu, 8 bit số mũ (độ lớn, theo luỹ thừa của 2), 7 bit phần lẻ.
- **safetensors:** định dạng file mô hình phổ biến. Đầu file là một header dạng JSON kể tên và vị trí từng tensor; sau đó là dữ liệu.
- **Tensor:** một mảng số. Ma trận là tensor hai chiều, có hàng và cột.
- **Khối:** drea cắt file thành các khúc 4 MB, nén từng khúc độc lập để chia cho nhiều nhân.
- **Archive:** file đã nén.
- **Sanitizer:** bản dựng chương trình dừng ngay khi đọc hay ghi ra ngoài vùng nhớ được cấp, hoặc làm phép tính không xác định.
- **Fuzz:** cho chương trình ăn dữ liệu bị phá ngẫu nhiên để tìm lỗi.

## Đo trên gì

| | |
|---|---|
| File | `Qwen2.5-1.5B-Instruct/model.safetensors`, 3.087.467.144 byte, SHA-256 `dd924a11…c6d3ee` |
| Bên trong | header 38.528 byte; 338 tensor, đều bfloat16: 197 ma trận và 141 vectơ; 1.543.714.304 trọng số |
| Máy | Apple M5 Pro, 18 nhân, 48 GB RAM, Apple clang 21.0.0, `-O2` |
| Lệnh | `./drea c model.safetensors out.drea`, không thêm tuỳ chọn nào trừ khi ghi rõ |

Mọi con số dưới đây do tôi chạy trong phiên này, trừ dòng PPW (cỡ file `model.ppw` có sẵn trên đĩa) và dòng dxw (lấy từ báo cáo ngày 28/12).

## Kết quả chính

| Cách nén | Cỡ (byte) | Nhỏ đi |
|---|---:|---:|
| `zstd -3` (1.5.7) | 2.415.981.755 | 21,75% |
| `zstd -19` | 2.338.783.215 | 24,25% |
| `xz -9` (5.8.4) | 2.167.067.112 | 29,81% |
| drea trước hôm nay (`-k lz`), 93 giây | 2.164.946.567 | 29,88% |
| Bản thử PPW, 28/12 | 2.032.052.392 | 34,18% |
| **drea, mặc định** | **2.025.960.762** | **34,38%** |

Tính ra 10,499 bit cho mỗi trọng số, kể cả header. Cách xếp của dxw, theo báo cáo ngày 28/12, là 10,582 bit trên 197 ma trận của cùng mô hình; đó là số tính từ cách xếp, không phải kết quả chạy dxw, vì dxw gắn cứng với một mô hình khác.

| | drea |
|---|---|
| Nén, không tự kiểm (`--no-verify`) | 3,5 giây lúc máy rảnh (0,88 GB/s); 3,9–4,7 giây lúc máy đang chạy việc khác |
| Nén, mặc định (đọc lại archive và so với gốc) | 7,5–9,0 giây |
| Giải | 4,7 giây lúc máy rảnh; 5,2–5,4 giây lúc máy bận |
| RAM đỉnh | 130 MB khi nén, 128 MB khi giải |
| Một luồng (`-t 1`), đo lúc máy đang chạy việc khác | nén 49 giây, giải 59 giây, RAM đỉnh 10 MB |
| Archive với 1 luồng và 18 luồng | trùng từng byte |
| Archive có và không tự kiểm | trùng từng byte |
| Trong archive | container bản 3, 737 khối, cả 737 khối đều dùng phương pháp 13 |

Con số 3,5 giây và 4,7 giây đo trên bản mã ngay trước lần sửa cuối (lần sửa đó thêm một phép đếm khi nén). Chạy xen kẽ bản trước và bản sau ba lượt trong cùng điều kiện, hai bản nhanh ngang nhau (3,9–4,7 giây so với 4,5–4,7 giây); lúc đó máy đang bận một máy ảo của người dùng, nên tôi không đo lại được con số lúc máy rảnh.

Thời gian của `zstd` và `xz` không ghi ở đây vì chúng chạy cùng lúc với việc khác.

## Vì sao khối 4 MB

Thang của cột (độ lệch độ lớn của từng cột so với trung bình) được tính riêng trong mỗi khối, nên khối càng lớn thì càng có lãi, đổi lại tốn RAM.

| Cỡ khối | Cỡ archive (byte) | RAM đỉnh khi nén |
|---|---:|---:|
| 4 MB (mặc định) | 2.025.960.762 | 130 MB |
| 16 MB | 2.025.064.093 | 506 MB |
| 64 MB | 2.024.822.767 | 2,0 GB |

Khối 16 MB chỉ nhỏ hơn khoảng 0,04% mà RAM gấp bốn, nên giữ 4 MB, cũng là cỡ mặc định sẵn có của container v3. Ai cần thì thêm `-b 16`.

Ngưỡng số hàng tối thiểu để dùng thang của cột, đo ở khối 4 MB trên một bản sớm hơn của định dạng (bản cuối nhỏ hơn bản đó 0,002%):

| Ngưỡng | 64 | 128 | 256 | 512 | không dùng |
|---|---:|---:|---:|---:|---:|
| Cỡ (byte) | 2.026.095.215 | 2.026.050.565 | **2.025.995.146** | 2.026.218.426 | 2.027.824.776 |

Thang của cột đáng 0,09%. Bản thử PPW tính thang trên cả ma trận; tính trong từng khối không làm mất phần lãi đó.

## File khó

File tự sinh từ `tests/gen_bf16.py`. Cột "như byte" là `-k lz`, tức cách drea xử lý các file này trước hôm nay.

| File | Gốc | Mặc định mới | Như byte |
|---|---:|---:|---:|
| Ma trận phân phối chuẩn, 700×512 | 716.912 | 469.892 | 501.943 |
| Như trên, 900×1536, nhiều khối | 2.764.920 | 1.810.701 | 1.936.189 |
| Mỗi hàng một độ lớn, từ 1 tới 10⁻¹² | 204.912 | 135.117 | 178.201 |
| Mỗi cột một độ lớn, 2⁻²⁰ tới 2²⁰ | 716.912 | 542.144 | 631.953 |
| Hàng rất dài, 9×65.536 | 1.179.768 | 772.305 | 826.235 |
| Một vectơ 300.000 phần tử | 600.112 | 393.153 | 420.375 |
| Trộn ma trận, vectơ, float32 | 629.810 | 416.414 | 444.609 |
| Nửa bfloat16, nửa float32 toàn số 0 | 1.024.480 | 344.511 | 367.934 |
| 95% là số 0 | 614.512 | 32.952 | 42.490 |
| Toàn số 0 | 153.712 | 320 | 310 |
| Toàn vô cực và NaN | 153.712 | 23.904 | 23.893 |
| Toàn 1,0 | 307.312 | 455 | 445 |
| Mặt nạ tam giác 0 và 1 | 320.112 | 1.322 | 1.312 |
| 5 bit thấp của phần lẻ đều bằng 0 | 307.312 | 113.993 | 113.982 |
| Chỉ 16 giá trị khác nhau | 307.312 | 88.160 | 88.149 |
| Ma trận, rồi 60.000 số 1,0, rồi ma trận | 632.264 | 336.133 | 359.067 |
| Mọi giá trị bfloat16, mỗi giá trị một lần | 131.184 | 61.471 | 90.931 |
| Từ 16 bit ngẫu nhiên | 614.512 | 614.553 | 614.553 |

Các dòng từ "95% là số 0" trở xuống từng tệ hơn nhiều: bản đầu tiên của codec cho 57.948 byte với file toàn số 0, 358.234 byte với file 95% số 0, và 115.574 byte với file toàn 1,0. Người rà soát mã chỉ ra điều này qua hai lượt, và codec được sửa trước khi đo lại:

- số 0, vô cực và NaN được mã hoá riêng;
- phần không phải trọng số được nén bằng `lz`;
- đoạn nào có sáu bit thấp không giống nhiễu (hằng số, mặt nạ, trọng số thô) thì không coi là trọng số nữa, mà để như byte thường.

`tests/test-bf16.sh` nay có phép thử giữ điều đó: 13 file loại này không được lớn hơn đường `lz` quá 5%.

## Đã kiểm

| Việc | Kết quả |
|---|---|
| `make test` | 142 test đạt, trong đó 9 mục mới cho trọng số: 58 file khôi phục đúng từng byte (26 file có header sai hoặc bị cắt), khối cắt giữa một trọng số và giữa một hàng, 1 luồng và 4 luồng ra cùng archive, 480 archive bị phá |
| `make test-san` | cả sáu bộ test đạt dưới AddressSanitizer và UndefinedBehaviorSanitizer, không báo lỗi nào |
| `make test-fuzz FUZZ_ROUNDS=400` | 19.600 khối bị phá, trong đó 2.400 khối lấy từ 6 file trọng số; không lần nào bộ giải đọc hay ghi ra ngoài vùng nhớ |
| Bộ phá ngẫu nhiên dưới sanitizer | trên bản mã cuối: 300.000 file bị biến đổi ngẫu nhiên qua bộ đọc header rồi nén và giải từng khối, và 3.000.000 khối hỏng qua bộ giải, không lỗi nào. Trên bản ngay trước lần sửa cuối: thêm 4.000.000 lượt qua bộ đọc header, cũng không lỗi |
| Ba mức tối ưu của trình dịch (`-O0`, `-O2`, `-O3`) | 61 file thử cho archive trùng từng byte, và bản dựng nào cũng giải đúng archive của bản kia |
| Cảnh báo | không có, kể cả với `-Wpedantic -Wconversion -Wshadow` cho `codec_bf16.c` |
| Rà soát mã độc lập | hai lượt, bởi một tác tử không tham gia viết mã; các con số sau lấy từ báo cáo của nó, tôi không chạy lại. Không tìm thấy lỗi bộ nhớ, rò bộ nhớ hay khôi phục sai: 9.000 bản đồ tensor ngẫu nhiên khứ hồi đúng, khoảng 650.000 payload hỏng và 600.000 header bị phá không gây lỗi nào dưới sanitizer, và cho từng lần xin bộ nhớ thất bại thì lệnh nén báo lỗi chứ không ghi archive khác đi. Lượt một phát hiện file thưa và file trộn lớn hơn đường `lz`; lượt hai phát hiện tensor hằng số và trọng số lặp. Cả hai đã được sửa hoặc ghi vào phần giới hạn. Các phép thử này chạy trước lần sửa cuối, lần sửa đó chỉ đổi cách bộ nén phân loại đoạn, không đổi bộ giải |

## Chưa kiểm

- **`make fuzz` (libFuzzer, fuzz có dẫn đường theo độ phủ) chưa chạy:** trình dịch trên máy này không kèm libFuzzer. Bộ fuzz mới `tests/fuzz/fuzz-bf16.c` đã biên dịch và chạy được qua một bộ phá ngẫu nhiên tự viết, nhưng đó không phải fuzz có dẫn đường. CI của kho chạy `make fuzz` cho mỗi pull request.
- **Archive trùng nhau giữa các máy:** mới có một máy và một trình dịch. `tests/cross.py` đã thêm file trọng số để CI so trên Linux x86-64, ARM và macOS Intel. Máy big-endian và máy 32 bit chưa thử.
- **Mới một mô hình** ở báo cáo này. Năm mô hình khác và ZipNN được đo sau đó, trong [báo cáo sáu mô hình](benchmark-261229-0451-drea-bf16-six-models-zipnn-report.md).
- **Chưa chạy DFloat11 hay dxw** trên file này. dxw đã được so trên Qwen2.5-3B-Instruct, xem [báo cáo ngày 31/12](benchmark-261231-0259-drea-bf16-dxw-qwen3b-report.md).
- **`-x` trên cả mô hình chưa đo:** ước chừng vài giờ. Với `-x`, mỗi khối thử cả hai cách và giữ cái nhỏ hơn.

## Giới hạn đã biết

- **Trọng số ngẫu nhiên nhưng lặp lại y hệt ở gần nhau thì `-k lz` nhỏ hơn nhiều.** Người rà soát dựng 24 file để tìm chỗ thua; sau lần sửa cuối còn 11 file thua quá 5%. Ví dụ, ma trận 1.024×1.024 có mọi hàng giống nhau: 813.476 byte so với 5.690 byte. Hai tensor giống hệt nhau, mỗi cái 512 KB, đứng cạnh nhau: 687.433 so với 368.031. Bảng mã hoá vị trí hình sin 2.048×256: 626.283 so với 232.739. Ma trận chỉ dùng 256 giá trị khác nhau: 1.364.150 so với 1.153.020. Lý do chung: sáu bit thấp của chúng trông như nhiễu nên được chép nguyên. Tôi chưa gặp và chưa đo mô hình thật nào như vậy.
- **File trộn nhiều tensor kiểu khác thì chậm:** phần đó đi qua `lz` trong từng khối. Người rà soát đo một file 4,1 MB, nửa trọng số nửa số 0 kiểu float32: 4,0 giây so với 2,1 giây của `-k lz`, vì file chỉ có một khối nên không chia được cho nhiều nhân.
- Chỉ bfloat16 trong safetensors. float16, float32 và GGUF đi đường `lz`.
- Tự nhận khi trọng số bfloat16 chiếm từ nửa file trở lên; dưới mức đó cần `-k bf16`.
- drea không chạy mô hình từ dạng nén. Muốn dùng mô hình thì giải archive ra file trước.
- Mức giảm khoảng 34% đã sát trần. Theo báo cáo ngày 28/12, dấu và phần lẻ của trọng số tốn 7,94–7,98 trên 8 bit, nên mọi cách không mất dữ liệu đều dừng quanh 10,5 bit mỗi trọng số.

## Chỗ trống cần điền

1. **Commit và mở pull request?**
   - A. Commit trên nhánh `bf16-codec` và mở pull request, để CI chạy `make fuzz` và so archive giữa các máy. *(khuyến nghị)*
   - B. Để nguyên trên máy, chưa commit.
2. **Bước kế tiếp cho trọng số?**
   - A. Đo thêm bốn, năm mô hình thuộc các họ khác nhau, có so với ZipNN. Cần tải mỗi mô hình vài GB. *(khuyến nghị)*
   - B. Thêm kiểu float16.
   - C. Dừng ở đây.
3. **Câu "dxw dùng LGPL-3.0" trong báo cáo ngày 28/12** (nằm ngoài kho này)?
   - A. Sửa thành "kho dx-audio theo LGPL-3.0; phần dxw không ghi giấy phép riêng".
   - B. Để nguyên.
