# Tra bảng theo hàng và cột thành mặc định cho trọng số bfloat16

Ngày 31/12/2026 · so với commit `fdd9f2d` · tiếp theo [báo cáo bản thử](benchmark-261231-0318-drea-bf16-row-column-table-prototype-report.md)

**Kết quả:** trên Qwen2.5-3B-Instruct, drea mặc định nhỏ thêm 1,05%. Trước đó nó lớn hơn DXW 0,33%, nay nhỏ hơn 0,72%. Nén chậm hơn khoảng 18% và tốn thêm khoảng 55 MB RAM; giải gần như không đổi. File giải ra trùng bản gốc từng byte. Archive cũ vẫn đọc được, nhưng bản drea cũ không đọc được archive mới.

## Từ dùng trong báo cáo

- **Khối:** drea cắt file thành từng phần 4 MB và nén riêng mỗi phần. Mỗi khối ghi một mã số cho biết nó được nén bằng phương pháp nào.
- **Phương pháp 14, 15, 13:** một bảng cho cả khối (mặc định cũ); bốn bảng, chọn theo độ lớn trung bình của hàng và cột (mặc định mới); mô hình tự học, chỉ dùng khi gọi `-x`.
- **ASan, UBSan:** hai công cụ dừng chương trình ngay khi nó đọc ghi sai bộ nhớ hoặc làm phép tính C không cho phép.

## Dung lượng

Hai file trọng số của Qwen2.5-3B-Instruct, gốc 6.171.926.992 byte:

| | Trước | Nay | Thay đổi |
|---|---:|---:|---:|
| Mặc định | 4.093.249.771 (33,68%) | 4.050.317.133 (34,38%) | −1,05% |
| `-x` | 4.051.357.505 (34,36%) | 4.045.607.760 (34,45%) | −0,14% |

- `-x` cũng nhỏ đi, vì nó thử cả hai cách rồi giữ cách nhỏ hơn: 114 trong 1.473 khối chọn phương pháp 15.
- Bản thử cho 4.050.373.042 byte, lệch bản chính thức 0,001%. Vì vậy tôi dùng số của bản thử cho sáu mô hình cũ (giảm 34,39%) thay vì tải lại 21,3 GB. Đã đo lại bằng bản chính thức ngày 1/1/2027, cũng ra 34,39% ([báo cáo](benchmark-270101-0025-drea-bf16-six-models-row-column-zipnn-report.md)).
- So với DXW 6.3 (4.081.415.874 byte, gồm cấu hình và bộ tách từ), drea cộng cùng hai phần đó là 4.051.905.020 byte.
- File trọng số vài KB lớn hơn trước: file mẫu 10.352 byte nén còn 7.248 thay vì 6.985, vì bốn bảng tốn chỗ hơn một bảng. Trên 700 KB, mức lớn thêm là 0,13%.

Cỡ khối khác, trên file thứ hai (2,20 GB): `-b 1` nhỏ thêm 0,13%, `-b 16` 0,22%, `-b 64` 0,22%.

## Tốc độ và bộ nhớ

Máy Apple M5 Pro, 18 luồng, không ghi kết quả ra đĩa, số giữa của năm lượt trên cả hai file (6,17 GB). Hàng một luồng đo một lượt trên file thứ hai.

| | Trước | Nay |
|---|---:|---:|
| Nén, 18 luồng | 1,41 s | 1,67 s (+18%) |
| Giải, 18 luồng | 0,81 s (0,78–1,00) | 0,86 s (0,79–0,92) |
| Nén, 1 luồng | 4,85 s | 6,13 s (+26%) |
| Giải, 1 luồng | 2,23 s | 2,33 s (+4%) |
| RAM khi nén | 178–181 MB | 233–239 MB |
| RAM khi giải | 131–135 MB | 131 MB |

Khi ghi file ra đĩa, thời gian dao động tới hai, ba lần giữa các lượt, nên tôi không kết luận từ số đó.

## Đã kiểm gì

- **Bộ test:** mọi bộ test chạy lại trên bản thường và bản có ASan + UBSan. Bộ test trọng số có thêm năm kiểu file lớn và một file nhỏ, với hàng hay cột chênh nhau nhiều.
- **Archive mẫu:** `tests/bf16-v2.b64` giữ một archive phương pháp 15 cố định. Bộ nén và bộ giải dùng chung phần tính thang, nên nếu ai sửa nhầm cả hai phía thì phép nén rồi giải vẫn đạt, còn archive đã ghi thì hỏng. Tôi thử năm lần sửa nhầm như vậy; archive mẫu bắt được cả năm.
- **x86-64:** Ubuntu 24.04, GCC 13.3, chạy giả lập. 616 archive giống bản Mac từng byte, và đọc được archive của bản Mac.
- **Máy xếp byte ngược** (s390x, chạy giả lập): cùng 616 archive đó, cũng giống bản Mac từng byte, và đọc được archive của bản Mac.
- **Dữ liệu hỏng:** 459.960 khối bị phá ngẫu nhiên, chạy với ASan và UBSan, không lỗi bộ nhớ. libFuzzer chạy 90 giây cho mỗi đích `bf16`, `archive`, `block`, không phát hiện gì; riêng đích `bf16` chỉ chạy được 528 lượt nên đóng góp ít.
- **Rà soát độc lập:** không thấy lỗi mất dữ liệu. Hai điểm trong mã và test đã sửa: thiếu archive mẫu ở trên, và một phép đọc ngoài vùng nhớ chỉ xảy ra trên máy 32 bit với archive cố ý làm hỏng. Bài tái hiện lỗi đó nay bị từ chối đúng cách.

## Chưa kiểm

- Tốc độ trên máy x86-64 thật; CI đã chạy test trên máy Intel thật và đạt, nhưng tốc độ ở trên chỉ đo trên Mac. Máy 32 bit thật.
- ~~Sáu mô hình cũ và so tốc độ với ZipNN, bằng bản chính thức.~~ Đã đo ngày 1/1/2027 ([báo cáo](benchmark-270101-0025-drea-bf16-six-models-row-column-zipnn-report.md)).

## Cần biết

Bản drea trước 31/12/2026 gặp archive mới sẽ báo "decompression failed (corrupt stream)", nghe như file hỏng. README đã ghi cần bản từ ngày nào. Bản cũ không thể sửa được nữa; kho chưa phát hành bản nào nên số người gặp chắc là ít.
