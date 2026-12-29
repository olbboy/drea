# Phác thảo: kho dữ liệu cảm biến nén, đọc được từng đoạn

Ngày 29/12/2026 · Bước 1 và 2 (`index`, `cut --rows`, `cut --from --to`) đã có mã; các bước sau vẫn là phác thảo

**Kết luận: định dạng hiện tại đã đủ để lấy một ngày ra khỏi archive một năm mà chỉ đọc khoảng 2% archive.** Còn thiếu ba thứ: biết ngày đó nằm ở khối nào, kiểm lỗi riêng từng khối, và một lệnh để gọi. Chưa biết có ai cần nó hơn các công cụ sẵn có hay không; nên hỏi điều này trước khi viết mã.

## Từ dùng trong báo cáo

- **Khối:** phần dữ liệu được nén độc lập. Một bảng cảm biến được cắt thành khối 65.536 hàng.
- **Chỉ mục:** bảng nhỏ ghi khối nào chứa khoảng thời gian nào.
- **CRC:** số kiểm tra để phát hiện dữ liệu hỏng.

## Hình dung

Một nhà máy ghi 8 cột số đo, 10 giây một lần, suốt một năm. Kỹ sư muốn xem lại ngày 20/7:

```
drea index nam-2026.drea                        # một lần, tạo nam-2026.drea.idx
drea cut nam-2026.drea --from 2026-07-20 --to 2026-07-21 ngay.f64
```

## Phép thử đã làm

Bảng **tổng hợp** (tự sinh, không phải số đo thật): 3.153.600 hàng × 8 cột, 201.830.400 byte. `drea` chế độ thường nén còn 9.613.138 byte (giảm 95,24%), 49 khối. Script ngoài kho chép riêng các khối cần thiết thành một archive nhỏ rồi đưa cho `drea` nguyên bản giải.

| Lấy ngày thứ | Số khối | Đọc từ archive | Thời gian giải | Đúng từng byte |
|---|---:|---:|---:|---|
| 0 | 1 trên 49 | 197.940 byte | 0,011 giây | có |
| 200 | 1 trên 49 | 199.583 byte | 0,011 giây | có |
| 364 | 2 trên 49 | 224.067 byte | 0,012 giây | có |
| cả năm | 49 | 9.613.138 byte | 0,123 giây | – |

Mỗi con số đo một lần, trên một máy (Apple M5 Pro). Thời gian gồm cả lúc khởi động chương trình. Lợi về thời gian ở đây nhỏ vì cả năm chỉ 200 MB; phần đáng giá là lượng byte phải đọc, nhất là khi archive nằm trên mạng hoặc dài nhiều năm.

Phép thử có một chỗ mượn: nó tính CRC từ file gốc, vì archive chỉ có một CRC cho cả file. Người dùng thật không còn file gốc. Đây là lý do phải có CRC từng khối.

## Thiết kế đề nghị

**Chỉ mục nằm ở file riêng `.idx`, không đổi archive.** Archive vẫn trùng từng byte với hôm nay, archive cũ cũng lập chỉ mục được, và mất chỉ mục thì tạo lại được.

| Trường | Dùng để |
|---|---|
| Cỡ, CRC của archive | nhận ra chỉ mục của file khác hoặc đã cũ |
| Số cột, cột thời gian | hiểu một hàng |
| Với mỗi khối: vị trí, CRC sau khi giải | giải riêng và kiểm riêng |
| Với mỗi khối: thời gian nhỏ nhất, lớn nhất | tìm khối cần đọc |

Lệnh `index` giải cả archive một lần và kiểm CRC chung, rồi mới ghi CRC từng khối. Nhờ vậy lời hứa "không bao giờ trả dữ liệu sai mà báo thành công" vẫn giữ được khi đọc từng đoạn.

**Cột thời gian phải được chỉ rõ** (mặc định cột đầu) và ghi bằng giây hay mili giây. Nếu thời gian chạy lùi, chẳng hạn khi đồng hồ được chỉnh, dùng nhỏ nhất và lớn nhất từng khối vẫn tìm đúng, chỉ đọc thừa vài khối.

## Thứ tự làm

1. **Đọc theo hàng** (`cut --rows`), cùng `.idx` có CRC từng khối. **Đã làm**; cách dùng ở [max-mode.md](../../docs/max-mode.md#lấy-vài-hàng). Khác phác thảo ở một điểm: số cột do người dùng cho, vì số drea tự dò là để nén nhỏ và có thể sai.
2. **Đọc theo thời gian** (`--from`, `--to`). **Đã làm**. Khác phác thảo: cột giờ và đơn vị phải do người dùng cho, không có mặc định.
3. **Chỉ lấy vài cột.** Payload của bảng ghi sẵn cỡ từng cột, nhưng có cột được đoán từ cột khác nên phải giải cả các cột nguồn.
4. **Thư viện Python**, vì người phân tích dữ liệu ít khi gọi lệnh. Mục này đã có trong [ROADMAP](../../ROADMAP.md).

Ngoài phạm vi: ghi nối thêm vào archive. Cách đơn giản là mỗi tháng một archive.

## Thử `--from --to` trên số đo thật

12 bảng thật, 7 bảng nén thêm bằng `-x`: 266 khoảng ngẫu nhiên từ 1 tới 30 ngày, đều đúng từng byte so với bản lọc bằng numpy. Bảng turbine cả ngày (1.728.001 hàng × 77 cột, archive 42.303.443 byte, Apple M5 Pro, 18 luồng):

| Lấy | Đọc | Thời gian |
|---|---:|---:|
| 1 phút | 1.380.820 byte | 51 ms |
| 1 giờ | 2.761.389 byte | 69 ms |

**Lợi ít khi bảng nhỏ.** Bảng 5 phút một hàng cần 7 tháng rưỡi mới đầy một khối, nên lấy một ngày từ archive 10–16 tháng vẫn đọc 1/2 tới 1/4 số khối. Với `-x`, 6 trên 7 bảng đã thử chỉ có một khối: lấy một ngày tốn bằng giải cả file, có bảng tới 4 giây.

## Chưa kiểm

- So với TimescaleDB và ClickHouse. Phép so với Parquet trên dữ liệu thật đã làm: [báo cáo](benchmark-261229-1819-drea-vs-parquet-sensor-report.md).
- Đọc từ đĩa nguội hoặc qua mạng.
- Nhu cầu: chưa hỏi người dùng nào.
