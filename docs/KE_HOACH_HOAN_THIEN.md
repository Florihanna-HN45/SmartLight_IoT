# KẾ HOẠCH ĐỂ ĐẠT “CHẠY ỔN ĐỊNH VÀ MƯỢT MÀ”

Mục tiêu cuối cùng là **không dựa vào việc demo một lần**. Mỗi mốc phải có code, config, log, thử tải và rollback.

## P0 — Điều khiển Internet 6 node (ưu tiên số 1)

- Nạp/bảo tồn đúng sáu bản Mesh V3 `0x04`, đối chiếu Node0 bridge, thử bảng G/N/A/D UART.
- Web Firebase Hosting V4, Admin UID mới, Rules cập nhật, Device Firebase tách biệt.
- Node1..5 PWM70 và lệnh OFF có `confirmed` và thay đổi vật lý; test Node5 offline không xác nhận giả.
- **Chỉ sau khi P0 đạt** mới nâng Gateway hoặc Node. Nếu không đạt rollback thành V1/V3 đang chạy.

## P1 — Độ tin cậy và hiệu năng

- Test 30–60 phút, RF retry/bypass/rejoin, Wi-Fi outage, mất điện từng node, UART đóng khung lỗi.
- Định lượng PDR/RTT; giới hạn thời gian Web phản hồi/refresh theo đo thực; watchdog cấu hình sau khi xác định loop blocking.
- Kiểm tra bảo mật local AP và Firebase Device credentials.

## P2 — Bảo trì cảnh báo chính xác

- Hiệu chuẩn INA180 trên tải thực tế, tách cờ `ADC_OK` và lỗi dòng, chống báo giả 3 mẫu liên tiếp.
- Tạo event history lưu cloud có lưu lượng giới hạn và Rules read/write theo role.
- Cân nhắc cảnh báo qua email/notification qua backend được phép, không nhúng khóa service account vào Web/ESP.

## P3 — Tự động hóa ESP32 không phụ thuộc trình duyệt

- Scheduler lưu NVS + đồng bộ NTP + điều khiển theo hồ sơ thời gian; admin tùy chỉnh qua RTDB settings, Rules kiểm soát role.
- Offline Wi-Fi: ESP vẫn có lịch khi đồng hồ hợp lệ; trạng thái thủ công/khẩn cấp ưu tiên hơn lịch. Các lệnh cũ không được replay sau khi khôi phục mạng.
- Tạo bộ test trạng thái thời gian, DST/múi giờ, thời điểm đổi ngày, mất NTP/khởi động offline, đồng thời Web gửi manual.
- **Đã có lõi lịch cố định ESP32 theo UTC+7** với 5 mốc và cờ NVS; kiểm thử logic thời gian trên máy tính đã PASS. Chưa có sửa lịch linh hoạt từ Web, chưa đo độ chính xác NTP và tác động trên sa bàn thật.

## P4 — Đo và phân tích dữ liệu

- Lưu mẫu telemetry định kỳ có giảm mẫu, biểu đồ 24h/7 ngày, thống kê tiết kiệm điện có nguồn từ đo I, V, P (nếu đủ đo).
- Cảnh báo sụt dòng tăng dần phải có baseline theo PWM, nguồn và môi trường; không kết luận tuổi thọ chỉ từ một mẫu I.

## P5 — 20/50/100 RF node thật

- Version RF mới có cấu trúc ID/routing/TTL dài hạn, chia 5–10 Gateway/segment; giới hạn tốc độ, phân đoạn, anti-replay.
- Mô phỏng rồi kiểm thử 20 node vật lý trước; chỉ mở rộng quyền command trong Rules sau khi Gateway gửi đúng `maxNodes`.
- Dữ liệu dạng shard per gateway thay vì PUT toàn bộ 100 node liên tục.

## P6 — Bảo mật RF chính thức

- Phát triển giao thức mới có AES-CTR+CMAC hoặc AEAD có authentication, nonce/counter chống replay, key rotation và test tamper.
- Không dùng trực tiếp packet của báo cáo SIC nếu không khớp RF `0x04` hiện tại; phải version bump và nạp theo quy trình rollback.
