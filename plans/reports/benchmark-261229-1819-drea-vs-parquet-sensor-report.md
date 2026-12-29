# drea so với Parquet trên số đo cảm biến thật

Ngày 29/12/2026 · Apple M5 Pro, 18 luồng · pyarrow 27.0.0 · mã đo nằm ngoài kho

**Kết luận: drea nhỏ hơn rõ rệt, Parquet đọc nhanh hơn rõ rệt.** Cùng dữ liệu, Parquet chiếm chỗ gấp 1,5–2,1 lần. Nhưng khi lấy một đoạn ngắn, Parquet xong sớm hơn drea khoảng 20 lần, và chỉ cần một cột thì Parquet còn đọc ít byte hơn. drea hợp với kho lưu lâu, ít mở, nằm sau đường truyền chậm; không hợp để thay cơ sở dữ liệu phân tích.

## Từ dùng trong báo cáo

- **Parquet:** định dạng file bảng phổ biến, lưu theo cột, đọc được từng phần.
- **Nhóm hàng:** đơn vị Parquet cắt bảng theo chiều dọc; muốn đọc một hàng phải đọc cả nhóm.
- **Khối:** đơn vị tương tự của drea. Ở bảng dùng đo tốc độ là 54.471 hàng.
- **Parquet phổ thông:** nén zstd mức 3, nhóm 1.048.576 hàng, mọi thứ khác để mặc định.
- **Parquet tinh chỉnh:** mỗi cột thử mọi cách ghi rồi giữ cách nhỏ nhất, zstd mức 19. Số thập phân được đổi thành số nguyên khi đổi lại đúng từng bit.

## Dung lượng, 12 bảng, 398.299.824 byte

| Cách ghi | Byte | Giảm | So với drea |
|---|---:|---:|---:|
| Parquet phổ thông | 55.449.841 | 86,08% | gấp 2,09 |
| Parquet, zstd 19 | 52.397.469 | 86,84% | gấp 1,97 |
| Parquet tinh chỉnh, nhóm 1.048.576 hàng | 40.282.926 | 89,89% | gấp 1,52 |
| **drea** | **26.550.864** | **93,33%** | 1 |
| drea `-x` | 23.699.906 | 94,05% | 0,89 |

drea thường nhỏ hơn mọi cấu hình Parquet ở cả 12 bảng. Chênh lệch ít nhất là bảng cột đo gió 20 Hz: 6.519.869 so với 6.897.389 byte.

## Lấy từng đoạn

Tải trọng turbine gió, 20 lần mỗi giây trong một ngày: 1.728.001 hàng × 77 cột. Cả bảng: drea 42.303.443 byte, Parquet tinh chỉnh 76.459.328, Parquet phổ thông 113.897.285. Mỗi số là số giữa của 7 vị trí trong file. Byte đọc gồm cả phần mục lục.

| Lấy | Cách ghi | Đọc | Thời gian |
|---|---|---:|---:|
| 1 phút, mọi cột | **drea** | **1,38 MB** | 64 ms |
| | Parquet tinh chỉnh, nhóm 65.536 | 3,41 MB | 3,0 ms |
| | Parquet tinh chỉnh, nhóm 8.192 | 2,20 MB | 6,7 ms |
| | Parquet phổ thông | 56,78 MB | 17 ms |
| 1 giờ, mọi cột | **drea** | **2,63 MB** | 87 ms |
| | Parquet tinh chỉnh, nhóm 65.536 | 5,84 MB | 6,1 ms |
| 1 phút, một cột | drea | 1,38 MB | 60 ms |
| | **Parquet tinh chỉnh, nhóm 65.536** | **0,26 MB** | 1,0 ms |

drea chậm vì phải giải cả khối 33,5 MB cho dù chỉ cần một cột hay một phút.

**Đường truyền chậm tới đâu thì drea thắng?** Lấy số byte tiết kiệm chia cho thời gian giải thêm: với một phút mọi cột, drea đến trước khi đường truyền dưới khoảng 33 MB/s (so với nhóm 65.536) hoặc 14 MB/s (so với nhóm 8.192). Đây là phép tính, chưa đo qua mạng.

## Cách đo và chỗ yếu

- 12 file của `bench/sensor-corpus.json`, SHA-256 khớp cả 12. Mọi kết quả được đối chiếu từng bit, gồm cả các đoạn lấy ra.
- Lần đo đầu cho Parquet tinh chỉnh 187 MB vì chọn cách ghi theo 200.000 hàng đầu. Số đó bị bỏ; bảng trên chọn theo toàn bộ cột.
- Thời gian của drea gồm khởi động chương trình, ghi và đọc file tạm; của Parquet thì không, vì chạy ngay trong Python. Một lệnh hay thư viện drea thật sẽ nhanh hơn số trên, nhưng chưa biết bao nhiêu.
- Lúc bắt đầu đo từng đoạn, máy còn bận từ lượt đo trước (tải 15,9), nên thời gian chỉ nên đọc theo bậc độ lớn.
- Lúc đo, drea chưa có lệnh lấy từng đoạn. Script chép khối cần thiết và mượn mã kiểm lỗi từ file gốc, như ở [bản phác thảo](design-261229-1805-sensor-archive-range-read-report.md).
- drea lưu số thực 64 bit theo hàng, không giữ tên cột và kiểu dữ liệu; Parquet có giữ.

## Đo lại bằng lệnh `cut` thật

Cùng bảng turbine, mọi cột, số giữa của 21 lần (7 vị trí, mỗi nơi 3 lần), đúng từng byte so với bản giải cả file:

| Lấy | Đọc | 18 luồng | 1 luồng |
|---|---:|---:|---:|
| 1 phút | 1.380.820 byte | 49 ms | 107 ms |
| 1 giờ | 2.632.228 byte | 63 ms | 214 ms |
| cả bảng, bằng `d` | 42.303.443 byte | 950 ms | chưa đo |

`index` mất 0,86 giây và ghi 160 byte. Lệnh thật nhanh hơn script một chút, nhưng vẫn chậm hơn Parquet khoảng 10–16 lần; kết luận không đổi.

## Chưa kiểm

- TimescaleDB, ClickHouse, và đọc qua mạng thật.
- Pcodec có hỗ trợ đọc từng phần hay không. Trên cùng 12 bảng, README ghi Pcodec giảm 90,93%, nên nó là đối thủ gần drea hơn Parquet.
- Nhu cầu của người dùng.
