# `drea` so với paq8px và precomp trên file Office và PNG

Ngày: 2026-12-30. Phần "Cách đo" và "Mốc" được viết trước khi chạy trên bộ giữ riêng.

## Câu hỏi

`drea` có nén file Office và PNG nhỏ hơn hai công cụ mạnh nhất chưa từng so không, và nếu không thì có nhanh hơn đủ nhiều không?

- **paq8px** v218: bộ nén thử nghiệm, nổi tiếng nén rất nhỏ và rất chậm.
- **precomp** v0.4.7: mở lớp nén có sẵn trong file (zip, PNG) ra để bộ nén khác làm tiếp. Bản 0.4.7 dùng preflate nên mở được cả file do bộ nén lạ tạo ra.

## Cách đo

- Bộ file: đúng 84 file Office, 87 PNG và 55 PNG phụ `drea` từng giữ riêng, kiểm bằng SHA-256.
- Đối thủ chính trên Office: precomp mở file, rồi paq8px `-8T` nén. Cấu hình chọn trên file **không** thuộc bộ giữ riêng.
- Đối thủ chính trên PNG: từng file lấy kết quả **nhỏ nhất** giữa paq8px `-8` chạy một mình và precomp ghép paq8px.
- `drea -k zip` để mặc định, một luồng.
- **Phép thử công bằng:** `drea` mang sẵn khuôn mẫu Office 18–30 KB. Đo thêm trường hợp đưa đúng khuôn đó cho paq8px.
- Thời gian đo riêng, mỗi lần một file, trên một nhóm nhỏ.

## Mốc

| Kết quả | Điều kiện, trên cả bộ Office và bộ 87 PNG |
|---|---|
| Thắng | tổng của `drea` nhỏ hơn đối thủ chính |
| Ngang | tổng lớn hơn không quá 3%, và nhanh hơn ít nhất 3 lần |
| Thua | còn lại: thôi chuyện bài báo |

Chỉ được nói "mô hình của `drea` tốt hơn" nếu nó vẫn thắng khi paq8px có cùng khuôn mẫu.

**Thêm sau khi thấy số tạm:** paq8px không mở được nhiều PNG trong bộ mẫu. Vì vậy có thêm phép thử "mở hộ": đóng lại từng ảnh bằng zlib chuẩn để paq8px dùng được mô hình ảnh, không tính chi phí khôi phục lớp nén gốc cho nó. Phép thử này không thay đổi mốc.

---

## Kết luận

**`drea` thắng theo mốc đã đặt, trên cả Office và PNG. Nhưng nó không có mô hình nén tốt hơn.** Nó thắng nhờ biết sẵn khuôn mẫu Office và mở được những file paq8px không mở được, với tốc độ nén nhanh hơn 44 đến gần 900 lần.

| Bộ | Gốc (byte) | `drea` | Đối thủ chính | `drea` nhỏ hơn | Số file `drea` thắng |
|---|---:|---:|---:|---:|---:|
| Office, 84 file | 16.752.069 | **6.364.232** | 6.869.672 | **7,4%** | 58 |
| PNG chính, 87 ảnh | 5.548.314 | **2.779.976** | 3.198.010 | **13,1%** | 63 |
| PNG phụ, 55 ảnh | 3.703.096 | **1.628.723** | 2.217.625 | **26,6%** | 44 |

precomp chạy một mình (nén LZMA2 có sẵn) kém xa: 9.162.684, 4.909.904 và 3.137.736 byte.

## Vì sao không được nói "mô hình tốt hơn"

### Office: lợi thế là khuôn mẫu

| Phép so | `drea` so với đối thủ |
|---|---:|
| So thẳng, đủ 84 file | nhỏ hơn 7,4% |
| So thẳng, ráp tay `KEY02.pptx` cho đối thủ | nhỏ hơn 1,2–2,4% |
| Đối thủ có cùng khuôn mẫu, ráp tay `KEY02.pptx` | **to hơn 0,4–1,7%** |

- **Phần lớn khoảng cách 7,4% đến từ một file.** Trong `KEY02.pptx`, paq8px không nhận ra tấm JPEG 1,5 MB, dù chạy thẳng hay qua precomp. Đó là hạn chế thật của nó, nhưng không nên lấy làm thành tích. "Ráp tay" nghĩa là nén riêng từng ảnh rồi cộng lại; khoảng 1,2–2,4% là tuỳ có tính phần ảnh PNG cho đối thủ hay không.
- **Khuôn mẫu quyết định ở file nhỏ.** Với 55 file dưới 50 KB, `drea` nhỏ hơn 11,9%; khi paq8px có cùng khuôn thì `drea` to hơn 11,3%.
- **Excel là chỗ yếu:** 28 file xlsx, `drea` to hơn 9,5% ngay cả khi so thẳng.
- Với 11 file bung ra trên 2 MB, phần lợi của khuôn được ước theo hướng có lợi nhất cho paq8px, không chạy thật.

### PNG: lợi thế là mở được file

| Phép so | PNG chính | PNG phụ |
|---|---:|---:|
| Công cụ sẵn có, file thật | nhỏ hơn 13,1% | nhỏ hơn 26,6% |
| Mở hộ paq8px, cộng chi phí khôi phục | to hơn 4,6% | nhỏ hơn 10,5% |
| Mở hộ, không tính chi phí khôi phục | to hơn 16,6% | to hơn 0,8% |

- paq8px chỉ tự mở được 38 trên 142 ảnh, vì phần lớn đã qua công cụ tối ưu PNG. precomp mở được hết, nhưng khi đó paq8px không còn biết đó là ảnh.
- Dòng giữa cộng hai phần đo riêng; **chưa có công cụ nào làm sẵn như vậy**.
- Dòng cuối cho thấy phần đoán điểm ảnh của paq8px mạnh hơn.

## Tốc độ và bộ nhớ

Mỗi lần một file, chọn theo thứ hạng cỡ file. Máy còn chạy `KEY02.pptx` ở hai nhân khác trong phần lớn thời gian đo.

| File | Cỡ (byte) | `drea` nén / giải | Đối thủ nén / giải | Nén nhanh hơn | Bộ nhớ `drea` | Bộ nhớ đối thủ |
|---|---:|---:|---:|---:|---:|---:|
| truncated62886.docx | 19.785 | 0,15 / 0,14 giây | 15,4 / 15,5 giây | 103 lần | 19 MB | 2,1 GB |
| SampleShow.pptx | 39.083 | 0,20 / 0,20 giây | 17,6 / 17,8 giây | 88 lần | 53 MB | 2,6 GB |
| ececapstonespring2012.pptx | 178.541 | 1,04 / 1,00 giây | 923,2 / 961,3 giây | 888 lần | 185 MB | 2,4 GB |
| bug59273.potx | 617.839 | 3,07 / 3,21 giây | 341,7 / 402,5 giây | 111 lần | 252 MB | 2,5 GB |
| gnome-01.png | 3.834 | 0,05 / 0,05 giây | 5,2 / 5,0 giây | 105 lần | 17 MB | 1,8 GB |
| pokerth-05.png | 28.305 | 0,37 / 0,36 giây | 39,9 / 40,0 giây | 108 lần | 114 MB | 2,3 GB |
| plasma-05.png | 76.872 | 0,68 / 0,77 giây | 30,1 / 32,8 giây | 44 lần | 144 MB | 2,1 GB |
| marble-06.png | 189.355 | 1,22 / 1,24 giây | 100,1 / 83,1 giây | 82 lần | 165 MB | 2,3 GB |

Mọi file trong bảng này khôi phục đúng từng byte ở cả hai bên. `drea` khôi phục đúng cả 226 file. Bước mở của precomp cũng khôi phục đúng cả 226 file; riêng bước giải nén paq8px chỉ kiểm trên các file ở bảng này.

## Chỗ `drea` nên cải thiện

| File | `drea` | Đối thủ | Lý do |
|---|---:|---:|---|
| `issue_51265_2.docx` | 401.998 | 247.386 | gần như cả file là một ảnh GIF; `drea` chưa mở được GIF |
| `bug62181.xlsx` | 108.865 | 70.789 | chưa tìm hiểu |
| `57181.xlsm` | 65.760 | 41.746 | chưa tìm hiểu |
| `65016.xlsx` | 30.846 | 15.465 | chưa tìm hiểu |

## Sửa trong lúc đo

- Mã paq8px và precomp chỉ được sửa để biên dịch trên máy Mac: bỏ hai cờ của gcc, chỉ rõ hàm `min`, thêm khai báo `assert`.
- precomp ghi file tạm vào thư mục đang đứng nên chạy song song bị giẫm nhau. Mỗi lượt đo thật có thư mục riêng.
- Phép đo bị ngắt một lần khi phiên làm việc khởi động lại, và máy ngủ khoảng 90 phút. Cỡ file không bị ảnh hưởng.
- Phép ráp tay `KEY02.pptx` được thêm sau khi thấy kết quả, vì precomp chạy một mình lại thắng bản ghép ở file đó.

## Giới hạn

- Mỗi loại chỉ có một nguồn chính: Office từ Apache POI, PNG từ các gói Ubuntu và PyPI. Đây là file gửi kèm báo lỗi và ảnh giao diện, chưa chắc giống file của người dùng thường.
- paq8px chạy ở mức `-8`, không bật mạng LSTM; trên 5 file Office thử, LSTM chỉ giúp thêm 0,1% nhưng chậm gần 3 lần.
- 15 ảnh chụp lớn không được đo.
- Chưa so với các bộ nén khác cùng nhóm như cmix hay EMMA.

Số từng file: [CSV](benchmark-261230-drea-vs-paq8px-precomp.csv).
