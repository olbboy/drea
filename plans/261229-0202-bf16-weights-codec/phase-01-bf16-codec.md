# Giai đoạn 1: codec trọng số bf16

## Liên kết

- [plan.md](plan.md)
- Chỗ nối: `src/block_max.c` (chọn phương pháp cho từng khối), `src/drea_main.c` (nhận loại file, cắt khối), `src/cm.h` (bộ mã hoá số học và ô xác suất)
- Bản thử: `ppwf.h`, `ppw_container.h`, `ppw_file.c` trong thư mục đi kèm báo cáo ngày 28/12

## Tổng quan

Ưu tiên cao. Một file safetensors gồm 8 byte độ dài, một header JSON, rồi dữ liệu của các tensor nối nhau. Codec mới mã hoá các tensor kiểu `BF16`; phần còn lại chép nguyên.

## Phân tích rủi ro

**Điều đã biết**

| Điều | Nguồn |
|---|---|
| Mô hình của PPW đạt 10,504 bit mỗi trọng số trên 197 ma trận, khôi phục đúng từng bit | `results/ppw_sizes.txt`, `results/ppw_file.txt` |
| Container v3 cho mỗi khối một byte phương pháp; mã 0–12 đã dùng | `src/block_max.c:17` |
| `cm.h` chỉ dùng số nguyên, archive giống nhau trên mọi máy đã thử | `src/cm.h:10`, README |
| Khối dài nhất 64 MB; bộ đọc từ chối khối lớn hơn | `src/drea_main.c:63` |
| Bản thử dùng `dispatch`, số thực khi tính thang, `memcpy` theo thứ tự byte của máy | `ppw_container.h`, `ppwf.h` |

**Điều đang tin, xếp theo rủi ro**

| # | Điều đang tin | Nếu sai | Cách kiểm |
|---|---|---|---|
| 1 | Thang của cột tính trong một khối 16 MB gần bằng tính trên cả ma trận | file lớn hơn PPW | đo trên Qwen với khối 4, 16, 64 MB |
| 2 | Cắt khối giữa hàng không làm file lớn lên đáng kể | như trên | cùng phép đo |
| 3 | Tốc độ ngang bản thử (3,09 GB trong khoảng 5 giây, 12 luồng) | chậm hơn | đo thời gian |
| 4 | Bộ đọc header JSON tự viết chịu được header thật và header hỏng | bỏ sót tensor, hoặc lỗi bộ nhớ | test với header tự tạo; sanitizer; file Qwen thật |

## Kiến trúc

```
safetensors ─► đọc header (lúc nén) ─► bản đồ: đoạn nào là bf16, hàng rộng bao nhiêu
                                              │
khối n byte ở vị trí at ─► cắt thành các đoạn ─► payload phương pháp 13
```

Payload của một khối, sau byte phương pháp:

1. **Bảng đoạn.** Số đoạn, rồi với mỗi đoạn: byte thường (số byte), hoặc trọng số (số từ 16 bit, chiều rộng hàng, cột bắt đầu, cờ có dùng thang của cột).
2. **Số byte của vùng bit nhiễu.**
3. **Byte thường** của mọi đoạn không phải trọng số, để nguyên hoặc nén bằng `lz`.
4. **Bit nhiễu:** dấu và 5 bit thấp của phần lẻ, 6 bit cho mỗi trọng số không phải số 0, vô cực hay NaN, xếp liền nhau.
5. **Luồng mã số học:** với mỗi đoạn có cờ là thang của các cột (8 bit mỗi cột); với mỗi hàng là thang của hàng (12 bit); với mỗi trọng số là số mũ so với dự đoán và 2 bit cao của phần lẻ; với số 0, vô cực và NaN thêm sáu bit còn lại.

Mô tả đầy đủ nằm ở [docs/max-mode.md](../../docs/max-mode.md), mục "Trọng số bfloat16".

Một bộ ô xác suất dùng chung cho cả khối, bắt đầu lại ở mỗi khối.

## File

- Tạo: `src/codec_bf16.h`, `src/codec_bf16.c`, `tests/gen_bf16.py`, `tests/test-bf16.sh`
- Tạo thêm: `tests/fuzz/fuzz-bf16.c`
- Sửa: `src/block_max.h`, `src/block_max.c`, `src/drea_main.c`, `Makefile`, `tests/fuzz-decode.c`, `tests/test-fuzz.sh`, `tests/fuzz/gen_seeds.py`, `tests/fuzz/run.sh`, `tests/cross.py`, `README.md`, `ROADMAP.md`, `docs/max-mode.md`

## Việc cần làm

- [x] Test viết trước, chạy thấy đỏ
- [x] `codec_bf16`: đọc header, cắt đoạn, mã hoá, giải mã
- [x] Nối vào `block_max` và `drea_main`; tuỳ chọn `-k bf16`
- [x] `make test`, `make test-san`, `make test-fuzz`
- [ ] `make fuzz`: máy này không có libFuzzer, thay bằng bộ phá ngẫu nhiên dưới sanitizer; CI sẽ chạy bản thật
- [x] Đo trên Qwen: cỡ, thời gian, RAM, SHA-256; chọn cỡ khối mặc định
- [x] Rà soát mã, và sửa điểm được chỉ ra: file thưa và file trộn lớn hơn đường `lz`
- [x] README, ROADMAP, tài liệu định dạng, báo cáo số đo

## Tiêu chí xong

- Mọi file trong bộ test khôi phục đúng từng byte, kể cả header hỏng, tensor lệch byte lẻ, khối cắt giữa hàng
- Archive không phụ thuộc số luồng hay cờ biên dịch
- Archive bị phá không bao giờ cho output sai
- Qwen2.5-1.5B: không lớn hơn PPW quá 0,2%, SHA-256 sau khi giải trùng bản gốc
- Các test cũ vẫn đạt, archive cũ không đổi một byte (`make bench-max-check` phần telemetry)

## Rủi ro và an toàn

- **File lạ:** bộ giải kiểm mọi độ dài trước khi cấp bộ nhớ; cấp phát không vượt cỡ khối. Fuzz bằng `fuzz-block` (chọn 4, phương pháp 13) và `fuzz-decode`.
- **Header lạ:** bộ đọc JSON chỉ chạy lúc nén, giới hạn 100 MB, không đệ quy.
- **Giấy phép:** không có mã LGPL hay GPL.

## Bước sau

Đo trên nhiều mô hình hơn; float16; phần chạy ở kho riêng nếu số đo đủ tốt.
