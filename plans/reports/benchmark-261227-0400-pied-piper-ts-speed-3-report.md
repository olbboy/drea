# `ts` nén bảng nhiều cột nhanh hơn khoảng 1,2 lần, cỡ gần như giữ nguyên

Ngày: 2026-12-27. Số từng bảng: [CSV](benchmark-261227-ts-speed-3.csv). Tiếp theo [lần tăng tốc thứ hai](benchmark-261227-0245-pied-piper-ts-speed-2-report.md). Đây là chế độ thường, không có `-x`.

## Kết quả

| Bỏ tự kiểm | Nén, 1 luồng | Nén, 4 luồng | Cỡ, byte |
|---|---:|---:|---:|
| 12 bảng gốc, 398 MB | 57,1 → **68,6** MB/s (×1,20) | 158 → **176** (×1,11) | 26.560.053 → 26.559.489 (−0,002%) |
| Tập C, 6 bảng 25–160 cột, dùng để chỉnh | 47,9 → **59,6** (×1,24) | 127 → **149** (×1,17) | 14.765.144 → 14.764.574 (−0,004%) |
| Tập A, 9 bảng, dùng để chỉnh | 56,5 → **61,2** (×1,08) | 103 → **106** (×1,03) | 2.163.955 → 2.163.476 (−0,022%) |
| Tập B, 9 bảng nhỏ, chỉ đo khi đã chốt mã | 21,2 → 21,6 (×1,02) | 27,6 → 26,8 (×0,97) | 938.318 → 938.311 |

- **Lợi nhiều nhất ở bảng rộng:** bảng 48 cột và 160 cột nhanh hơn 1,4–1,7 lần tuỳ lượt đo.
- **Bảng nhỏ, ít cột không được gì.** Tập B đứng yên trong sai số đo.
- **Giải nén không đổi.**
- **RAM tăng nhẹ:** bảng 39 cột, 1 GB, 4 luồng: 132 → 139 MB. Trong 30 bảng, nhiều nhất là thêm 3 MB với một luồng và 24 MB với bốn luồng (pv9068-combiner).
- Lớn thêm nhiều nhất là pv2107-electrical, 3.032 byte (+0,040%).

## So với trước khi có đoán chéo cột

Ba bản chạy cạnh nhau, một luồng, bỏ tự kiểm:

| | Chưa đoán chéo | Trước lần này | Nay |
|---|---:|---:|---:|
| Tập A | 59,0 MB/s | 58,5 | **61,5** |
| Tập B | 18,7 MB/s | 21,2 | **21,9** |
| 12 bảng gốc | **102,9 MB/s** | 59,8 | 68,1 |

**12 bảng gốc vẫn chưa lấy lại đủ: còn chậm hơn 34%, trước lần này là 42%** ở cùng lượt đo. Một lượt khác cho 29% và 40%. Báo cáo trước ghi 37%, đo ở một lượt khác. Phần thời gian còn lại đã rải ra nhiều việc nhỏ, không việc nào quá 8%, nên muốn nhanh hơn hẳn thì phải thử ít cột bên trái hơn và chịu file to hơn.

## Đã làm gì

1. **Mỗi cột chỉ được đổi sang số nguyên một lần.** Trước đây một cột giúp 16 cột bên phải thì bị đọc và đổi lại 16 lần. Nay kết quả được giữ, 6 byte mỗi số, và bỏ khi không còn ai cần.
2. **Tìm cột giúp được bằng số thực 32 bit**, 8 số một lượt. Trọng số ghi vào archive vẫn tính bằng 64 bit.
3. **Chọn độ mạnh của gợi ý bằng cách đếm** thay cho ghi thử tới bốn lần. Trên 543 cột của tập A và C, 518 cột cho cùng lựa chọn.
4. **Sắp xếp số nguyên theo 11 bit một lượt** thay cho 8.

## Đã thử và bỏ

- **Tính CRC bằng lệnh nhân không nhớ:** riêng phần CRC đạt 22 GB/s, nhưng cả lần nén không nhanh hơn đo được.
- **Giữ lại vùng nhớ đã xin** thay cho trả về hệ điều hành: lợi không rõ, tốn thêm tới 11 MB.

## Tập C

Sáu bảng từ dữ liệu mở PVDAQ (2023 Solar Data Prize, nhà máy 7333 và 9069), không trùng hệ thống nào của 12 bảng gốc hay tập B. **Tập C được đo với số cột cho sẵn**, không phải do `pp` tự nhận, vì một điểm yếu có sẵn từ trước:

| Bảng | `pp` tự nhận | Cỡ khi tự nhận | Cỡ khi cho đúng số cột |
|---|---:|---:|---:|
| chuoi-dc-25 | 1 cột | 2.647.954 | 2.046.905 (−22,7%) |
| nha-may-ac-48 | 1 cột | 1.961.710 | 1.879.040 (−4,2%) |
| nha-may-ac-160 | 2 cột | 6.471.775 | 6.273.033 (−3,1%) |
| hop-noi-giu | 40 cột, đúng | 2.149.744 | như nhau |
| nha-may-dc-60 | 2 cột | 562.753 | 574.338 (+2,1%) |
| hop-noi-rong | 1 cột | 1.441.616 | 1.842.084 (+27,8%) |

Khi các cột cùng loại nằm cạnh nhau, `pp` hay nhận nhầm số cột. Ba bảng to hơn mức có thể, hai bảng thì nhận "sai" lại cho file nhỏ hơn. Lần này không sửa chỗ đó. Các bảng này vì vậy cũng chưa được hưởng phần tăng tốc khi dùng bình thường.

## Tương thích

Định dạng không đổi. `pp` bản trước giải được archive mới và ngược lại trên cả 30 bảng của ba nhóm G, A, B; 21 archive `-x` tạo bằng bản cũ cũng giải đúng. Việc chọn độ mạnh gợi ý nay dùng `log2` của máy, nên máy có thư viện toán khác có thể cho archive lệch vài byte, vẫn giải đúng ở mọi nơi.

## Kiểm chứng

| Việc | Kết quả |
|---|---|
| Khôi phục | cả 30 bảng, và tập C, đúng từng bit |
| Bộ test | 125 test đạt, và đạt lần nữa dưới ASan và UBSan; `test-fuzz` đạt |
| So với bản trước trên 175 file thử, thường và `-x` | trùng từng byte, trừ một file ở chế độ thường |
| 935 bảng ngẫu nhiên, so với bản trước hai lần tăng tốc | 181 bảng khác byte, tổng cỡ +0,009%; bảng lệch nhất −7,2% và +6,9%; đều giải đúng, kể cả bằng bản cũ |
| Bản dựng và số luồng | gcc, clang, `-O0`, `-march=native`, tắt AVX2, 1–4 luồng: trùng nhau trên 11 bảng |
| ThreadSanitizer | nén 2 bảng 40 và 48 cột bằng 3–4 luồng: không cảnh báo |
| Archive bị phá | 325 cái, giải nhiều luồng: đều bị từ chối, không treo |
| Fuzz theo độ phủ | 4 phút cho mỗi bộ `roundtrip` và `block`: không lỗi |

Tốc độ là lần tốt nhất trong 9 lượt (B), 7 (A), 5 (C; 3 với bốn luồng) và 3 (12 bảng gốc), hai bản chạy xen kẽ trên cùng máy ảo 4 nhân. Một luồng tính theo thời gian CPU, bốn luồng theo đồng hồ. Máy ảo nhiễu: từng bảng có thể lệch 10–25% giữa hai lượt, nên hãy nhìn tỷ lệ của cả nhóm. Số tuyệt đối cao hơn báo cáo trước vì máy ảo lúc này nhanh hơn, không phải vì mã.
