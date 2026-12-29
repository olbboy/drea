# Giai đoạn 1: đường nhanh cho trọng số bf16

## Liên kết

- [plan.md](plan.md)
- Chỗ nối: `src/codec_bf16.c` (khung của khối), `src/block_max.c` (chọn phương pháp), `src/drea_main.c` (lời hướng dẫn)
- Bản thử: mô tả và số đo ở [báo cáo](../reports/benchmark-261229-1046-drea-bf16-fast-path-prototype-report.md)

## Phân tích rủi ro

**Điều đã biết**

| Điều | Nguồn |
|---|---|
| Bộ mã tra bảng đạt 34,10% trên sáu mô hình, nén 5,0 GB/s và giải 4,5 GB/s với 18 luồng | báo cáo bản thử |
| 16.384 trạng thái cho file nhỏ hơn 4.096 trạng thái 0,1% với cùng tốc độ | đo trên Qwen khi làm bản thử |
| Trừ số mũ trung bình của hàng trước khi tra bảng không giúp gì | ước lượng trên SmolVLM |
| Mô hình tổng quát của `-x` chạy 0,2–1 MB/s mỗi luồng | lời hướng dẫn của `drea` |
| CRC-32 của drea dùng bảng 8 lát, tính trong luồng của từng khối | `src/crc32.h`, `src/drea_main.c` |

**Điều đang tin, xếp theo rủi ro**

| # | Điều đang tin | Nếu sai | Cách kiểm |
|---|---|---|---|
| 1 | Kiểm biên và CRC không làm mất phần lớn tốc độ của bản thử | mốc "nhanh hơn 3 lần" không đạt | đo trên sáu mô hình |
| 2 | Cách drea đọc và ghi file không phải là nút cổ chai | như trên | cùng phép đo; nếu sai thì báo, không sửa trong phạm vi này |
| 3 | Gom trọng số của nhiều đoạn vào một vùng tạm không tốn đáng kể | chậm trên mô hình nhiều tensor nhỏ | đo trên SmolVLM (471 tensor trong 123 khối) |
| 4 | Bộ giải mới không đọc hay ghi ra ngoài vùng nhớ với archive hỏng | lỗi bộ nhớ | sanitizer, fuzz, archive bị phá trong `make test` |

## Định dạng của khối, sau byte phương pháp 14

Các số ghi 7 bit mỗi byte, phần thấp trước, như ở phương pháp 13.

1. Số đoạn, rồi với mỗi đoạn `độ dài × 2 + loại`: loại 0 là byte thường, loại 1 là trọng số (độ dài tính bằng số trọng số).
2. `số byte × 2 + cách ghi`, rồi byte thường của mọi đoạn, như ở phương pháp 13.
3. Bảng tần suất: số ký hiệu có mặt, rồi với mỗi ký hiệu theo thứ tự tăng: khoảng cách tới ký hiệu trước và số trạng thái của nó. Tổng số trạng thái phải bằng 16.384. Bảng trạng thái được rải với bước 10.243; bước này là một phần của định dạng.
4. Hai trạng thái cuối của bộ mã (2 byte mỗi cái), số bit đệm ở đầu luồng (1 byte), số byte của luồng, rồi luồng bit.
5. 6 bit của mỗi trọng số, xếp liền từ bit thấp của từng byte.

## Việc cần làm

- [x] Bản thử và số đo
- [x] Test viết trước: mặc định ra phương pháp 14, `-x` ra 13 và không lớn hơn mặc định, archive bị phá của cả hai, luồng fuzz cho cả hai
- [x] `src/bf16_table.c`, `src/bf16_table.h`: bộ mã tra bảng trên một dãy trọng số
- [x] `src/codec_bf16.c`: `bf16_encode_fast`, `bf16_decode_fast`
- [x] `src/block_max.c`: phương pháp 14, cách chọn ở mặc định và ở `-x`
- [x] `make test`, `make test-san`, `make test-fuzz`, bộ phá ngẫu nhiên
- [x] Rà soát mã độc lập
- [x] Đo trên sáu mô hình, cập nhật README, ROADMAP, `docs/max-mode.md`

## Tiêu chí xong

- Ba mốc ở plan.md đạt, hoặc mốc nào không đạt được ghi rõ kèm số đo.
- `make test`, `make test-san`, `make test-fuzz` đạt; không cảnh báo với `-Wall -Wextra`.
- Archive giống nhau từng byte với 1 và nhiều luồng, và giữa `-O0`, `-O2`, `-O3`.
