# Nén bản tinh chỉnh theo mô hình gốc: `--base`

Ngày: 2027-01-01 · Trạng thái: giai đoạn 1 và 2 xong · Giai đoạn 3 xong phần tài liệu và x86-64

## Dùng chữ gì

- **Bản gốc**: mô hình trước khi tinh chỉnh, ví dụ `Qwen2.5-3B`. **Bản tinh chỉnh**: mô hình học tiếp từ nó, ví dụ `Qwen2.5-3B-Instruct`.
- **Khối**: đoạn 4 MB của file, được nén độc lập. **Phương pháp**: byte đầu khối, cho biết khối nén bằng cách nào.
- **CRC-32**: con số 4 byte tính từ dữ liệu, dùng để phát hiện dữ liệu bị đổi do nhầm hoặc hỏng.

## Kết quả mong đợi

```
drea c --base goc.safetensors tinh-chinh.safetensors out.drea
drea d --base goc.safetensors out.drea tinh-chinh.safetensors
```

File ra giống bản tinh chỉnh từng byte. drea với `--base`, đo ngày 01/01/2027 ([chi tiết](spikes/spike-results.md)):

| | Không nén | drea hiện nay | Có bản gốc |
|---|---|---|---|
| SmolLM2-360M-Instruct, cả file | 723.674.912 | 475.210.043 | **319.503.466** (−55,85%) |
| Smol-Hub-tldr (cộng đồng), cả file | 723.688.352 | 474.674.654 | **102.873.536** (−85,78%) |
| YarnGPT2 (cộng đồng), cả file | 731.539.240 | 470.836.396 | **278.185.573** (−61,97%) |
| Qwen2.5-3B-Instruct, năm ma trận | 152.043.520 | 99.918.439 | **39.672.885** (−73,9%) |

Tính cả bản gốc, bốn file của họ SmolLM2-360M từ 2.903 MB còn 1.175 MB (giảm 59,5%; drea hiện nay 34,7%). Mô hình lẻ không được lợi gì.

## Mốc phải đạt

1. SmolLM2-360M-Instruct không lớn hơn bản thử quá 0,3%: tối đa 320.457.786 byte.
2. Không có `--base` thì archive giống hệt archive của drea hôm nay từng byte.
3. Với `--base`, archive không lớn hơn 0,1% so với khi không có, kể cả khi bản gốc không liên quan.
4. Thiếu bản gốc, đưa nhầm hay bản gốc bị sửa: báo lỗi rõ, không để lại file ra sai.
5. Archive giống nhau trên mọi máy và mọi số luồng; RAM không phụ thuộc cỡ file.

## Quyết định chính

| Quyết định | Lý do |
|---|---|
| Khối mới dùng phương pháp 16, mỗi khối tự chọn 16 hoặc cách cũ | Khối nào bản gốc không giúp thì vẫn nhỏ như hôm nay |
| Archive ghi phiên bản container 4 | drea cũ từ chối ngay. Không dùng ô `flags`: bản cũ không đọc ô này nên sẽ báo nhầm là file hỏng |
| Archive ghi sẵn trọng số ứng với chỗ nào trong bản gốc | Bộ giải không phải đọc header của mô hình, đúng nguyên tắc đang có của drea |
| Mỗi khối ghi CRC-32 của phần bản gốc nó dùng | Phát hiện đúng chỗ bị đổi mà không phải đọc hết bản gốc một lượt riêng |
| Ghép ma trận theo tên; khác số hàng thì dùng phần hàng chung | Bản tinh chỉnh hay thêm vài từ mới vào cuối bảng từ |
| Một lần chạy nhận một file gốc | Đủ cho mô hình nhiều file nếu hai bên chia giống nhau: đúng ở 3 trên 4 cặp đã xem |

## Các giai đoạn

| # | Giai đoạn | Trạng thái |
|---|---|---|
| 1 | [Phương pháp 16: nén một khối theo bản gốc](phase-01-block-codec.md) | xong |
| 2 | [Container 4 và dòng lệnh](phase-02-container-cli.md) | xong |
| 3 | [Đo, rà soát, tài liệu](phase-03-measure-docs.md) | tài liệu, rà soát, x86-64 xong; Qwen2.5-3B trọn file đã đo; đã so cỡ với công cụ khác, và tốc độ với ZipNN và BitX |

Hai giai đoạn đầu phải vào cùng một lần gộp: phương pháp 16 không có container 4 thì không dùng được.

## Leo đã chốt, ngày 01/01/2027

1. **Không ghi SHA-256 của bản gốc**, chỉ ghi tên và cỡ file. Ghi mã này sẽ tốn thêm khoảng 11 giây cho 6,2 GB (tính từ 0,57 GB/s đo bằng `shasum`), mà việc chặn nhầm bản gốc đã có CRC của từng khối.
2. **Có ghi tên file gốc**, không kèm thư mục.
3. **Một `--base` mỗi lần chạy.** Hai mô hình chia file khác nhau (đã gặp ở Qwen2.5-Coder-7B-Instruct) thì bản đầu chấp nhận nén kém hơn.
4. **Đo bản tinh chỉnh của cộng đồng trước khi viết mã.** Ngưỡng làm tiếp là 45%. Đã đo ngày 01/01/2027: 85,79% và 62,32%, đạt.

## Ngoài phạm vi

float16, float32, GGUF; bản gốc ở dạng `.drea`; tự tìm hay tự tải bản gốc; nối nhiều đời tinh chỉnh; chạy mô hình thẳng từ archive; LoRA.
