# `ts` tìm được bước của số đọc thô đã qua float32

Ngày: 2026-12-27. Số từng bảng: [CSV](benchmark-261227-ts-float.csv). Làm tiếp phát hiện ở [báo cáo trước](benchmark-261227-0610-pied-piper-ts-columns-report.md).

## Kết quả

**Lợi rất lớn trên hai bảng, nhưng kiểu dữ liệu này hiếm.** Đo 89 bảng và cột đơn thật: 7 nhỏ đi, trong đó chỉ 3 đáng kể; 82 giữ nguyên cỡ, không bảng nào to ra.

| Bảng | Cỡ, byte | Nén, 1 luồng, MB/s | Giải, 1 luồng, MB/s |
|---|---:|---:|---:|
| hop-noi-rong: 40 cột, PVDAQ | 1.441.616 → 665.137 (**−53,9%**) | 92 → 56 | 138 → 117 |
| hop-noi-giu: 40 cột, cùng nguồn | 2.149.374 → 1.100.410 (**−48,8%**) | 50 → 47 | 105 → 94 |
| sau-9654: trạm không khí, OpenAQ | 104.495 → 101.931 (**−2,5%**) | 21 → 19 | 91 → 90 |
| pv2105-inverter | 2.107.917 → 2.101.035 (−0,3%) | 61 → 58 | 104 → 105 |
| eeg-muse, gia-toc-4-vi-tri, pv2107-electrical | dưới 0,05% | | |

hop-noi-rong chậm đi nhiều hơn vì trước đây bị nhận là một cột, nay nhận đúng 40 cột. Với bốn luồng nó giải chậm gần một nửa: 371 → 194 MB/s.

## Trên dữ liệu chưa từng thấy thì gần như không lợi

Cách làm được nghĩ ra từ hai bảng đầu, nên con số của chúng không nói gì về dữ liệu khác. Để kiểm, tôi tải 23 bảng từ OpenAQ (trạm đo không khí nhiều nước), cố ý chọn trạm có số in ra từ float32, và chỉ chạy `pp` lên đó sau khi đã viết xong cách tìm bước.

- **1 trên 23 bảng nhỏ đi (−2,5%), 22 bảng không đổi.** Tổng cả tập: −0,08%.
- Lý do: các số này là trung bình theo giờ, đã nhân hệ số đổi đơn vị. Gần như số nào cũng khác nhau (13.157 giá trị khác nhau trong 13.178 số ở một cột), nên không có bước để tìm.
- Tôi cũng xem một file ở mỗi hệ trong 996 hệ PVDAQ dạng CSV. Đọc được 983 hệ, 2.961 cột: không cột nào có kiểu này, vì phần lớn là số trung bình.

Vậy cách này chỉ giúp **số đọc thô từ bộ đổi tín hiệu**, được nhân hệ số bằng float32 rồi in ra chữ. Ai có dữ liệu như vậy thì file nhỏ đi khoảng một nửa.

## Đã làm gì

Hai bảng PVDAQ thật ra là số đếm nhân 500/4095, tính bằng float32, rồi in bằng ít chữ số nhất mà vẫn đọc lại đúng số float32 đó. `ts` cũ thấy bước nhân, nhưng phải ghi riêng phần lệch do làm tròn cho từng số. Phần đó chiếm 87–99% dung lượng.

1. **Bộ giải nay tự in lại số float32** theo đúng cách trên, hoặc với 3–6 chữ số cố định như `%g` của C. Phần lệch biến mất.
2. **Bộ nén tìm bước trên thang float32**: thử bước đo được, phân số ngắn, rồi số float32 liền kề. Bước này chỉ chạy khi cách cũ còn thừa phần lệch hoặc cần từ 6 chữ số thập phân.
3. **Nhận số cột bớt chặt một điều kiện**, nên hop-noi-rong ra đúng 40 cột. Không bảng nào khác đổi số cột.

## Với `-x`

| Bảng | Cỡ, byte | Nén, giây | Giải, giây |
|---|---:|---:|---:|
| hop-noi-rong | 928.813 → 576.767 (−37,9%) | 21 → 23 | 20,5 → 1,0 |
| hop-noi-giu | 2.043.506 → 904.269 (−55,7%) | 21 → 53 | 17,0 → 2,5 |
| sau-9654 | 104.281 → 101.716 (−2,5%) | 1,5 → 1,4 | 0,1 → 0,1 |

Bốn luồng, tính theo đồng hồ, một lượt duy nhất.

## Tốc độ các bảng khác

Một luồng, nén: 12 bảng gốc ×0,99, tập A ×0,97, B ×0,97, D ×0,99, E ×0,98, F ×1,01, H ×0,98. Giải: ×0,98 đến ×1,00. Các chênh lệch này sát mức nhiễu của máy.

## Tương thích

- **Archive cũ vẫn giải được:** 33 archive của các bản trước, cộng archive do bản liền trước tạo từ 174 file thử.
- **`pp` cũ không giải được cột kiểu mới.** Nó báo lỗi và không ghi file, chứ không cho ra số sai. Cột không dùng cách mới thì archive giống hệt từng byte.

## Lỗi tìm ra khi fuzz, đã sửa trước khi commit

Bản nháp có hai chỗ ép số quá lớn sang số nguyên khi cột lẫn vài giá trị khổng lồ. File vẫn khôi phục đúng, nhưng kết quả ép tuỳ bộ xử lý, nên archive có thể khác nhau giữa các máy. `make test-san` không thấy vì gcc không bật kiểm tra này sẵn; nay đã bật thêm cho `test-san` và `test-fuzz`, và đã xác nhận nó bắt được chỗ thứ nhất.

## Kiểm chứng

| Việc | Kết quả |
|---|---|
| Bộ test | 127 test đạt (thêm 1), và đạt lần nữa dưới ASan, UBSan và kiểm tra ép kiểu |
| So với bản trước trên 174 file thử, thường và `-x` | chỉ 6 file đổi, đều có cột float32; còn lại trùng từng byte |
| 699 bảng ngẫu nhiên, nhiều cột float32 | khôi phục đúng; tổng −9%, xấu nhất +0,1% |
| 48.771 bảng ngẫu nhiên lẫn số khổng lồ và vô cực, có kiểm tra ép kiểu | khôi phục đúng, không lỗi |
| Bản dựng và số luồng | gcc, clang, `-O0`, `-march=native`, tắt AVX2, 1–4 luồng: trùng nhau trên 23 bảng |
| Fuzz theo độ phủ | `roundtrip` 20 phút CPU trên mã cuối; `block` và `archive` 5 phút mỗi bộ, ngay trước lần sửa cuối ở phía nén: không lỗi |
| ThreadSanitizer | nén và giải 3 bảng bằng 4 luồng: không cảnh báo |

Chưa kiểm trên ARM. Tốc độ là lần tốt nhất trong 2–3 lượt, hai bản chạy xen kẽ trên cùng máy ảo 4 nhân, bỏ tự kiểm. Một luồng tính theo thời gian CPU, bốn luồng theo đồng hồ.
