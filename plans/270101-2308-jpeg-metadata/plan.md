# JPEG: nén dữ liệu kèm theo ảnh

Ngày 01/01/2027. Nhánh `jpeg-metadata`. Trạng thái: xong, chưa commit. Kết quả: [báo cáo](../reports/benchmark-270101-2357-drea-jpeg-metadata-report.md).

## Vấn đề

Ảnh JPEG mang theo vài thứ ngoài điểm ảnh: **hồ sơ màu** (ICC, bảng số nói mỗi mã màu in ra thành màu gì), ghi chú của máy ảnh (EXIF), ghi chú của Photoshop (8BIM) và ghi chú dạng XML (XMP). drea coi tất cả là văn bản. Báo cáo so với paq8px (`../reports/benchmark-270101-2205-drea-jpeg-paq8px-report.md`) cho thấy khoảng 29% phần thua ở 25 ảnh Office kém nhất đến từ đây.

Nén riêng từng loại (drea `-x` so với paq8px `-8`): hồ sơ màu kém 79% và 50% ở hai hồ sơ in, 172% ở hồ sơ sRGB; XMP, 8BIM, EXIF chỉ kém 2–20%.

## Cách làm

1. **Bảng số trong hồ sơ màu** (`src/codec_icc.c`). Hồ sơ tự khai chỗ nào là bảng, bảng mấy chiều. Mỗi số được đoán từ các ô kề nó theo mọi chiều, các kênh vừa đọc và bảng cùng dạng ngay trước, rồi chỉ ghi phần đoán sai. Trong archive là một loại mảnh mới, `P_TABLE`, tự mang kích thước nên bộ giải nén không cần đọc hồ sơ.
2. **Hồ sơ bị cắt khúc** (`P_ICC`). JPEG cắt hồ sơ dài hơn 65.519 byte thành nhiều đoạn; ghép lại rồi mới mổ, như đã làm với IDAT của PNG.
3. **Từ điển mẫu** (`src/meta_dict.h`, cờ `META`) cho các dòng khai báo mà phần mềm nào cũng chép, và hai bộ bảng mã Huffman của Photoshop. Đoạn đầu hồ sơ sRGB của HP đã bị bỏ: giấy phép của HP chỉ cho phân phối nguyên file, và bỏ nó chỉ làm ảnh to thêm 0,02–0,09%.

Archive cũ đọc như cũ. File không có JPEG và không có hồ sơ màu phải cho ra đúng archive cũ. (Ban đầu viết "không có phần kèm theo"; đổi vì từ điển có lợi cho cả phần đầu của ảnh thường.) Bản drea cũ gặp archive mới thì báo lỗi, như lần thêm GIF.

## Kết quả thử (`spikes/icc-tables-spike.c`)

| Hồ sơ | Hiện nay | Khai đúng độ dài hàng | Đoán theo lưới | paq8px |
|---|---:|---:|---:|---:|
| In, 557.168 byte | 182.206 | 128.479 | 85.169 | 101.755 |
| In, 654.352 byte | 231.681 | 188.510 | 113.608 | 154.051 |
| sRGB, 3.144 byte | 1.635 | 1.662 | 566 | 614 |

Cột "đoán theo lưới" gồm cả phần chữ. Ba hồ sơ này đã dùng để chỉnh tham số, nên không dùng để khẳng định.

## Mốc, đặt trước khi đo

- **Tập giữ riêng**: các hồ sơ màu khác có sẵn trên máy, chưa từng dùng để chỉnh. Mốc: mỗi hồ sơ in nhỏ hơn cả drea cũ lẫn paq8px.
- **204 ảnh của báo cáo trước**: tổng mỗi nhóm nhỏ hơn trước; không ảnh nào to lên quá 16 byte; khoảng cách ở nhóm Office từ +9,0% xuống còn không quá +7%.
- **Tốc độ**: một hồ sơ 654 KB mất thêm không quá 3 giây mỗi chiều.
- **An toàn**: mọi phép thử cũ giữ nguyên; archive hỏng bị từ chối, không treo.

## Các bước

- [x] Đo và thử
- [x] Phép thử trước, thấy đỏ
- [x] `codec_icc`, `P_TABLE`, `P_ICC`
- [x] Từ điển mẫu
- [x] Toàn bộ phép thử, chạy dò lỗi, rà mã
- [x] Đo lại, báo cáo, tài liệu

## Không làm

Hồ sơ đời 4 dùng thẻ `mAB `/`mBA ` (không có trong 204 ảnh), và mô hình điểm ảnh: việc sau.
