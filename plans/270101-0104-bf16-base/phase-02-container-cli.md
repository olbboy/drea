# Giai đoạn 2: container 4 và dòng lệnh

## Liên quan

[plan.md](plan.md) · [giai đoạn 1](phase-01-block-codec.md) · `src/drea_main.c`, `src/os.{c,h}`

## Tổng quan

Ưu tiên cao, đã làm. Người dùng đưa bản gốc lúc nén và lúc giải; archive nhớ bản gốc nào để báo lỗi cho rõ.

## Phân tích giả định

| Sự thật | Kiểm ở đâu |
|---|---|
| `arc_open` không đọc ô `flags`, chỉ nhận phiên bản 2 và 3 | `src/drea_main.c` |
| Phần meta hiện chỉ dành cho `vid`; codec khác có meta thì bị từ chối | `arc_open` |
| Nén trọng số xong thì drea mặc định đọc lại để kiểm | `cmd_compress`, biến `verify` |
| `os.h` chưa có cách đọc theo vị trí để nhiều luồng dùng chung một file | `src/os.h` |

| Giả định | Rủi ro | Cách kiểm |
|---|---|---|
| Nhiều luồng cùng đọc bản gốc không làm chậm đáng kể | vừa | đo từ file đến file ở giai đoạn 3 |

## Kiến trúc

**Header.** Phiên bản 4, codec `lz`, các ô khác như phiên bản 3. Phần meta, tối đa 300 byte:

| Ô | Cỡ |
|---|---|
| cỡ file bản gốc | u64 |
| CRC-32 của header safetensors bản gốc, gồm 8 byte độ dài | u32 |
| độ dài tên, rồi tên file không kèm thư mục (UTF-8) | u8 + tối đa 255 |

Tên chỉ để in ra. Bộ giải không bao giờ mở file theo tên này, và thay ký tự điều khiển trước khi in.

**Khi nào ghi phiên bản 4.** Chỉ khi có `--base` và ít nhất một khối dùng phương pháp 16. Vì phiên bản nằm ở header, vốn đã được ghi lại lần cuối, nhưng meta thì chiếm chỗ trước các khối, nên nếu không khối nào dùng 16 thì drea báo "bản gốc không giúp gì" và nén lại theo cách thường, ghi đè lên cùng file ra.

**Đọc bản gốc.** Thêm `os_read_at(file, vị trí, bộ đệm, số byte)`: `pread` trên Mac và Linux, `ReadFile` kèm vị trí trên Windows. Mỗi luồng có một bộ đệm bằng một khối, nên RAM thêm tối đa `số luồng × cỡ khối`, cộng 1 MB bảng mỗi luồng. Không ánh xạ cả file vào bộ nhớ, để một file bị cắt ngắn giữa chừng ra lỗi đọc chứ không làm chương trình sập.

**Lệnh.**

| Lệnh | Hành vi |
|---|---|
| `c --base G vào ra` | ép codec bf16; `vào` không phải safetensors bfloat16 thì báo lỗi |
| `d`, `t`, `v` `--base G` | cần khi archive là phiên bản 4 |
| `d`, `t`, `v` thiếu `--base` | lỗi, in tên và cỡ bản gốc cần có |
| `--base` với archive phiên bản 2, 3 | lỗi: archive này không cần bản gốc |
| `--base` cùng `-k` khác `bf16`, `-g`, `index`, `cut` | lỗi cách dùng |

**Thứ tự kiểm bản gốc khi giải:** cỡ file, rồi header, rồi CRC từng khối. Ví dụ đưa bản Instruct thay cho bản gốc: cỡ và header trùng nhau, nhưng khối đầu tiên có trọng số khác nên bị chặn ở đó. Sau cùng vẫn còn CRC của toàn file như hôm nay.

**Chặn ghi đè.** File ra trùng bản gốc (`os_same`) thì từ chối, cả khi nén lẫn khi giải. Đây là lỗi nguy hiểm nhất của tính năng: mất bản gốc là mất mọi archive dựa vào nó.

## File

- **Sửa:** `src/drea_main.c`, `src/os.{c,h}`, `tests/cross.py`, `tests/fuzz/fuzz-archive.c`, `Makefile`.
- **Tạo:** `tests/test-base.sh`, `tests/base-v1.b64`.

## Các bước

1. Viết `test-base.sh` trước và xem đỏ.
2. Thêm `os_read_at` cho cả ba hệ điều hành.
3. Đọc và ghi container 4; tách phần đọc meta của `vid` khỏi phần mới.
4. Thêm `--base` cho `c`, `d`, `t`, `v`, kể cả bước tự đọc lại sau khi nén.
5. Lời hướng dẫn và thông báo lỗi.

## Việc cần làm

- [x] Test đỏ
- [x] `os_read_at`
- [x] Container 4
- [x] Dòng lệnh, thông báo
- [x] Mọi test cũ vẫn xanh

## Tiêu chí xong

- Mốc 2 và 4 trong plan.md có test.
- Test riêng cho: thiếu bản gốc; bản gốc khác cỡ; khác header; đổi một bit trong trọng số có dùng; file ra trùng bản gốc; bản gốc bị cắt ngắn; tên file có dấu và có ký tự điều khiển.
- Đổi một bit ở phần bản gốc không khối nào dùng thì vẫn giải đúng.
- 1 và 18 luồng ra cùng archive; `cross.py` xanh trên các máy trong CI.
- Bản drea hiện nay gặp archive mới thì nói không nhận ra phiên bản, không nói file hỏng.

## Rủi ro

| Rủi ro | Cách giảm |
|---|---|
| Người dùng xoá bản gốc rồi mới biết cần nó | in một dòng nhắc sau khi nén; nói rõ trong README |
| Bản gốc bị sửa giữa lúc nén | bước đọc lại sau khi nén sẽ phát hiện |

## An toàn

CRC-32 chống nhầm và hỏng, không chống người cố ý giả bản gốc. Archive chỉ chứa phần chênh lệch cũng không phải là mã hoá bảo mật.

## Tiếp theo

[Giai đoạn 3](phase-03-measure-docs.md).
