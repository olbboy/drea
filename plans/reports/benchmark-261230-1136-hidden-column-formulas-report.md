# Đếm công thức ẩn giữa các cột trong bảng đo năng lượng

Ngày: 2026-12-30. Script: [bench-formulas.py](../../bench/bench-formulas.py).

## Đề bài, chốt trước khi đo

**Câu hỏi:** bao nhiêu bảng đo năng lượng có cột tính lại được đúng từng bit từ cột khác, và bỏ các cột đó thì lợi thêm bao nhiêu so với các bộ nén mạnh?

**Dữ liệu:** 12 bảng trong [sensor-corpus.json](../../bench/sensor-corpus.json), chọn từ ngày 25/12/2026, trước khi có ý tưởng này. 11 bảng là năng lượng (8 bảng điện mặt trời, 3 bảng nhà máy nhiệt mặt trời); `noaa-ohare` là thời tiết, chỉ để tham khảo.

**Bộ dò tìm ba họ công thức**, mỗi cột thử tối đa 32 cột nguồn:

1. tổng có trọng số của các cột khác, cùng hàng hoặc hàng ngay trước, kể cả giá trị trước của chính nó (cộng dồn);
2. tích hoặc thương của hai, ba cột, nhân một hằng số;
3. căn của tổng bình phương.

Hệ số học trên nửa đầu bảng, rồi kiểm trên cả bảng.

**Một cột được tính là:**

- **đúng từng bit:** ít nhất 99% số hàng, và ít nhất 95% số hàng mà cột vừa đổi giá trị, khớp cả 64 bit;
- **lệch nhẹ:** cùng hai tỷ lệ đó, nhưng cho phép lệch tối đa 2 đơn vị ở chữ số cuối, và cột phải trải ít nhất 1.000 đơn vị;
- **không tính:** cột trống, không đổi, hoặc có dưới 50 giá trị khác nhau. Công thức chỉ dùng giá trị trước của chính cột đó cũng không tính, vì đó không phải quan hệ giữa các cột.

Khi bỏ cột, không được bỏ vòng tròn: nếu A tính từ B thì B phải còn. Phần lệch và các hàng ngoại lệ đều được lưu và tính vào dung lượng.

**Mốc để đi tiếp thành bài báo, phải đạt cả hai:**

| Mốc | Ngưỡng |
|---|---|
| Số bảng năng lượng có ít nhất một cột đúng từng bit | ≥ 4 trên 11 |
| Tổng 11 bảng, nén bằng `drea` thường, sau khi bỏ cột | nhỏ thêm ≥ 5% |

**Hai phép đối chứng, chạy trước khi đo thật:**

- bảng tự tạo có công thức biết trước: phải tìm ra đủ;
- 11 bảng thật nhưng mỗi cột bị xoay lệch một đoạn ngẫu nhiên, làm mất mọi quan hệ thật: phải tìm ra 0 cột.

---

## Kết luận

**Trượt cả hai mốc. Không nên viết bài báo theo câu hỏi này.**

| Mốc | Ngưỡng | Đo được | |
|---|---|---|---|
| Bảng năng lượng có cột đúng từng bit | ≥ 4 trên 11 | **2 trên 11** | trượt |
| Nhỏ thêm khi nén bằng `drea` thường | ≥ 5% | **0,00%** | trượt |

- **8 bảng điện mặt trời, 291 cột: không cột nào.** Cả 14 cột tìm được nằm ở hai bảng của nhà máy nhiệt mặt trời Nevada.
- **14 cột đó chỉ là hai chuyện đơn giản:** sáu cặp cột chép y hệt nhau, và hai cột tốc độ gió bằng căn(u² + v²).
- **`drea` không lợi thêm**, nhiều khả năng vì từ 26/12 nó đã tự [đoán cột từ cột khác](benchmark-261226-1500-pied-piper-ts-join-report.md). Parquet không có bước này nên có lợi, nhưng cũng chỉ 2,07%.

## Kết quả

Tổng 11 bảng năng lượng, 670 cột:

| Loại cột | Số cột |
|---|---:|
| Đúng từng bit | 14 |
| Lệch nhẹ | 12 |
| Không tìm được công thức | 526 |
| Trống, hoặc dưới 50 giá trị khác nhau | 118 |

| Bộ nén | Trước, byte | Bỏ cột đúng từng bit | Bỏ thêm cột lệch nhẹ |
|---|---:|---:|---:|
| `drea` thường | 26.511.073 | +0,05% | +0,00% |
| Parquet, zstd mức 19 | 49.058.616 | −1,36% | −2,07% |

Các bảng có công thức:

| Bảng | Đúng từng bit | Lệch nhẹ | Công thức |
|---|---:|---:|---|
| nso-loads-20hz | 12 | 10 | `C_Bending` = `Cfx`; giá trị chỉnh = giá trị thô + hằng số |
| nso-mast-20hz | 2 | 0 | tốc độ gió = căn(u² + v²) |
| nso-loads-1min | 0 | 2 | gia tốc hai đầu máng gần như bằng nhau |

Thay đổi dung lượng của ba bảng đó:

| Bảng | `drea`, chỉ cột đúng từng bit | `drea`, cả hai loại | Parquet, chỉ cột đúng từng bit | Parquet, cả hai loại |
|---|---:|---:|---:|---:|
| nso-loads-20hz | +0,53% | +0,05% | −3,57% | −9,64% |
| nso-mast-20hz | +0,00% | +0,00% | −4,61% | −4,61% |
| nso-loads-1min | 0 | −0,01% | 0 | −0,43% |

Cột để bỏ được chọn theo cỡ khi `drea` nén riêng từng cột, nên cả bảng vẫn có thể to lên một chút.

Số từng cột: [công thức tìm được](benchmark-261230-hidden-formulas-found.csv). Số từng bảng: [dung lượng](benchmark-261230-hidden-formulas-size.csv).

## Vì sao điện mặt trời không có

Ví dụ biến tần số 12 của `pv2107-electrical`: công suất có bằng áp nhân dòng không? Gần bằng, nhưng lệch điển hình **0,19%** (tính riêng, ngoài script). Để bỏ được cột, sai số phải bằng 0 hoặc vài đơn vị cuối. Lý do có thể là mỗi con số đã được lấy trung bình 5 phút riêng, mà trung bình của tích không bằng tích của các trung bình. Tôi chưa kiểm được điều này vì không có số liệu gốc từng giây.

## Kết luận có chắc không

Mã được khoá trước khi đo thật (SHA-256 `dca8c251…`). Sau khi có kết quả, một lượt rà độc lập cài thêm công thức vào bảng thật và tìm ra ba điểm mù:

1. cột thập phân có hơn 0,1% giá trị lệch ở bit cuối bị coi là số thực bất kỳ, nên công thức có làm tròn không được nhận ra. Riêng `pv2107-electrical` có 96 cột như vậy;
2. tỷ số được ghi bằng 0 khi mẫu số bằng 0, chẳng hạn ban đêm, bị bỏ sót;
3. trung bình của nhiều cột rất giống nhau chỉ được xếp loại "lệch nhẹ".

Tôi vá hai điểm đầu, giảm nhẹ điểm thứ ba, rồi **đo lại toàn bộ** (SHA-256 `13a10a9b…`). 166 cột đổi cách đọc chữ số, nhưng **không cột nào đổi loại và các tổng dung lượng giữ nguyên từng byte**. Số trong báo cáo này là của lần đo lại.

| Phép kiểm | Kết quả |
|---|---|
| Bảng tự tạo, 20 công thức cài sẵn, 4 cột giả | tìm đủ 20, không nhận nhầm cột giả nào |
| 12 bảng thật, mỗi cột xoay lệch một đoạn | 0 cột, đúng như phải thế |
| Khôi phục | cả bảng được dựng lại chỉ từ các cột còn giữ và phần lệch đã lưu, đúng từng bit |

Hai phép thử thêm, làm **sau** khi thấy kết quả bằng script tạm ngoài repo, chỉ để xem kết luận có đổi không:

- **Bỏ điều kiện "trải 1.000 đơn vị":** thêm 88 cột lệch nhẹ. `drea` nhỏ thêm 0,20%, Parquet 5,01%. Vẫn trượt.
- **Chỉ xét sai số tương đối, không cần quy tắc làm tròn:** ở 8 bảng điện mặt trời, ngoài cột thời gian và nhiệt độ ghi số nguyên, không cột nào có sai số điển hình dưới 0,009%.

## Điều phép đo này không nói được

- **"Đúng từng bit" là tiêu chí khắt khe** với cột có hơn 1% giá trị lệch bit cuối: một công thức có làm tròn chỉ đạt được loại "lệch nhẹ". Nhưng loại này ở điện mặt trời cũng bằng 0.
- **Khác với đề bài ở trên:** 32 là số cột tối đa trong một tổng; tích và căn chỉ thử tối đa 3 cột. Bảng có dưới 200 lần đổi giá trị ở nửa đầu thì hệ số học trên cả bảng.
- **Chưa có bảng pin nào.** Bảng giảm từ 6,46 xuống 2,13 MB trong báo cáo trước là điện mặt trời kèm pin, nơi phần mềm tự tính ra năng lượng và mức sạc. 11 bảng ở đây chủ yếu là số đo trực tiếp.
- **Ít nguồn:** 11 bảng đến từ bốn nhà máy.
- **Chưa so với Pcodec**, vì thư viện đó chưa có trên máy.
- **18 bảng nhỏ còn lại không đo**, vì chưa có trên máy; chỉ hai bảng trong đó là năng lượng.
- **Ba họ công thức** không phải tất cả. Ví dụ hướng gió từ arctan và độ lệch chuẩn theo cửa sổ thời gian không được thử.
- **`nso-loads-1min` có khoảng 60 cột gần như tính lại được** (sai số tương đối dưới 0,01%, đo bằng script tạm) nhưng không đúng từng bit.

## Chạy lại

```bash
python3 bench/bench-formulas.py check
```

```bash
python3 bench/bench-formulas.py find found.csv
```

```bash
python3 bench/bench-formulas.py size found.csv size.csv
```
