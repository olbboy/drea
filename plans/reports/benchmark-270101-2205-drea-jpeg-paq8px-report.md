# JPEG: `drea` so với paq8px

Ngày 01/01/2027. `drea` `main` @ `2e79a07`; paq8px v218, tuỳ chọn `-8`.

## Câu hỏi

README so JPEG với Lepton, một bộ nén nhanh. Trên 13 ảnh lấy từ các file Office mà `drea` [thua nhiều nhất](benchmark-261230-2300-drea-napierone-office-gif-report.md), `drea` lớn hơn paq8px 18,9%. Mẫu đó chọn theo kết quả nên không đại diện. Trên ảnh **không** chọn theo kết quả thì `drea` thua hay thắng, và bao nhiêu?

## Mốc, viết trước khi đo

| Điều đo được trên tổng từng nhóm ảnh | Kết luận |
|---|---|
| `drea` lớn hơn paq8px từ 5% trở lên ở ít nhất hai nhóm | đáng mở một việc riêng để cải thiện mô hình JPEG |
| `drea` lớn hơn dưới 2% ở mọi nhóm, hoặc nhỏ hơn | không làm gì |
| còn lại | nêu số, để chủ sở hữu quyết |

Mọi ảnh phải khôi phục đúng từng byte, ở cả hai bộ nén. Ảnh nào paq8px không nhận ra là JPEG thì tính riêng.

## Cách đo

- **Nhóm Office:** mọi ảnh JPEG khác nhau nằm trong 230 file Word, Excel, PowerPoint đã tải từ NapierOne, 132 ảnh, 16.510.080 byte. Lấy hết, không lọc.
- **Nhóm Scratch (54 ảnh) và endless-sky (18 ảnh):** đúng hai nhóm README dùng để so với Lepton.
- Mỗi ảnh nén riêng: `drea c -k jpg` và `paq8px -8`, rồi giải và so với bản gốc.
- paq8px không đọc được JPEG **kiểu tải dần** (progressive: ảnh hiện mờ rồi rõ dần). Với 11 ảnh kiểu này tôi thêm một đối thủ: precomp v0.4.7 gọi packJPG, có hoặc không có paq8px chạy sau. Việc này quyết định **sau** khi thấy paq8px gần như không nén được chúng.

---

## Kết luận

**`drea` thua paq8px về cỡ trên ảnh JPEG thường, ở cả ba nhóm.** Trên đúng 54 ảnh Scratch mà README dùng, paq8px giảm 25,06%, `drea` 22,19%, và paq8px nhỏ hơn ở **cả 54 ảnh**. Ngược lại, `drea` hơn rõ ở ảnh kiểu tải dần của nhóm endless-sky, và nhanh hơn khoảng 28 lần.

Theo mốc: chỉ **một** nhóm vượt ngưỡng 5% (ảnh Office, +8,7%), nên kết quả rơi vào dòng "để chủ sở hữu quyết".

| Nhóm | Số ảnh | Ảnh gốc (byte) | `drea` | paq8px | `drea` so với paq8px | `drea` nhỏ hơn ở |
|---|---:|---:|---:|---:|---:|---:|
| Scratch | 54 | 3.858.462 | 3.002.459 | **2.891.474** | +3,8% | 0 ảnh |
| endless-sky | 18 | 1.553.695 | **1.232.426** | 1.348.683 | −8,6% | 8 ảnh |
| Office (NapierOne) | 132 | 16.510.080 | 11.055.839 | **10.170.505** | +8,7% | 3 ảnh |

Tính thêm packJPG cho ảnh kiểu tải dần thì khoảng cách là +3,8%, −3,1% và +9,0%. Cả 204 ảnh cộng lại: `drea` lớn hơn 6,9%.

Cả 204 ảnh khôi phục đúng từng byte ở cả hai bộ nén.

| Trên cả 204 ảnh | `drea` | paq8px |
|---|---:|---:|
| Giây CPU để nén | 37 | 1.069 |
| Giây CPU để giải | 38 | 1.051 |

### Theo kiểu ảnh

| Kiểu | Nhóm | Số ảnh | `drea` so với đối thủ tốt nhất |
|---|---|---:|---:|
| Thường (baseline) | Scratch | 54 | +3,8% |
| Thường | endless-sky | 10 | +2,9% |
| Thường | Office | 129 | +9,0% |
| Tải dần | endless-sky | 8 | **−7,9%** |
| Tải dần | Office | 3 | +10,0% (hai ảnh `drea` nhỏ hơn, một ảnh lớn hơn 26%) |

## Vì sao thua ở ảnh Office

25 ảnh thua nhiều nhất chiếm 78% khoảng cách của nhóm. Tôi cắt bỏ dữ liệu kèm theo của chúng (hồ sơ màu, ảnh thu nhỏ, ghi chú của phần mềm) rồi nén lại, để xem phần nào gây ra.

| 25 ảnh đó | `drea` lớn hơn paq8px |
|---|---:|
| Nguyên file | 691.805 byte |
| Đã cắt dữ liệu kèm theo | 488.598 byte (+8,3%) |

- **Khoảng 29% do dữ liệu kèm theo**, và gần hết nằm ở hai ảnh mang hơn nửa MB dữ liệu loại này. `0031-docx-014` đang lớn hơn 26%; cắt phần kèm theo đi thì `drea` **nhỏ hơn** 23%.
- **Khoảng 71% do chính điểm ảnh.** Trong nhóm Office, ảnh giữ đủ độ phân giải màu (4:4:4) thua 18,0%, ảnh màu giảm một nửa (4:2:0) thua 5,7%. Nhưng ở nhóm Scratch thì ngược lại (3,1% và 13,8%), nên **chưa kết luận được** kiểu lấy mẫu màu là nguyên nhân.

## Đọc con số này thế nào cho đúng

- **Hai dòng JPEG trong README cần sửa.** Cột đó ghi "Đối thủ mạnh nhất đã đo" và đang để Lepton (18,30% và 15,24%). Từ phép đo này, đối thủ mạnh nhất là paq8px: 25,06% ở Scratch, cao hơn 22,19% của `drea`, và 18,18% ở endless-sky (có packJPG giúp), thấp hơn 20,68% của `drea`. Số so với Lepton tự nó vẫn đúng.
- **Con số 18,9% của báo cáo trước là do chọn ảnh từ file thua.** Lấy hết ảnh thì còn 8,7%.
- **Tổng của nhóm Office do ít ảnh lớn quyết định.** Ảnh ở giữa bảng xếp hạng thua 11,6%.
- **Lepton không đo lại.** Số của Lepton trên 72 ảnh này là số ngày 25/12/2026. `drea` ra 3.002.459 byte trên Scratch, lệch 9 byte so với số đã công bố; chưa tìm vì sao.
- **Thời gian** đo khi chạy 7 ảnh song song trên chip Apple, không tính bước `drea` tự kiểm sau khi nén.

## Chưa kiểm

- Ảnh chụp cỡ lớn từ máy ảnh hay điện thoại. Ảnh lớn nhất ở đây là 1,1 MB.
- Vì sao mô hình điểm ảnh của `drea` thua, và cải thiện thì chậm đi bao nhiêu.

## Câu hỏi còn mở

- Dữ liệu kèm theo đi qua đường "byte thường" của `-k jpg`. Dùng mô hình mạnh hơn cho phần này thì lấy lại được bao nhiêu trong 29% đó?
- Mã paq8px theo giấy phép GPL nên không được chép. Cải thiện phải tự tìm cách, chỉ đo paq8px từ bên ngoài.

## Nguồn dữ liệu

- Scratch và endless-sky: gói Ubuntu ghi trong [max-corpus.json](../../bench/max-corpus.json); cả 72 ảnh khớp SHA-256.
- Ảnh Office: NapierOne, Đại học Edinburgh Napier ([bài báo](https://doi.org/10.48550/arXiv.2201.08154), [kho dữ liệu](https://registry.opendata.aws/napierone/)). Ảnh không nằm trong repo này.

Số từng ảnh: [benchmark-270101-drea-jpeg-paq8px.csv](benchmark-270101-drea-jpeg-paq8px.csv).
