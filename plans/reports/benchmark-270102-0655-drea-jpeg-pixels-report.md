# JPEG: mô hình điểm ảnh mới

Ngày 02/01/2027. Nhánh `jpeg-pixels`, so với `main` @ `e5408be`. paq8px v218, tuỳ chọn `-8`.

## Kết luận

**Khoảng cách với đối thủ tốt nhất giảm gần một nửa, đổi lại chậm hơn 2,1 lần.** Ở 54 ảnh Scratch, `drea` từng lớn hơn đối thủ 3,35%, nay 1,70%. Ở 129 ảnh Office kiểu thường, từ 6,93% xuống 4,18%.

**`drea` vẫn thua ở phần lớn ảnh:** 51 trong 54 ảnh Scratch và 122 trong 129 ảnh Office kiểu thường. Ảnh kiểu tải dần (progressive) thì `drea` nhỏ hơn ở cả 11 ảnh.

Ví dụ, ảnh `room2.jpg` của Scratch trước nén còn 22.906 byte, nay 21.261.

Từ dùng trong báo cáo: JPEG cắt ảnh thành các **khối** 8×8 điểm và lưu mỗi khối bằng 64 **hệ số**, tức độ mạnh của từng kiểu gợn sóng trong khối.

## Đã làm gì

1. **Nhớ lịch sử gần đây.** Mô hình cũ chỉ nhớ tỉ lệ bit 0 và bit 1. Nay nó nhớ thêm gần đây ra bao nhiêu bit mỗi loại, rồi học xem sau mỗi kiểu lịch sử thường tới gì.
2. **Nhớ khối đã gặp.** Khối mở đầu giống một khối trước đó thì giá trị tiếp theo của khối cũ được dùng làm gợi ý.
3. **Tìm chỗ giống.** Trong vùng 48×40 điểm quanh khối, chỗ nào có viền giống viền khối này thì phần bên trong chỗ đó thành gợi ý.
4. **Đoán cả bit thấp** của hệ số lớn, trước đây ghi thẳng.
5. **Khớp giá trị hai lần**, một lần học nhanh và một lần quên chậm. Lợi chủ yếu ở dấu cộng trừ.

Mô hình mới nằm trong `src/codec_jpg2.c`. Mô hình cũ được giữ lại chỉ để đọc archive cũ.

## Số đo

Mọi file đều giải ra đúng từng byte.

### 204 ảnh kiểm tra, nén riêng từng ảnh

"Đối thủ tốt nhất" là paq8px, riêng ảnh kiểu tải dần có thêm packJPG. Số của đối thủ lấy từ lần đo trước.

| Nhóm | Gốc | Trước | Nay | So với trước | Đối thủ tốt nhất | Khoảng cách trước | Khoảng cách nay |
|---|---:|---:|---:|---:|---:|---:|---:|
| Scratch, 54 ảnh thường | 3.858.462 | 2.988.253 | 2.940.523 | −1,60% | 2.891.474 | +3,35% | +1,70% |
| endless-sky, 10 ảnh thường | 751.414 | 579.883 | 573.587 | −1,09% | 568.403 | +2,02% | +0,91% |
| endless-sky, 8 ảnh tải dần | 802.281 | 646.454 | 638.362 | −1,25% | 702.858 | −8,02% | −9,18% |
| Office, 129 ảnh thường | 15.589.010 | 10.414.018 | 10.145.938 | −2,57% | 9.739.258 | +6,93% | +4,18% |
| Office, 3 ảnh tải dần | 921.070 | 344.112 | 330.693 | −3,90% | 403.512 | −14,72% | −18,05% |

Không ảnh nào to lên. Phần còn thua nặng nhất là hình vẽ máy tính, ví dụ `school2.jpg` lớn hơn đối thủ 11,1%, và vài ảnh trong file Office, tới 18,6%.

### 381 ảnh khác có sẵn trên máy

Ảnh lấy từ hệ điều hành và ứng dụng, không trùng byte với ảnh dùng để chỉnh hay 204 ảnh trên. Chưa đo đối thủ ở nhóm này.

| | Gốc | Trước | Nay | So với trước |
|---|---:|---:|---:|---:|
| Cả nhóm | 40.849.479 | 28.290.007 | 26.945.628 | −4,75% |
| Bỏ ba ảnh lợi nhất | | | | −3,42% |

Trung vị là −3,50%. Có 11 ảnh to lên, nhiều nhất 207 byte trên 406.004 (0,05%).

### File Office nguyên vẹn

57 file NapierOne có ảnh JPEG từ 21.684.096 xuống 21.338.190 byte (−1,60%). 54 file nhỏ đi, 3 file giữ nguyên.

### Tốc độ và bộ nhớ

Đo 18 ảnh chọn ngẫu nhiên, mỗi ảnh bốn lần, xen kẽ hai bản, lấy lần nhanh nhất. Lúc đo máy đang chạy việc khác nên số tuyệt đối có thể chậm hơn thực tế; tỉ lệ giữa hai bản đáng tin hơn.

| | Trước | Nay |
|---|---:|---:|
| Nén, một luồng | 0,285 MB/s | 0,138 MB/s |
| Giải, một luồng | 0,279 MB/s | 0,137 MB/s |
| Bộ nhớ, ảnh `0038-docx-016.jpg` | 115 MB | 156 MB |

Ảnh 70 KB mất khoảng nửa giây. Ảnh rất lớn tốn bộ nhớ hơn hẳn: một ảnh trắng 8000×8000 điểm từ 279 MB lên 503 MB.

## Đối chiếu với mốc

| Mốc | Kết quả |
|---|---|
| Scratch: không quá +2,0% | Đạt, +1,70% |
| endless-sky, ảnh thường: không quá +1,1% | Đạt, +0,91% |
| Office, ảnh thường: không quá +4,5% | Đạt, +4,18% |
| Không ảnh nào to lên quá 0,5% và 64 byte | Đạt |
| Thời gian không quá 3 lần | Đạt, 2,1 lần |
| Archive cũ giải ra đúng từng byte | Đạt, 204 ảnh |

**Đây không phải phép thử mù.** Mốc được đặt trước khi đo bản chọn, nhưng sáu bản thử trung gian đã được xem trên chính 204 ảnh này. Tham số thì chỉnh trên 96 ảnh khác.

## Kiểm tra

- `make test` (tám bộ) và `make test-fuzz` đạt sau lần sửa cuối.
- Tám bộ thử chạy lại trên bản có bộ dò lỗi bộ nhớ, sau lần sửa cuối, đạt cả tám.
- Khoảng 42.000 lượt phá file và archive không gây lỗi. Lượt này chạy trước lần sửa cuối, bằng một chương trình thay cho libFuzzer, vì clang của Apple không kèm libFuzzer.
- Lượt rà mã độc lập thấy một lỗi có từ bản cũ. Nếu máy thiếu bộ nhớ đúng lúc nén ảnh màu, `drea` có thể ghi ra archive báo "verified" mà máy khác không giải được. Đã sửa ở cả hai mô hình; ép lỗi lại thì archive giải đúng, còn khi giải mà thiếu bộ nhớ thì báo lỗi.
- Bản sau khi sửa cho ra đúng archive của bản đã đo ở cả 204 ảnh.
- Hai archive mẫu, một của mỗi mô hình, nằm trong bộ thử để định dạng không đổi ngoài ý muốn. Archive của mô hình cũ cũng được đưa vào phép thử làm hỏng dữ liệu. Ngoài ra, 1.600 lượt phá hai archive này trên bản cuối có bộ dò lỗi: không lỗi bộ nhớ, không lần nào giải sai mà không báo.
- Trước lần sửa cuối, archive giống nhau từng byte giữa clang trên ARM và x86-64 (giả lập), gcc 14 bản 64 và 32 bit.

## Giới hạn

- **381 ảnh không hoàn toàn độc lập với ảnh chỉnh:** chúng lấy từ cùng các thư mục, và một phần từng dùng trong phép thử "học sẵn" mà tôi đã bỏ.
- **Bản `drea` cũ không đọc được archive JPEG mới.** Nó báo "corrupt stream", dễ làm người dùng tưởng file hỏng.
- **Chưa chạy trên máy Intel thật và máy big-endian.** Chưa chạy `make fuzz` bằng libFuzzer, và chưa chạy `make bench-max` vì bộ file của nó không có trên máy này.
- **Chưa đo lại thời gian của paq8px.** Con số "khoảng 28 lần" trong README là so với mô hình cũ.

Số từng ảnh: [204 ảnh](benchmark-270102-drea-jpeg-pixels.csv). Kế hoạch và các ý đã thử mà bỏ: [plan.md](../270102-0620-jpeg-pixel-model/plan.md).

## Câu hỏi còn mở

Mức chậm 2,1 lần có chấp nhận được làm mặc định cho JPEG không?
