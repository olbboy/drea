# `ts` nhận đúng số cột khi các cột cùng loại nằm cạnh nhau

Ngày: 2026-12-27. Số từng bảng: [CSV](benchmark-261227-ts-columns.csv). Sửa điểm yếu nêu ở [báo cáo trước](benchmark-261227-0400-pied-piper-ts-speed-3-report.md).

## Kết quả

Đo 66 bảng và cột đơn thật: **9 bảng nhỏ đi 3,7–22,7%, không bảng nào to ra, 57 bảng giữ nguyên cỡ.** Đổi lại, chín bảng đó nén và giải chậm hơn.

| Bảng được sửa | Số cột, trước → nay | Cỡ, byte | Nén, 1 luồng, MB/s | Giải, 1 luồng, MB/s |
|---|---:|---:|---:|---:|
| chuoi-dc-25: 25 chuỗi pin mặt trời | 1 → 25 | 2.647.954 → 2.046.896 (**−22,7%**) | 106 → 55 | 148 → 89 |
| tram-khi-ap: khí áp 38 sân bay | 1 → 38 | 127.488 → 102.088 (**−19,9%**) | 55 → 8 | 93 → 74 |
| chuoi-dc-30 | 1 → 30 | 1.808.026 → 1.541.557 (**−14,7%**) | 94 → 57 | 180 → 98 |
| chuoi-dc-40 | 1 → 40 | 2.217.275 → 1.947.783 (**−12,2%**) | 103 → 52 | 160 → 81 |
| duc-temp: nhiệt độ 28 trạm | 1 → 28 | 55.151 → 49.104 (**−11,0%**) | 16 → 5 | 73 → 64 |
| tram-gio: gió 38 sân bay | 1 → 38 | 122.539 → 114.450 (**−6,6%**) | 55 → 9 | 93 → 78 |
| duc-wdsp: gió 28 trạm | 1 → 28 | 51.329 → 48.322 (**−5,9%**) | 16 → 5 | 73 → 64 |
| nhat-wdsp: gió 31 trạm | 1 → 31 | 59.530 → 56.578 (**−5,0%**) | 20 → 7 | 76 → 68 |
| nha-may-ac-48 | 1 → 6 (thật ra 48) | 1.961.710 → 1.889.949 (**−3,7%**) | 49 → 27 | 80 → 69 |

- **Chậm đi vì nay mới thật sự nén theo cột**, có đoán chéo cột. Với bốn luồng, giải chậm hơn tới 3,3 lần (chuoi-dc-40: 447 → 135 MB/s).
- **RAM của ba bảng lớn tăng:** bốn luồng 18–30 → 115–138 MB.
- **Bảng không đổi số cột thì tốc độ cũng không đổi**, trong sai số đo: 12 bảng gốc ×0,98, tập A ×1,00, tập B ×0,98. Cột đơn có chu kỳ ngày tốn thêm khoảng 6–10 ms mỗi file, nên cột ngắn 80 KB – 1 MB chậm đi tới 40%.

## Đo có công bằng không

| Tập | Dùng để chỉnh? | `main` nhận sót | Nay sửa được |
|---|---|---:|---:|
| A (9), C (6) | có | 2 bảng, đều ở C | 2 |
| D (6): 3 bảng trạm Mỹ, 3 bảng PVDAQ | một phần: khí áp và gió dẫn tới cách nhận thứ hai | 3 | 3 |
| E (12): 7 bảng và 5 cột đơn | cỡ file thì không; tốc độ thì có | 1 | 1 |
| F (12): trạm ở Nhật, Úc, Đức | chế độ thường thì không; `-x` thì có | 3 | 3 |
| G (12 bảng gốc), B (9) | không | 0 | không đổi byte nào |

"Nhận sót" ở đây là các bảng được sửa trong bảng trên. **Chỉ tính 19 bảng của E và F, tức chưa hề thấy khi viết luật chọn cột: 4 bảng nhỏ đi, 15 bảng giữ nguyên.** Nguồn: NOAA GSOD, NOAA GHCN và PVDAQ, đều là dữ liệu mở.

## Đã làm gì

1. **Khi so "một cột" với "nhiều cột", nay tính cả phần các cột giúp nhau.** Trước đây bỏ phần đó, nên 25 chuỗi pin gần như giống hệt nhau trông không đáng tách. Phép thử này chỉ chạy khi cách cũ nói "một cột", nên bảng vốn đã nhận đúng không chậm đi.
2. **Nhận ra độ dài hàng ngay cả khi số bên cạnh gần như số ở hàng trên.** Số cách 38 vị trí giống hơn số cách 37 hay 39, và 76, 114 cũng vậy. Trước đây bảng như thế bị loại từ vòng đầu.
3. **Với `-x`, nếu hai cách sát nhau thì nén thử cả hai** trên khoảng 65 nghìn số ở giữa file, hoặc cả file nếu nhỏ. Bộ trộn ngữ cảnh của `-x` tự thấy được nhiều thứ trong cột đơn, nên lựa chọn của chế độ thường có khi sai với nó. Không có bước này thì nha-may-ac-48 với `-x` to thêm 9,7%.

## Với `-x`

| Bảng | Trước → nay, byte | Thời gian nén |
|---|---:|---:|
| tram-khi-ap | 124.528 → 101.525 (−18,5%) | 4,9 → 3,2 giây |
| chuoi-dc-40 | 1.932.891 → 1.730.168 (−10,5%) | 134 → 154 |
| chuoi-dc-30 | 1.569.059 → 1.410.053 (−10,1%) | 123 → 131 |
| chuoi-dc-25 | 2.007.803 → 1.819.993 (−9,4%) | 148 → 153 |
| duc-temp | 53.399 → 49.049 (−8,1%) | 2,3 → 3,8 |
| tram-gio | 118.272 → 113.885 (−3,7%) | 4,5 → 7,3 |
| duc-wdsp | 49.799 → 48.229 (−3,2%) | 2,1 → 5,8 |
| nha-may-ac-48 | 1.074.866, giữ nguyên | 16,7 → 22,2 |
| nhat-wdsp | 55.195, giữ nguyên | 0,7 → 3,8 |

Hai bảng cuối mất thời gian nén thử mà không nhỏ đi.

## Còn lại

- **nha-may-ac-160** vẫn nhận 2 cột: 6.471.775 byte, nhận đúng 160 cột thì 6.273.023 (−3,1%). Muốn thấy điều đó phải nén thử thêm khoảng 120 ms mỗi file, và bảng sẽ nén chậm gấp đôi. Chưa làm.
- **bien-tan-cong-suat** nhận 2 cột, đúng 60 cột thì nhỏ hơn 2,1%. **my-mua** nhận 1 cột, đúng 30 cột thì nhỏ hơn 1,2%. **nha-may-ac-48** nhận 6 cột, đúng 48 cột thì nhỏ hơn thêm 0,6%.
- **hop-noi-rong, nha-may-dc-60 và dong-pha-a** cũng không được nhận đúng số cột, nhưng nhận đúng lại to hơn, nên giữ nguyên là phải.
- **Phát hiện thêm, chưa làm:** hop-noi-rong là số đếm của cảm biến nhân hệ số rồi làm tròn theo chữ số có nghĩa. `ts` không tìm ra lưới của cột dài kiểu này. Nén thử theo 16 mảnh ngắn, 40 cột, chỉ còn 1.102.396 byte so với 1.441.616 hiện nay (−24%).

## Tương thích

Định dạng không đổi, vì số cột vốn đã ghi trong archive. `pp` bản trước giải được archive mới trên cả 66 bảng, và bản mới giải được 21 archive cũ.

## Kiểm chứng

| Việc | Kết quả |
|---|---|
| Bộ test | 126 test đạt (thêm 1), và đạt lần nữa dưới ASan và UBSan; `test-fuzz` đạt |
| So với bản trước trên 174 file thử, thường và `-x` | trùng từng byte |
| 847 bảng ngẫu nhiên, chế độ thường | 3 bảng khác, đều nhỏ hơn (−8% đến −41%) |
| Bộ dò cột dưới ASan và UBSan | 1.760 bảng ngẫu nhiên, có NaN, vô cực và bit bất kỳ: không lỗi |
| Bản dựng và số luồng | gcc, clang, `-O0`, `-march=native`, tắt AVX2, 1–4 luồng: trùng nhau trên 17 bảng |
| ThreadSanitizer | nén và giải 5 bảng bằng 4 luồng: không cảnh báo |
| Fuzz theo độ phủ | 2,5 phút cho mỗi bộ `roundtrip` và `block`: không lỗi |

Tốc độ là lần tốt nhất trong 2–5 lượt, hai bản chạy xen kẽ trên cùng máy ảo 4 nhân, bỏ tự kiểm. Một luồng tính theo thời gian CPU, bốn luồng theo đồng hồ. Máy ảo nhiễu, từng bảng có thể lệch 10–25% giữa hai lượt. Thời gian `-x` là CPU của một lượt duy nhất.
