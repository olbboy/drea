# drea và DXW 6.3 trên cùng một mô hình: Qwen2.5-3B-Instruct

Ngày 31/12/2026 · drea `main` @ `fdd9f2d` · DXW 6.3 từ `nclamvn/dx-audio` @ `051d35b` · bù chỗ "dxw chưa chạy" trong [báo cáo sáu mô hình](benchmark-261229-0451-drea-bf16-six-models-zipnn-report.md)

> Cập nhật cùng ngày: chế độ mặc định của drea đã đổi, nay nhỏ hơn DXW 0,72% trên mô hình này ([báo cáo](benchmark-261231-2210-drea-bf16-row-column-default-report.md)). Các số bên dưới là của bản trước đó.

**Kết quả:** về dung lượng, `drea -x` nhỏ hơn DXW 0,71%, nhưng **drea mặc định lớn hơn DXW 0,33%**. Nguyên nhân chính nằm ở các ma trận MLP của lớp 1–7: độ lớn trọng số chênh nhau nhiều giữa các hàng, mà cách tra bảng của chế độ mặc định không xét tới hàng. Mọi file drea giải ra trùng bản gốc từng byte.

## Từ dùng trong báo cáo

- **Trọng số, bfloat16:** các con số mô hình học được, mỗi số ghi trong 16 bit.
- **DXW:** cách nén trọng số của dx-audio. CPU nhân thẳng từ dạng nén khi chạy mô hình, không cần giải ra trước.
- **Mặc định, `-x`:** hai chế độ của drea. Mặc định mã hoá mỗi trọng số bằng một lần tra bảng, mỗi khối 4 MB một bảng. `-x` đoán số mũ theo hàng và cột rồi mã hoá từng bit.
- **MLP:** phần chiếm nhiều trọng số nhất trong mỗi lớp của mô hình, gồm ba ma trận.
- **Số mũ:** phần của trọng số cho biết nó lớn hay nhỏ. Lệch 1 nghĩa là gấp đôi.

## Dung lượng

Hai file trọng số gốc: 6.171.926.992 byte, 3.085.938.688 trọng số.

| | Hai file trọng số | Cấu hình và bộ tách từ | Tổng | Bit mỗi trọng số | So với DXW |
|---|---:|---:|---:|---:|---:|
| drea mặc định | 4.093.249.771 | 1.587.887 | 4.094.837.658 | 10,616 | **+0,33%** |
| DXW 6.3 | gộp trong một file | | 4.081.415.874 | 10,581 | |
| `drea -x` | 4.051.357.505 | 895.536 | 4.052.253.041 | 10,505 | **−0,71%** |

- File của DXW chứa cả mục lục, cấu hình và bộ tách từ, nên bên drea cũng cộng `config.json` và `tokenizer.json`.
- Số của DXW là số tác giả công bố. Bản dựng lại trên máy ảo Linux ra 4.081.421.776 byte, hơn 5.902 byte; 253 ma trận nén giống hệt.
- drea mặc định làm hai file nhỏ đi 33,68%, `-x` 34,36%. Trên sáu mô hình trước, mặc định đạt 33,92–34,32%. Đây là mô hình mà mặc định nén kém nhất tới nay.

## Vì sao mặc định kém hơn ở đây

Chênh lệch giữa hai chế độ là 41,9 MB, phân bố như sau:

| Phần của mô hình | Cỡ gốc | Mặc định giảm | Phần trong 41,9 MB |
|---|---:|---:|---:|
| MLP, lớp 1–7 | 0,95 GB | **31,04%** | **70%** |
| MLP, các lớp khác | 3,92 GB | 34,21% | 16% |
| Attention | 0,68 GB | 33,84% | 10% |
| Bảng từ vựng và phần còn lại | 0,62 GB | 34,34% | 4% |

Lấy ma trận `gate_proj` ở lớp 1 và lớp 20 làm ví dụ. Ở lớp 20, số mũ trung bình của các hàng gần bằng nhau (độ lệch chuẩn 0,29), và mặc định chỉ thua `-x` 0,2% cỡ gốc. Ở lớp 1, độ lệch là 2,27, tức nhiều hàng có trọng số lớn gấp vài lần hàng khác, và mặc định thua 6,8%. Tính trên `gate_proj` của cả 36 lớp, hai con số đó đi cùng nhau rất chặt (hệ số tương quan 0,98).

Lý do hợp lý: một bảng dùng chung cho cả khối phải phục vụ cả hàng lớn lẫn hàng nhỏ, nên mã dài ra. `-x` đoán theo từng hàng, còn DXW dịch dãy bit theo từng hàng trước khi mã hoá, nên cả hai không bị. Điều này được xác nhận ở [bản thử cùng ngày](benchmark-261231-0318-drea-bf16-row-column-table-prototype-report.md): khi bảng xét tới hàng và cột, MLP lớp 1–7 giảm 34,67% thay vì 31,04%.

## Tốc độ và bộ nhớ của drea

Giây, file đến file, 18 luồng, số giữa của ba lượt, nén với `--no-verify`. Hai file chạy lần lượt.

| | Nén | Giải | RAM đỉnh khi nén / giải |
|---|---:|---:|---:|
| Mặc định | 2,86 | 2,01 | 181 / 135 MB |
| `-x` | 15,53 | 17,09 | 316 / 205 MB |

Với `-x`, một khối ở cuối bảng từ vựng đi qua mô hình tổng quát (phương pháp 2) và nhỏ đi 53% thay vì 33%. Các khối khác gần như đều đi phương pháp 13.

**Không so tốc độ với DXW.** DXW đo tốc độ sinh chữ khi chạy mô hình, drea đo nén và giải file. DXW cần CPU x86-64 có AVX-512 BF16 nên không chạy trên máy này.

## Hai công cụ dùng cho việc khác nhau

| | drea | DXW 6.3 |
|---|---|---|
| Dùng để | lưu trữ, tải về, sao lưu | chạy mô hình với ít RAM hơn |
| Chạy mô hình từ dạng nén | không | có, kết quả trùng bản gốc 603/603 lần so |
| Mô hình | bất kỳ file safetensors bfloat16 | bản công bố gắn với Qwen2.5-3B-Instruct |

File của DXW lớn hơn `-x` 0,72% là cái giá rất nhỏ cho việc nhân được thẳng từ dạng nén.

## Đo thế nào

- **Máy:** Apple M5 Pro, 18 nhân, 48 GB RAM, đang mở nhiều chương trình khác (tải trung bình 3,7 trước khi đo).
- **Mô hình:** `Qwen/Qwen2.5-3B-Instruct` bản `aa8e7253…`, đúng bản DXW ghim. SHA-256 của hai file trọng số và mã git của hai file nhỏ trùng `dxw/benchmark/source.json`.
- **Kiểm giải nén:** `cmp` với bản gốc và SHA-256, cả hai file, cả hai chế độ.
- **Phân bố theo ma trận:** khối nằm vắt qua hai ma trận được chia theo tỉ lệ byte, nên số của từng phần là gần đúng.
- **Phần của DXW** chạy trong một phiên Claude trên máy ảo Linux (Intel Xeon 2,1 GHz, 4 CPU). Tôi đọc kết quả lệnh ở đó, không tự chạy. Chi tiết ở [bình luận gửi tác giả](https://github.com/nclamvn/dx-audio/issues/1#issuecomment-8232469926).

## Chưa kiểm

- DFloat11 vẫn chưa chạy; ZipNN chưa chạy trên mô hình này.
- Mới một mô hình, và là mô hình mà tác giả DXW dùng để phát triển.

## Chỗ trống cần điền

1. **Có sửa chế độ mặc định cho các ma trận có hàng lệch nhau không?**
   - A. Làm bản thử trước. Đã làm trên mô hình này: nhỏ hơn mặc định 1,05% và nhỏ hơn DXW 0,72%, xem [bản thử cùng ngày](benchmark-261231-0318-drea-bf16-row-column-table-prototype-report.md). Tính cả sáu mô hình cũ thì nhỏ hơn mặc định 0,58%.
   - B. Giữ nguyên: ai cần nhỏ nhất thì dùng `-x`.
