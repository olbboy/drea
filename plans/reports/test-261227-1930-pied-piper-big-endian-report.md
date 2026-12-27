# `pp` trên máy big-endian

Ngày: 2026-12-27. Máy IBM Z (s390x) **giả lập** bằng QEMU 8.2, gcc 13.3. Chưa có máy thật để chạy.

Máy big-endian cất byte của một số theo thứ tự ngược với máy thường (x86-64, ARM). Ngày nay chủ yếu là máy chủ IBM Z.

## Kết quả

**Trước đây archive không trao đổi được giữa máy big-endian và máy thường. Nay đã sửa, và hai bên cho cùng một archive, trùng từng byte.**

| Kiểm trên s390x giả lập | Kết quả |
|---|---:|
| Bộ test đầy đủ | 129/129 |
| Archive tự nén so với x86-64 | 382/382 trùng |
| Archive tự nén, giải lại đúng | 382/382 |

- 382 archive là 191 file mẫu, mỗi file nén thường và nén `-x`. Vì archive trùng nhau nên việc giải lại cũng cho thấy s390x đọc được archive của x86-64.
- Bộ test có cả archive do các bản `pp` cũ tạo trên x86-64, và các archive bị cố ý phá.

## Trước khi sửa

Bản cũ dựng được trên s390x và tự giải lại đúng cái nó nén, nên không mất dữ liệu. Nhưng có hai lỗi:

1. **Hai bên từ chối archive của nhau**, với thông báo "is not a PPMO v2 or v3 file". Phần đầu file được ghi theo thứ tự byte của máy, không theo định dạng.
2. **Bảng số đo nén rất kém.** File `.f64` chứa số theo thứ tự byte của máy thường, và máy big-endian đọc ngược chúng. Một cột mẫu 96.000 byte:

| | Trước | Sau, như trên x86-64 |
|---|---:|---:|
| Nén thường | 51.152 | 6.737 |
| Nén `-x` | 7.888 | 6.685 |

## Đã sửa thế nào

- `src/bytes.h` mới là chỗ duy nhất đổi thứ tự byte. Mọi số trong file là little-endian, trên mọi máy.
- Trên máy thường các phép đổi này không làm gì: 382 archive không đổi một byte so với `main`, và tốc độ `ts` và `lz` như cũ.
- Riêng khi giải bảng `-x` bằng nhiều luồng, máy big-endian đi một đường riêng. Các mẫu cũ không chạm tới đường đó, nên bộ test có thêm một bảng, `bytes-first`, để kiểm nó. Bảng này được thêm sau lượt chạy 129 test ở trên; trên s390x nó được kiểm riêng với 1, 2 và 4 luồng, và nằm trong 382 archive.

## Giữ cho đúng về sau

CI có mục `big-endian`: dựng cho s390x, chạy bằng QEMU và so archive với x86-64. Mục này không chạy bộ test đầy đủ, vì giả lập chậm hơn khoảng 15 lần. Việc này có hiệu lực từ pull request đầu tiên chứa nó.

## Chưa kiểm

- **Máy IBM Z thật.** QEMU giả lập đúng phép tính, nhưng lỗi về thứ tự bộ nhớ giữa các luồng có thể không lộ ra. Tốc độ trên máy thật cũng chưa biết.
- Máy big-endian khác (POWER, MIPS), máy 32 bit, và clang cho s390x.
