# Bản thử: tra bảng có xét hàng và cột cho trọng số bfloat16

Ngày 31/12/2026 · bản thử nằm ngoài kho · đã đưa vào drea cùng ngày, xem [báo cáo bản chính thức](benchmark-261231-2210-drea-bf16-row-column-default-report.md) · tiếp theo [báo cáo so với DXW](benchmark-261231-0259-drea-bf16-dxw-qwen3b-report.md)

**Kết quả:** trên bảy mô hình, tổng 27,5 GB, bản thử nhỏ hơn drea mặc định 0,58%. Mức lợi rất khác nhau: từ 0,12% (SmolLM2) đến 1,05% (Qwen2.5-3B). Nó lấy lại gần hết khoảng cách giữa mặc định và `-x`, chỉ còn lớn hơn `-x` 0,07%. Đổi lại, phần mã hoá chậm hơn khoảng 17–18% và nén tốn thêm khoảng 115 MB RAM. Mọi file giải ra trùng bản gốc từng byte.

## Từ dùng trong báo cáo

- **Số mũ:** phần của trọng số cho biết nó lớn hay nhỏ. Lệch 1 nghĩa là gấp đôi.
- **Thang của hàng, của cột:** số mũ trung bình của hàng hay cột đó, tính đến một phần tám.
- **Bảng mã:** bảng đổi mỗi trọng số thành vài bit và ngược lại. Giá trị hay gặp được mã ngắn.
- **Mặc định, `-x`:** hai chế độ hiện có của drea. Mặc định dùng một bảng cho mỗi khối 4 MB; `-x` đoán theo hàng và cột rồi mã hoá từng bit.

## Bản thử làm gì

Ví dụ một hàng có số mũ trung bình 118,3 và một cột lớn hơn mức chung 0,5. Trọng số ở giao điểm được dự đoán có số mũ quanh 118,8.

1. Phần nguyên, 118, được trừ khỏi số mũ. Nhờ vậy hàng lớn và hàng nhỏ dùng chung được một bảng.
2. Phần lẻ, 0,8, chọn một trong bốn bảng của khối.
3. Thang của các hàng và cột được nén và ghi vào đầu khối. Thang cột chỉ ghi khi phần tiết kiệm được ước lượng lớn hơn phần phải ghi thêm.

Phần còn lại giống cách mặc định: cùng loại bảng, và 6 bit nhiễu của mỗi trọng số được chép nguyên. Mọi phép tính quyết định nội dung file đều dùng số nguyên, trừ phép ước lượng ở bước 3.

## Bảy mô hình

"Bản thử" ở đây là bản hàng và cột, bảng nhỏ. Số trong ngoặc là mức nhỏ đi so với file gốc.

| Mô hình | Mặc định | Bản thử | `-x` | Bản thử so với mặc định | Bản thử so với `-x` |
|---|---:|---:|---:|---:|---:|
| SmolVLM-256M-Instruct | 339.007.375 (33,92%) | 336.657.518 (34,38%) | 336.298.398 (34,45%) | −0,69% | +0,11% |
| TinyLlama-1.1B-Chat-v1.0 | 1.447.744.784 (34,20%) | 1.443.450.646 (34,39%) | 1.442.100.218 (34,45%) | −0,30% | +0,09% |
| Qwen2.5-1.5B-Instruct | 2.033.549.497 (34,14%) | 2.027.984.310 (34,32%) | 2.025.960.762 (34,38%) | −0,27% | +0,10% |
| SmolLM2-1.7B-Instruct | 2.248.214.100 (34,32%) | 2.245.557.005 (34,39%) | 2.243.477.272 (34,45%) | −0,12% | +0,09% |
| Qwen2-VL-2B-Instruct | 2.907.843.412 (34,18%) | 2.900.605.829 (34,35%) | 2.896.471.651 (34,44%) | −0,25% | +0,14% |
| Phi-4-mini-instruct | 5.069.043.498 (33,93%) | 5.029.589.965 (34,44%) | 5.025.257.162 (34,50%) | −0,78% | +0,09% |
| **Cộng sáu mô hình cũ** | 14.045.402.666 (34,10%) | 13.983.845.273 (34,39%) | 13.969.565.463 (34,46%) | **−0,44%** | **+0,10%** |
| Qwen2.5-3B-Instruct | 4.093.249.771 (33,68%) | 4.050.373.042 (34,37%) | 4.051.357.505 (34,36%) | −1,05% | −0,02% |
| **Cộng bảy mô hình** | 18.138.652.437 (34,01%) | 18.034.218.315 (34,39%) | 18.020.922.968 (34,43%) | **−0,58%** | **+0,07%** |

- **Ba mô hình mặc định nén kém nhất được lợi nhiều nhất** (Qwen2.5-3B, SmolVLM, Phi-4-mini: 0,69–1,05%). Mặc định dao động 33,68–34,32%, còn bản thử đều đặn 34,32–34,44%.
- **Nhỏ hơn `-x` chỉ xảy ra ở Qwen2.5-3B.** Ở sáu mô hình kia bản thử lớn hơn `-x` 0,09–0,14%.
- **So với ZipNN** trên sáu mô hình cũ, bản thử nhỏ hơn 1,40%; mặc định nhỏ hơn 0,97%.
- **Bảng lớn** nhỏ hơn bảng nhỏ thêm 0,08% và ngang `-x`: 18.019.509.638 byte trên bảy mô hình. **Chỉ theo hàng** đạt 18.047.888.657 byte, tức −0,50% so với mặc định.
- Cỡ của mặc định và `-x` đo lại trùng từng byte với [báo cáo đường nhanh](benchmark-261229-1222-drea-bf16-fast-path-report.md).

## Chi tiết trên Qwen2.5-3B-Instruct

Hai file trọng số gốc: 6.171.926.992 byte.

| Cách nén | Hai file trọng số | Giảm | So với mặc định | So với DXW* |
|---|---:|---:|---:|---:|
| drea mặc định | 4.093.249.771 | 33,68% | | +0,33% |
| Bản thử, chỉ theo hàng | 4.061.608.114 | 34,19% | −0,77% | −0,45% |
| `drea -x` | 4.051.357.505 | 34,36% | −1,02% | −0,71% |
| **Bản thử, hàng và cột, bảng nhỏ** | **4.050.373.042** | **34,37%** | **−1,05%** | **−0,72%** |
| Bản thử, hàng và cột, bảng lớn | 4.047.091.178 | 34,43% | −1,13% | −0,80% |

\* File DXW gồm cả cấu hình và bộ tách từ, nên ở cột này các dòng của drea được cộng cỡ nén của hai phần đó. Bản thử không nén chúng; tôi cộng số của drea mặc định.

"Bảng lớn" có 16.384 ô như drea hiện tại, "bảng nhỏ" có 4.096 ô. Bốn bảng nhỏ cộng lại chiếm đúng bằng một bảng lớn.

Phần được lợi đúng là chỗ báo cáo trước chỉ ra:

| Phần của mô hình | Mặc định | Chỉ theo hàng | Hàng và cột, bảng nhỏ |
|---|---:|---:|---:|
| MLP, lớp 1–7 (0,95 GB) | 31,04% | 33,50% | **34,67%** |
| Phần còn lại (5,23 GB) | 34,16% | 34,32% | 34,32% |

Trong 1.473 khối, 150 khối lớn hơn cách mặc định, cộng lại 78 KB. Trên bảy mô hình là 1.857 trong 6.560 khối. Giữ cách nhỏ hơn cho từng khối chỉ bớt thêm 0,02%, không đáng chạy cả hai cách.

## Tốc độ

Chỉ tính đọc file từ bộ nhớ đệm và mã hoá; kết quả không ghi ra đĩa, vì các lượt có ghi đĩa dao động tới ba lần. Bộ mã hiện tại của drea (`src/bf16_table.c`, không sửa) chạy trong cùng khung đo.

| | Nén, 18 luồng (6,17 GB) | Giải, 18 luồng | Nén, 1 luồng (2,20 GB) | Giải, 1 luồng |
|---|---:|---:|---:|---:|
| Bộ mã hiện tại | 0,74 s | 0,33 s | 3,14 s | 1,25 s |
| **Hàng và cột, bảng nhỏ** | **0,86 s (+16%)** | **0,39 s (+20%)** | **3,67 s (+17%)** | **1,51 s (+21%)** |
| Hàng và cột, bảng lớn | 0,96 s (+30%) | 0,55 s (+68%) | 3,86 s (+23%) | 1,95 s (+56%) |

Số giữa của năm lượt (18 luồng) và ba lượt (1 luồng). Máy Apple M5 Pro, đang mở nhiều chương trình khác, tải trung bình 5–6.

Trên sáu mô hình cũ, 18 luồng, số giữa của năm lượt, cộng lại:

| | Nén | Giải | RAM đỉnh, nén / giải |
|---|---:|---:|---:|
| Bộ mã hiện tại | 3,05 s | 1,26 s | 204–210 / 157–160 MB |
| Hàng và cột, bảng nhỏ | 3,60 s (+18%) | 1,47 s (+17%) | 319–321 / 155–159 MB |

Riêng Phi-4-mini các lượt dao động nhiều (nén 1,2–1,9 giây; một lượt giải mất gần 3 giây ở cả hai bộ mã), nên phần trăm ở bảng này kém chắc hơn bảng trên. RAM là "peak memory footprint" của macOS, không tính phần file đang đọc. Bản thử chưa được tối ưu RAM.

Bảng lớn chỉ nhỏ hơn thêm 0,08% mà giải chậm hơn rõ, nên bảng nhỏ là lựa chọn hợp lý. Trong drea thật, phần chậm thêm sẽ loãng đi, vì drea còn tính mã kiểm lỗi và ghi file: lệnh `drea c` mặc định mất 2,86 giây cho cùng hai file.

## Đã kiểm gì

- **Khôi phục:** trên Qwen2.5-3B, cả sáu biến thể và bộ mã hiện tại giải lại đúng từng byte (`cmp`). Trên sáu mô hình cũ, ba biến thể trong báo cáo này cũng vậy, cả tám file.
- **File gốc:** tải theo phiên bản cố định, SHA-256 cả tám file trùng số Hugging Face công bố. Đã xoá sau khi đo.
- **Hai lỗi của bản thử, đã sửa:** thang của hàng bị cắt ở bộ giải nhưng không cắt ở bộ nén khi trọng số từ 2,0 trở lên; và một con trỏ lùi ra trước đầu mảng, do UBSan bắt.
- **Lỗi bộ nhớ:** bảng nhỏ chạy trọn file 2 với ASan và UBSan, không có báo lỗi.
- **Archive hỏng:** 150 lần lật một bit trên một đoạn 9 MB. Bộ giải từ chối 103 lần, 47 lần cho ra dữ liệu sai, không lần nào chạm bộ nhớ sai. Bản thử không có mã kiểm lỗi; CRC-32 của drea sẽ bắt 47 lần đó.

## Chưa kiểm

- **Máy x86-64,** và trọng số thưa hay chưa huấn luyện, thứ mà drea hiện xử lý riêng.

## Nếu đưa vào drea

- Cần một phương pháp khối mới. Bản drea cũ sẽ không đọc được archive tạo bằng phương pháp này; archive cũ vẫn đọc được. Kho chưa có tag hay bản phát hành nào trên GitHub (kiểm ngày 31/12), nên đổi lúc này ít ảnh hưởng.
- `-x` cho trọng số chỉ còn nhỏ hơn 0,07% mà chậm hơn nhiều lần. Có thể giữ nguyên, nhưng khó khuyên ai dùng.
- Bộ nén phải biết chiều rộng của từng ma trận. drea đã đọc thông tin này cho `-x`.
- Mã bản thử, 169 dòng C, không nằm trong kho.

## Đã chốt

Leo chọn A ngày 31/12/2026.

1. **Có đưa cách này vào drea làm mặc định không?**
   - A. Có, bản hàng và cột, bảng nhỏ. *Khuyến nghị:* mức lợi trung bình nhỏ, nhưng nó xoá được điểm yếu ở những mô hình như Qwen2.5-3B và Phi-4-mini, với giá tốc độ thấp.
   - B. Không: giữ định dạng hiện tại, chấp nhận thua DXW 0,33% trên Qwen2.5-3B.
