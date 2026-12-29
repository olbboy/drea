# Chạy mô hình từ dạng nén trên GPU của Apple, so với làm tròn 8 bit và 4 bit

Ngày 29/12/2026 · Apple M5 Pro · mã đo nằm ngoài kho, không có dòng nào vào drea · hai đợt đo: 13:39–13:53 (dạng nén so với MLX gốc, cắm sạc) và 17:29–17:40 (thêm bản làm tròn, câu hỏi thật, chạy pin)

**Kết quả: không nên làm hướng này.** Dạng nén nhanh hơn MLX gốc 32–41% và giữ đúng từng bit của trọng số. Nhưng bản làm tròn 8 bit có sẵn trong MLX còn nhanh hơn dạng nén 28–33%, trọng số nhỏ hơn 25%, và độ lệch của nó chỉ nhỉnh hơn sai số làm tròn mà chính bản 16 bit gốc đã có. Lợi thế duy nhất còn lại của dạng nén là đúng từng bit.

## Từ dùng trong báo cáo

- **Token:** mẩu chữ mô hình sinh ra ở mỗi bước.
- **MLX:** bộ chạy mô hình do Apple viết cho chip của họ. Bản dùng ở đây là 0.32.1 với `mlx_lm` 0.31.3.
- **Dạng nén khi chạy:** cách xếp trọng số của bản thử PPW ngày 28/12 trong thư mục `bf16-lab`. Dấu và phần lẻ giữ nguyên 8 bit; số mũ ghi bằng 3 bit cố định so với số mũ lớn nhất của hàng; khoảng 1% trọng số không vừa 3 bit nằm trong một danh sách sửa ở cuối hàng. GPU giải thẳng trong lúc nhân, không giải ra vùng tạm. Đây là cùng ý với dxw (mã cố định, giải trong phép nhân) nhưng xếp lại cho GPU.
- **Lượng tử hoá, hay làm tròn 8 bit và 4 bit:** ghi mỗi trọng số bằng 8 hoặc 4 bit, mất một ít độ chính xác. Dùng đúng cách mặc định của `mlx_lm`: nhóm 64 trọng số, mỗi nhóm một thang.
- **Độ lệch KL:** một số đo hai bảng xác suất của token kế tiếp khác nhau bao nhiêu; 0 là giống hệt.
- **Đối chứng:** trọng số 16 bit để nguyên, đi qua đúng mã nhân của dạng nén. Nó cho biết phần lợi đến từ cách xếp hay từ mã nhân.

## So với làm tròn 8 bit và 4 bit

### Tốc độ và bộ nhớ

Ba câu hỏi thật (tiếng Việt, tiếng Anh, viết mã) theo đúng khuôn hội thoại của từng mô hình, 128 token mỗi lượt, 12 lượt mỗi cách, xoay vòng thứ tự. Số giữa.

| Mô hình | MLX gốc | Dạng nén | 8 bit | 4 bit | 8 bit so với dạng nén |
|---|---:|---:|---:|---:|---:|
| Qwen2.5-1.5B-Instruct | 82,1 token/giây | 111,3 | 144,9 | 243,4 | nhanh hơn 30,0% |
| TinyLlama-1.1B-Chat | 123,0 | 163,6 | 216,8 | 354,5 | nhanh hơn 33,0% |
| SmolLM2-1.7B-Instruct | 76,4 | 101,0 | 129,6 | 218,0 | nhanh hơn 27,9% |
| Phi-4-mini-instruct | 33,8 | 47,7 | 62,5 | 107,8 | nhanh hơn 31,2% |

| Trọng số trong bộ nhớ | 16 bit | Dạng nén | 8 bit | 4 bit |
|---|---:|---:|---:|---:|
| Qwen2.5-1.5B-Instruct | 3,087 GB | 2,200 GB | 1,640 GB | 0,869 GB |
| TinyLlama-1.1B-Chat | 2,200 GB | 1,561 GB | 1,169 GB | 0,619 GB |
| SmolLM2-1.7B-Instruct | 3,423 GB | 2,433 GB | 1,818 GB | 0,963 GB |
| Phi-4-mini-instruct | 7,672 GB | 5,440 GB | 4,076 GB | 2,158 GB |

Bản 8 bit thắng dạng nén ở cả 48 lượt.

### Độ lệch

Mốc là chính các trọng số đó tính ở 32 bit. Đo trên 6.138 token của ba đoạn văn: tài liệu tiếng Việt và mã C của drea, cùng tài liệu tiếng Anh của ba thư viện Python.

| Mô hình | Token tốt nhất khác mốc: 16 bit gốc và dạng nén | 8 bit | 4 bit | KL: 16 bit gốc và dạng nén | 8 bit | 4 bit |
|---|---:|---:|---:|---:|---:|---:|
| Qwen2.5-1.5B-Instruct | 1,99% | 2,72% | 21,41% | 0,0007 | 0,0017 | 0,151 |
| TinyLlama-1.1B-Chat | 1,24% | 1,69% | 12,32% | 0,0003 | 0,0009 | 0,074 |
| SmolLM2-1.7B-Instruct | 1,56% | 2,48% | 19,81% | 0,0009 | 0,0027 | 0,207 |
| Phi-4-mini-instruct | 3,18% | 5,25% | 41,51% | 0,0017 | 0,0060 | 0,626 |

- **Bản 16 bit gốc cũng không trùng mốc.** Phép tính trung gian ở 16 bit làm tròn, nên 1–3% token tốt nhất đã khác. Giữ trọng số đúng từng bit không xoá được phần này.
- **8 bit lệch thêm rất ít:** KL gấp 2,4–3,5 lần sai số sẵn có, nhưng cả hai đều nhỏ. Sai số dự đoán trung bình (loss) đổi không quá 0,009.
- **4 bit thì lệch thấy rõ:** 12–42% token tốt nhất khác mốc, loss tăng 0,05–0,60. Đây là cách làm tròn mặc định, đơn giản nhất; các cách kỹ hơn chưa thử.
- **Trên câu trả lời của chính mô hình,** đưa vào từng token một để dạng nén đi qua phép nhân của nó (384 token mỗi mô hình), dạng nén khác mốc 0,5–1,8%, ngang bản 16 bit gốc (0,3–2,6%); 8 bit 1,0–3,7%; 4 bit 11–22%.

## So với MLX gốc, đợt đo đầu

Câu hỏi ở đợt này là mã token ngẫu nhiên. Đợt sau, với câu hỏi thật và cấu hình đã công bố, cho kết quả gần như vậy: +35,3%, +31,8%, +32,7% và +41,4% theo đúng thứ tự bảng. Sinh 200 token sau câu hỏi, từng yêu cầu một, đổi thứ tự sau mỗi lượt, 18 cặp mỗi mô hình. Số trong ngoặc vuông là khoảng giữa 50%.

| Mô hình | MLX gốc, token/giây | Dạng nén, token/giây | Nhanh hơn | Cặp thấp nhất | Đối chứng so với MLX |
|---|---:|---:|---:|---:|---:|
| Qwen2.5-1.5B-Instruct | 82,95 | 109,98 | **+35,0%** [32,3–35,6] | +15,7% | +0,6% |
| TinyLlama-1.1B-Chat | 115,70 | 155,61 | **+35,1%** [28,6–38,9] | +19,5% | −1,3% |
| SmolLM2-1.7B-Instruct | 63,86 | 86,05 | **+39,5%** [29,9–45,3] | +9,1% | −4,2% |
| Phi-4-mini-instruct | 32,60 | 47,07 | **+42,3%** [39,1–47,4] | +24,2% | −8,6% |

| Mô hình | Trọng số trong bộ nhớ, 16 bit | Dạng nén | Bit mỗi trọng số | Bộ nhớ của tiến trình, MLX gốc | Dạng nén |
|---|---:|---:|---:|---:|---:|
| Qwen2.5-1.5B-Instruct | 3,087 GB | 2,199 GB | 11,398 | 3,50 GB | 2,67 GB |
| TinyLlama-1.1B-Chat | 2,200 GB | 1,561 GB | 11,352 | 2,59 GB | 2,23 GB |
| SmolLM2-1.7B-Instruct | 3,423 GB | 2,433 GB | 11,375 | 3,94 GB | 3,03 GB |
| Phi-4-mini-instruct | 7,672 GB | 5,440 GB | 11,345 | 8,16 GB | 6,26 GB |

- **Phần lợi đến từ cách xếp, không phải từ mã nhân.** Đối chứng ngang hoặc chậm hơn MLX gốc ở cả bốn mô hình. Tức là trên GPU này, đọc ít byte hơn thì nhân nhanh hơn, kể cả khi phải giải mã.
- **Mô hình lớn nhất lợi nhất:** Phi-4, 3,8 tỉ trọng số, hơn 41–42% ở cả hai đợt. Ba mô hình nhỏ hơn nằm trong khoảng 32–40%, không theo thứ tự cỡ.
- **Khớp với ngày 28/12:** hôm đó Qwen2.5-1.5B đạt 80,2 và 107,4 token/giây, +34,4%.
- **Trọng số đúng từng bit:** cả 8,19 tỉ trọng số của bốn mô hình giải ra trùng bản gốc, không sai cái nào, không ma trận nào bị bỏ ngoài.

## Chỗ kém hơn MLX gốc

- **Đọc câu hỏi dài không nhanh hơn, có thể chậm hơn.** Ở đợt đầu, với 750 token: Qwen 144 so với 168 mili giây, TinyLlama 97 so với 105, SmolLM2 178 so với 224, Phi-4 362 so với 440. Ở đợt sau, với văn bản thật 710–746 token, chênh lệch chỉ còn 1–12% và khoảng dao động chồng lên nhau. Khi đọc nhiều token cùng lúc, trọng số phải được giải ra rồi mới nhân.
- **Chữ sinh ra không trùng hẳn MLX gốc.** Ở Qwen và Phi-4, câu hỏi đầu rẽ khác ngay từ token đầu tiên. Tôi đã so điểm số của bước đó: hai token tốt nhất của MLX gốc hoà nhau (Qwen) hoặc cách nhau đúng một nấc làm tròn 0,125 (Phi-4), và điểm số giữa các cách chạy lệch nhiều nhất 0,25. Đối chứng 16 bit cũng lệch MLX gốc chừng ấy. Vậy đây là thứ tự cộng và làm tròn của mã nhân, không phải sai trọng số. Nhưng nó có nghĩa là "không mất dữ liệu" đúng với trọng số, không đúng với từng chữ sinh ra.
- **Mở mô hình chậm nếu phải xếp lại lúc nạp:** 2,7–9,8 giây ở phép đo này. Số đo ngày 28/12 cho thấy ghi sẵn dạng này ra file thì mở trong 0,19 giây.
- **Lớn hơn file `.drea` 8%:** 11,35–11,40 bit mỗi trọng số so với khoảng 10,5 bit của drea. Dạng để chạy và dạng để cất là hai dạng khác nhau.

## Giới hạn của phép đo

- **Độ lệch không phải điểm chất lượng.** Tôi đo mức khác với mốc 32 bit trên ít văn bản, không chạy bộ đề kiểm tra kiến thức hay suy luận nào.
- **Bốn mô hình nhỏ, một máy, chỉ GPU.** Mô hình lớn hơn hoặc máy có bộ nhớ chậm hơn có thể cho tỉ lệ khác, nhưng 8 bit luôn đọc ít byte hơn dạng nén (8,5 so với 11,4 bit mỗi trọng số).
- **Một lần đo đã bị bỏ.** Máy ngủ giữa chừng khi đo Qwen và SmolLM2 lúc 14:27–17:22, có cặp lệch gần 2.000%. Tôi đo lại cả bốn mô hình và giữ máy thức; bảng trên là số đo lại.
- **Đợt sau chạy bằng pin,** đợt đầu cắm sạc. Qwen gốc đạt 82,1 và 83,0 token/giây, nên nguồn điện gần như không ảnh hưởng.
- **Trọng số đúng bản công bố:** mã băm của ba mô hình tải cấu hình hôm nay trùng mã trên Hugging Face.
- Chưa thử mô hình có ảnh, và ma trận có chiều rộng không chia hết cho 256.

## Điều này đổi gì

- **Hướng chạy mô hình từ dạng nén:** nên dừng. Người muốn nhanh và nhẹ có sẵn bản 8 bit tốt hơn ở cả hai mặt mà gần như không lệch. Chỗ duy nhất dạng nén hơn là khi bắt buộc đúng từng bit, ví dụ để đối chiếu hay tái lập kết quả; ở chỗ đó người ta thường cất bản gốc, và việc cất thì drea đã làm.
- **Với drea:** không đổi gì trong mã. Codec trọng số vẫn có ích cho việc cất và chuyển bản gốc 16 bit.

## Mã đo

Mã đo không nằm trong kho. Dạng nén dùng nguyên `ppw.c` và `mlx_ppw.py` của bản thử ngày 28/12, không sửa. Bản 8 bit và 4 bit tạo bằng `quantize_model` của `mlx_lm` 0.31.3 với nhóm 64 trọng số.

## Quyết định

Leo chọn ngày 29/12/2026: dừng hướng chạy mô hình từ dạng nén. Codec trọng số của drea dừng ở việc cất và chuyển file.
