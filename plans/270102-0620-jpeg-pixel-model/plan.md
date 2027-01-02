# JPEG: đoán điểm ảnh tốt hơn

Ngày 02/01/2027. Nhánh `jpeg-pixels`. Trạng thái: xong. Kết quả: [báo cáo](../reports/benchmark-270102-0655-drea-jpeg-pixels-report.md).

## Vấn đề

JPEG cắt ảnh thành các khối 8×8 điểm và lưu mỗi khối bằng 64 **hệ số** (độ mạnh của từng kiểu gợn sóng trong khối). Sau khi đã nén tốt dữ liệu kèm theo ảnh ([kế hoạch trước](../270101-2308-jpeg-metadata/plan.md)), `drea` vẫn lớn hơn paq8px 3,35% ở 54 ảnh Scratch và 6,93% ở 129 ảnh lấy từ file Office. Gần hết phần thua nằm ở các hệ số này.

## Cách làm

Mô hình mới nằm trong `src/codec_jpg2.c`. So với mô hình cũ, nó thêm năm thứ:

1. **Nhớ thứ tự, không chỉ nhớ tỉ lệ.** Mỗi ngữ cảnh ghi thêm gần đây ra bao nhiêu số 0, bao nhiêu số 1, rồi học xem sau mỗi kiểu lịch sử thì thường tới gì.
2. **Nhớ khối đã gặp.** Khối mở đầu giống một khối trước đó thì giá trị tiếp theo được chờ đợi ở đây.
3. **Tìm chỗ giống.** Tìm trong vùng 48×40 điểm quanh khối xem chỗ nào có viền giống viền khối này, rồi dùng phần bên trong chỗ đó làm gợi ý.
4. **Đoán cả các bit thấp** của hệ số lớn. Trước đây chúng được ghi thẳng.
5. **Hai phép khớp tuyến tính** thay vì một: một cái học nhanh, một cái quên chậm. Lợi chủ yếu ở dấu cộng trừ.

Archive cũ đọc như cũ: `src/codec_jpg.c` được giữ lại chỉ để đọc. Archive mới dùng loại mảnh mới `P_JPEG2`; bản drea cũ gặp nó thì báo lỗi, như lần thêm GIF và hồ sơ màu.

## Đo thử

96 ảnh JPEG có sẵn trong hệ điều hành và ứng dụng trên máy, 5.564.824 byte, không trùng với 204 ảnh kiểm tra. Mọi tham số chỉnh trên 96 ảnh này. Số dưới đây là phần hệ số.

| Thêm dần | So với mô hình cũ |
|---|---:|
| Bảng lớn hơn, học nhanh hơn lúc đầu | −1,34% |
| Lịch sử | −2,30% |
| Bit thấp, bản đầu | −2,44% |
| Khối đã gặp, và chuỗi giá trị vừa qua | −3,20% |
| Chỗ giống (64×48 điểm), bit thấp nhớ từng giá trị | −4,20% |
| Phép khớp thứ hai | −4,36% |
| Bản chọn, sau khi bỏ bớt để nhanh hơn | −4,20% |

Đã thử mà không đáng: thêm ngữ cảnh cùng loại cũ (−0,1%), tầng trộn cuối thứ hai (−0,02%), mã hoá hai cạnh trước phần trong (chọn cách tốt hơn cho từng ảnh cũng chỉ −0,15%), học sẵn từ ảnh khác (−0,9 tới −1,4% so với mô hình cũ, nhưng phải kèm một bảng lớn).

## Mốc

Đặt trước khi đo bản chọn. Các bản thử trung gian đã được xem trên 204 ảnh này, nên đây không phải phép thử mù.

| Mốc | Trước |
|---|---:|
| Scratch: lớn hơn đối thủ tốt nhất không quá 2,0% | 3,35% |
| endless-sky, 10 ảnh thường: không quá 1,1% | 2,02% |
| Office, 129 ảnh thường: không quá 4,5% | 6,93% |
| Không ảnh nào to lên quá 0,5% và 64 byte | |
| Thời gian không quá 3 lần | |
| Archive cũ giải ra đúng từng byte | |

## Các bước

- [x] Đo phần thua, thử cải tiến ngoài repo
- [x] Phép thử trước, thấy đỏ
- [x] `codec_jpg2`, `P_JPEG2`, tách `jpg_dct`
- [x] Toàn bộ phép thử, bộ bắt lỗi bộ nhớ, làm hỏng dữ liệu, rà mã
- [x] Đo lại, báo cáo, tài liệu
