# Giai đoạn 1: phương pháp 16, nén một khối theo bản gốc

## Liên quan

[plan.md](plan.md) · [kết quả thử](spikes/spike-results.md) · `src/codec_bf16.{c,h}`, `src/block_max.{c,h}` · [max-mode.md](../../docs/max-mode.md)

## Tổng quan

Ưu tiên cao, đã làm. Đưa cách mã hoá của `spikes/delta.c` vào drea, dưới dạng một khối tự mô tả.

## Phân tích giả định

| Sự thật | Kiểm ở đâu |
|---|---|
| Cách mã hoá cho 7,06 và 4,175 bit mỗi trọng số | `spikes/spike-results.md` |
| `bf16_tensor_t` không giữ tên tensor | `src/codec_bf16.h` |
| Khối có thể bắt đầu và kết thúc giữa một trọng số | `block_runs`, `src/codec_bf16.c` |

| Giả định | Rủi ro | Cách kiểm |
|---|---|---|
| Bản tinh chỉnh của cộng đồng cũng lợi | đã kiểm: giảm 85,79% và 62,32% | `spikes/spike-results.md` |
| Khối có trọng số không ghép được là hiếm | vừa | đếm khối trên hai mô hình đã đo |
| Dạng khối thêm không quá 0,3% so với bản thử | thấp | mốc 1 |

## Ý chính

Ví dụ: trọng số gốc 0,02000, bản tinh chỉnh 0,02020. Coi mỗi trọng số là một số thứ tự trên trục số thì chỉ cần ghi "đi lên mấy bước". Bước đi thường nhỏ, và bản gốc càng gần 0 thì số bước càng lớn; nên độ lớn của trọng số gốc chọn bảng mã.

## Kiến trúc

**Biến đổi một trọng số.** `ord(u)` là phần độ lớn 15 bit `m` nếu dương, `−1−m` nếu âm: một đối một trên đủ 65.536 giá trị, gồm cả −0, vô cực và NaN. Hiệu `d = ord(mới) − ord(gốc)`, đổi dấu nếu trọng số gốc âm, rồi gấp thành số không âm `z` (0, −1, 1, −2, 2 thành 0, 1, 2, 3, 4).

**Ký hiệu.** `z` dưới 16 là ký hiệu chính nó. Lớn hơn thì ký hiệu gồm vị trí bit cao nhất và 2 bit kế tiếp, phần còn lại chép nguyên. Tổng cộng 68 ký hiệu; bản thử chừa 72 nhưng bốn cái cuối không bao giờ xảy ra.

**Bảng.** 128 bảng, mỗi bảng 2.048 phần. Trọng số gốc chọn bảng: `(m >> 5) − 400`, kẹp trong 0–127, tức mỗi phần tư của một số mũ là một bảng. Mã hoá bằng rANS (cùng họ với bộ mã tra bảng tANS drea đang dùng, giải bằng một phép nhân thay cho bảng trạng thái), bốn trạng thái 32 bit xen kẽ.

**Bố cục khối**, sau byte phương pháp 16. Số ghi 7 bit mỗi byte, phần thấp trước, như phương pháp 15:

1. Số đoạn; mỗi đoạn là `độ dài × 2 + loại`. Loại 0 là byte thường. Loại 1 là trọng số, kèm vị trí byte trong bản gốc, đúng 8 byte.
2. CRC-32 của mọi byte bản gốc mà khối dùng, theo thứ tự các đoạn, 4 byte.
3. `số byte × 2 + cách ghi`, rồi byte thường: để nguyên hoặc qua `lz`.
4. 128 bảng đếm: số ký hiệu, rồi số phần của từng ký hiệu.
5. Số byte phần chép nguyên, rồi phần đó.
6. Bốn trạng thái cuối, số byte của luồng, rồi luồng.

Trọng số không ghép được với bản gốc nằm trong byte thường. Khối nào có hơn một phần tư như vậy thì giao thẳng cho phương pháp 15, trừ khi có `-x`: `lz` mất 2,8 giây cho 4 MB trọng số mới. Với YarnGPT2, cách này nhanh gấp 9 lần và to thêm 0,7%.

**Ghép với bản gốc**, chỉ làm lúc nén. Tensor ghép khi cùng tên, cùng kiểu BF16 và cùng kích thước mọi chiều trừ chiều đầu. Khác số hàng thì phần đầu chung được ghép, phần dư coi như không ghép được.

**Chọn cách.** Khối nào cũng thử cả 16 lẫn cách thường rồi giữ cái nhỏ hơn. Ban đầu khối nào dưới 60% thì bỏ qua cách thường. Rà soát cho thấy trọng số chỉ có ba mức giá trị khi đó to gấp 4,4 lần so với không dùng bản gốc, nên đã bỏ lối tắt này; nén chậm đi khoảng 26–29%.

**Giao diện:** xem `src/codec_delta.h`.

`delta_base_t` chỉ có một hàm đọc "n byte từ vị trí p". Codec không biết đó là file, nên fuzz được bằng bộ nhớ.

## File

- **Tạo:** `src/codec_delta.{c,h}`, `tests/fuzz/fuzz-delta.c`.
- **Sửa:** `src/codec_bf16.{c,h}` (giữ tên và kích thước tensor để ghép), `src/block_max.{c,h}`, `Makefile`, `tests/fuzz-decode.c`.

## Các bước

1. Viết test trước và xem đỏ: khứ hồi các ca ở "Tiêu chí xong", khối cắt giữa trọng số, archive mẫu cố định.
2. Cho bộ đọc header giữ tên tensor; thêm hàm ghép.
3. Viết bộ nén, bộ giải trong `codec_delta.c`; đọc ghi số qua `bytes.h` để không phụ thuộc thứ tự byte của máy.
4. Nối vào `bm_encode`, `bm_decode`. Phương pháp 16 mà không có bản gốc thì bị từ chối.
5. Chạy ASan, UBSan, fuzz bộ giải.

## Việc cần làm

- [x] Test đỏ
- [x] Ghép tensor
- [x] Nén và giải
- [x] Chọn cách cho từng khối
- [x] Fuzz và sanitizer sạch

## Tiêu chí xong

- Khứ hồi đúng: đủ 65.536 giá trị; bản gốc trùng hệt; bản gốc không liên quan; nhiều số 0; NaN; thêm và bớt hàng; tensor thiếu trong bản gốc; dữ liệu bắt đầu ở byte lẻ.
- Thêm từ mới (tensor thêm hàng) vẫn ghép được phần chung.
- Một test sửa bước biến đổi ở cả hai chiều phải bị archive mẫu bắt.

## Rủi ro

| Rủi ro | Cách giảm |
|---|---|
| Bộ nén và bộ giải cùng sai một kiểu, khứ hồi vẫn xanh | archive mẫu cố định, như `tests/bf16-v2.b64` |
| Bảng giải 1 MB mỗi luồng làm chậm máy có bộ nhớ đệm nhỏ | **chưa đo trên máy x86-64 thật**; qua Rosetta một luồng giải 258 MB/s, phương pháp 15 là 753. Phải đo trước khi phát hành, vì sau đó định dạng không đổi được |

## An toàn

Khối là dữ liệu không tin được. Kiểm mọi độ dài và vị trí trước khi cấp bộ nhớ; tổng byte đọc từ bản gốc không vượt cỡ khối; bảng phải cộng đúng 2.048; luồng và phần chép nguyên phải dùng hết.

## Tiếp theo

[Giai đoạn 2](phase-02-container-cli.md).
