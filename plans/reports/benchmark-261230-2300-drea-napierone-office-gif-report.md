# `drea` trên file Office và GIF từ một nguồn khác

Ngày 30/12/2026, chip Apple, macOS. Phần "Câu hỏi", "Cách đo" và "Mốc" viết **trước** khi tải và đo.

## Câu hỏi

[Lần vá Excel và GIF](benchmark-261230-1945-drea-excel-gif-report.md) chỉ đo trên file của một dự án, Apache POI, và chính bộ đó đã chỉ ra chỗ cần vá. Kết quả có giữ được trên file từ nơi khác không?

## Cách đo

- **Nguồn:** NapierOne, bộ file thật do Đại học Edinburgh Napier gom. Lấy trọn gói `DOCX-tiny`, `XLSX-tiny`, `GIF-tiny`, và mọi file dưới 1.000.000 byte trong `PPTX-tiny`.
- **Loại ra:** file trùng nhau từng byte, và file không đúng loại ghi trong tên.
- **Bản cũ và bản mới:** `drea` ngay trước và ngay sau lần vá, `-k zip`, một luồng, trên mọi file. File nào cũng giải lại và so từng byte.
- **Đối thủ:** paq8px `-8T`, chạy sau precomp, trên một phần nhỏ vì rất chậm. Phần đó chọn theo số thứ tự trong gói và theo cỡ, trước khi nén bất kỳ file nào.
- Không chỉnh mã theo bộ này. Kết quả xấu cũng ghi.

## Mốc

| Việc | Giữ được khi |
|---|---|
| Excel, so với bản cũ | tổng nhỏ hơn ít nhất 4%, không file nào lớn thêm quá 1% |
| Word và PowerPoint, so với bản cũ | tổng không lớn thêm |
| GIF, so với file gốc | tổng nhỏ hơn ít nhất 20%, và mở được ít nhất 90% số file |
| Excel, so với đối thủ | tổng không lớn hơn |
| An toàn | mọi file khôi phục đúng từng byte |

---

## Kết luận

**Phần vá giữ được trên nguồn mới, đạt cả năm mốc.** Excel nhỏ hơn bản cũ 18,0%, GIF 42,1%, và cả 330 file khôi phục đúng từng byte. So với paq8px, `drea` nhỏ hơn trên tổng của Excel, Word và PowerPoint, nhưng **thua ở GIF** và thua rõ ở ảnh JPEG nằm trong file Office.

### So với bản cũ, mọi file

| Loại | Số file | File gốc (byte) | Bản cũ | Bản mới | Mới so với cũ | File ở giữa bảng |
|---|---:|---:|---:|---:|---:|---:|
| Excel | 100 | 39.052.728 | 6.483.038 | **5.316.295** | −18,0% | −13,6% |
| GIF | 100 | 65.255.783 | 62.669.032 | **36.287.943** | −42,1% | −41,6% |
| Word | 100 | 37.814.862 | 19.632.871 | **19.479.237** | −0,8% | −7,7% |
| PowerPoint | 30 | 11.397.943 | 4.686.706 | **4.658.313** | −0,6% | −0,7% |

Không file Excel hay GIF nào lớn thêm. Ba file Word và hai file PowerPoint lớn thêm, nhiều nhất 0,4%. Thời gian nén và giải Office không đổi. Bộ GIF tốn thêm khoảng 23% thời gian CPU, vì trước đây ảnh không được mở ra.

### So với paq8px, trên phần đã chọn trước

| Loại | Số file | paq8px | Bản mới | `drea` so với paq8px | `drea` nhỏ hơn ở |
|---|---:|---:|---:|---:|---:|
| Excel | 78 | 3.124.202 | **1.496.072** | −52,1% | 71 file |
| Excel, chỉ tính một trong năm bảng gần trùng | 74 | 1.377.667 | **849.142** | −38,4% | 67 file |
| Word | 87 | 3.443.577 | **3.376.854** | −1,9% | 73 file |
| PowerPoint | 29 | 4.390.344 | **4.126.726** | −6,0% | 17 file |
| GIF | 15 | **5.334.906** | 5.652.367 | +6,0% | 0 ảnh |

Trên cùng những file này, paq8px tốn 60.759 giây CPU chỉ để nén, `drea` 306 giây.

### Các mốc

| Mốc | Kết quả |
|---|---|
| Excel nhỏ hơn bản cũ ít nhất 4%, không file nào lớn thêm quá 1% | đạt |
| Word và PowerPoint, tổng không lớn thêm | đạt |
| GIF nhỏ hơn file gốc ít nhất 20%, mở được ít nhất 90% | đạt: nhỏ hơn 44,4%; cả 100 ảnh đều nhỏ hơn bản cũ trên 20% |
| Excel, tổng không lớn hơn paq8px | đạt |
| Khôi phục đúng mọi file | đạt |

## Đọc con số này thế nào cho đúng

- **Con số Excel nên trích là 38%, không phải 52%.** Năm bảng tính lớn (`0002` tới `0006`) gần như cùng một file: 88–99% chuỗi chữ của bốn file sau trùng với file đầu. Bỏ cả năm thì `drea` nhỏ hơn 27,4%.
- **Lợi thế Excel phần lớn có từ trước lần vá.** Bản cũ đã nhỏ hơn paq8px 29,8% trên 74 file đó. Trên bộ Apache POI thì ngược lại, bản cũ lớn hơn 9,5%. Hai nguồn khác nhau nhiều, nên không nên lấy số của một nguồn làm số chung.
- **`drea` biết sẵn khuôn mẫu Office, paq8px thì không.** Lần này chưa đo trường hợp cho paq8px cùng khuôn mẫu. Trên bộ POI, cho cùng khuôn thì paq8px hơn. Vì vậy vẫn không được nói "mô hình của `drea` tốt hơn".
- **Phần so với paq8px nghiêng về file vừa và nhỏ.** Đó là những file bung ra không quá 2 MB, cộng năm bảng tính lớn. File Word lớn, nơi `drea` giảm được ít nhất, không có số của đối thủ.
- **Thiếu hai file Word.** `0007` và `0008` cùng chứa một ảnh PNG bung ra 43 MB; tôi dừng paq8px sau hơn 40 phút. `drea` nén mỗi file trong khoảng 4 giây.

## Chỗ yếu mới thấy: ảnh JPEG

Các file Word và PowerPoint thua nhiều nhất đều chứa nhiều ảnh JPEG. Tôi lấy tối đa ba ảnh lớn nhất từ mỗi file trong năm file thua, được 13 ảnh, rồi nén riêng: `drea` 1.513.490 byte, paq8px 1.272.686 byte. `drea` lớn hơn 18,9%, và thua ở cả 13 ảnh (từ 9,6% tới 43,8%).

Đây là mẫu chọn từ file thua nên không đại diện cho JPEG nói chung. Nhưng README hiện chỉ so JPEG với Lepton, một bộ nén nhanh; paq8px mới là đối thủ mạnh hơn về cỡ.

## Chưa kiểm

- paq8px với cùng khuôn mẫu Office, trên nguồn này.
- PowerPoint trên 1 MB.
- JPEG trên một bộ ảnh không chọn theo kết quả.

## Câu hỏi còn mở

- Mô hình JPEG của `drea` thiếu gì so với paq8px? Mã paq8px theo giấy phép GPL nên không được chép; chỉ được đo từ bên ngoài và tự tìm cách.

## Nguồn dữ liệu

NapierOne: S. R. Davies, R. Macfarlane, W. J. Buchanan, Đại học Edinburgh Napier ([bài báo](https://doi.org/10.48550/arXiv.2201.08154), [kho dữ liệu](https://registry.opendata.aws/napierone/)). File mẫu không nằm trong repo này. Ba gói tải trọn khớp tổng kiểm được công bố.

Số từng file: [benchmark-261230-drea-napierone.csv](benchmark-261230-drea-napierone.csv).
