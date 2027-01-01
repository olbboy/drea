# JPEG: nén dữ liệu kèm theo ảnh

Ngày 01/01/2027. Nhánh `jpeg-metadata`, so với `main` @ `2e79a07`. paq8px v218, tuỳ chọn `-8`.

## Kết luận

**Hồ sơ màu dùng để in giờ nhỏ hơn cả bản cũ lẫn paq8px.** Trên 20 hồ sơ in giữ riêng để kiểm, `drea` giảm từ 3.635.991 xuống 1.760.641 byte (−51,6%), nhỏ hơn paq8px 21,0%.

**Trên ảnh JPEG nói chung thì lợi ít, trừ ảnh mang hồ sơ in.** Ở 132 ảnh lấy từ file Office, khoảng cách với đối thủ tốt nhất giảm từ +9,0% xuống +6,1%, nhưng 89% mức giảm đến từ hai ảnh. Bỏ hai ảnh đó ra, khoảng cách chỉ giảm từ +7,7% xuống +7,4%. Phần còn thua chủ yếu nằm ở điểm ảnh: nhóm này còn lớn hơn đối thủ 615.360 byte, trong khi mọi dữ liệu kèm theo ngoài hồ sơ màu, trước khi có từ điển, chỉ chiếm khoảng 130.000 byte.

Từ dùng trong báo cáo: **hồ sơ màu** (ICC) là bảng số nói mỗi mã màu in hoặc hiện ra thành màu gì. **Từ điển** là đoạn văn bản mà bộ nén biết sẵn, gặp lại thì gần như không tốn byte.

## Đã làm gì

1. **Mô hình cho bảng số trong hồ sơ màu** (`src/codec_icc.c`). Ví dụ, một bảng CMYK có bốn chiều; màu ở một ô gần giống màu ở các ô kề bên. Mỗi số được đoán từ các ô kề đó, và chỉ phần đoán sai được ghi.
2. **Ghép hồ sơ bị cắt khúc.** JPEG cắt hồ sơ dài thành nhiều đoạn khoảng 65 KB; giờ các đoạn được ghép lại trước khi đọc.
3. **Từ điển** (`src/meta_dict.h`) cho những dòng mà Photoshop và các phần mềm khác ghi giống nhau vào mọi ảnh.

## Số đo

Mọi file đều giải ra đúng từng byte.

### Ảnh JPEG, nén riêng từng ảnh

"Đối thủ tốt nhất" là paq8px, riêng ảnh kiểu tải dần có thêm packJPG.

| Nhóm | Gốc | Trước | Nay | So với trước | Đối thủ tốt nhất | Khoảng cách trước | Khoảng cách nay |
|---|---:|---:|---:|---:|---:|---:|---:|
| Office, 132 ảnh | 16.510.080 | 11.055.839 | 10.758.130 | −2,69% | 10.142.770 | +9,0% | +6,1% |
| Scratch, 54 ảnh | 3.858.462 | 3.002.459 | 2.988.253 | −0,47% | 2.891.474 | +3,8% | +3,3% |
| endless-sky, 18 ảnh | 1.553.695 | 1.232.426 | 1.226.337 | −0,49% | 1.271.261 | −3,1% | −3,5% |

Không ảnh nào to lên; 203 trong 204 ảnh nhỏ đi. Chỉ tính 129 ảnh Office kiểu thường, như báo cáo trước, thì khoảng cách từ +9,0% xuống +6,9%. `drea` vẫn thua ở 127 trong 132 ảnh Office và cả 54 ảnh Scratch.

Hai ảnh lợi nhất mang hồ sơ in: `0002-docx-012.jpg` từ 328.602 xuống 161.782 byte (đối thủ 219.760), `0031-docx-014.jpg` từ 270.291 xuống 170.762 (đối thủ 214.577).

### Hồ sơ màu giữ riêng

61 hồ sơ có sẵn trên máy Mac dùng để đo, không dùng để chỉnh tham số.

| Loại | Gốc | Trước | Nay | paq8px |
|---|---:|---:|---:|---:|
| In, 20 hồ sơ | 10.884.160 | 3.635.991 | **1.760.641** | 2.229.717 |
| Chỉnh tông, 4 hồ sơ | 118.784 | 36.546 | 33.265 | **31.028** |
| Nhỏ, 37 hồ sơ | 60.048 | 24.767 | 21.477 | **16.948** |

Hồ sơ nhỏ phần lớn không có bảng số, nên chỉ được từ điển giúp và vẫn thua paq8px 27%.

### File Office nguyên vẹn

Trong 330 file NapierOne, 57 file có ảnh JPEG. Tổng của chúng từ 21.982.223 xuống 21.684.096 byte (−1,36%). 11 file to lên, nhiều nhất 264 byte trên 1,37 MB (0,02%).

### Tốc độ và bộ nhớ

Hồ sơ 654 KB nén trong 0,75 giây và giải trong 0,76 giây; trước là 1,12 và 1,15 giây. Bộ nhớ từ khoảng 80 MB xuống 25 MB. Thời gian nén ảnh không đổi đáng kể.

## Đối chiếu với mốc đặt trước khi đo

| Mốc | Kết quả |
|---|---|
| Mỗi hồ sơ in giữ riêng nhỏ hơn cả bản cũ lẫn paq8px | **Không đạt trọn:** 20/20 so với bản cũ, 19/20 so với paq8px. Hồ sơ 119.508 byte ra 15.769, paq8px 14.129 |
| Tổng mỗi nhóm ảnh nhỏ hơn trước, không ảnh nào to lên quá 16 byte | Đạt |
| Khoảng cách ở nhóm Office không quá +7% | Đạt, nhờ hai ảnh nói trên |
| Hồ sơ 654 KB mất thêm không quá 3 giây mỗi chiều | Đạt, còn nhanh hơn trước |
| Phép thử cũ giữ nguyên, archive hỏng bị từ chối | Đạt |

## Kiểm tra

- `make test`, `make test-fuzz` đạt; tám bộ thử chạy lại trên bản có bộ dò lỗi bộ nhớ cũng đạt cả tám.
- Lượt rà mã độc lập tìm ra một lỗi tràn số khi giải archive bị phá. Đã sửa ở cả hai chỗ, và đặt trần cho số lượng số mà một archive được đòi.
- Bộ dò lỗi libFuzzer không có trong clang của Apple, nên tôi dùng một chương trình thay thế đơn giản hơn: khoảng 123.000 lượt phá file và archive trên bản cuối, không lỗi.
- Archive do bản cũ tạo vẫn đọc được (68 ảnh, cộng 201 archive khác ở lượt rà mã). File thử không có JPEG hay hồ sơ màu cho ra đúng archive cũ. Bản cũ gặp archive mới thì báo lỗi và không ghi file.

## Giới hạn

- **Từ điển được soạn khi nhìn vào ảnh nhóm Office**, nên phần lợi nhỏ ở nhóm đó có thể cao hơn thực tế. Hai nhóm kia là phép kiểm công bằng hơn, dù một phần nhóm Scratch tôi cũng đã xem qua.
- **Chưa chạy trên máy Intel.** Đường tính nhanh AVX2 chỉ chạy được trên đó; CI sẽ so hai đường.
- **Chưa chạy `make bench-max`:** bộ file của nó không có trên máy này.
- Hồ sơ đời 4 dùng thẻ `mAB ` và `mBA ` chưa có mô hình; 204 ảnh đo không có hồ sơ nào như vậy.
- Từ điển không chứa đoạn đầu của hồ sơ sRGB do HP viết, vì [giấy phép của HP](https://scancode-licensedb.aboutcode.org/srgb) chỉ cho phân phối nguyên file. Tôi đọc bản lưu của giấy phép ở ScanCode LicenseDB, chưa thấy bản trên trang của HP. Bỏ nó làm các nhóm ảnh to thêm 0,02–0,09%.

Số từng file: [ảnh](benchmark-270101-drea-jpeg-metadata.csv), [hồ sơ màu](benchmark-270101-drea-icc-profiles.csv). Kế hoạch: [plan.md](../270101-2308-jpeg-metadata/plan.md).

## Câu hỏi còn mở

Có làm tiếp mô hình điểm ảnh không? Đó là nơi chứa phần lớn khoảng cách còn lại với paq8px.
