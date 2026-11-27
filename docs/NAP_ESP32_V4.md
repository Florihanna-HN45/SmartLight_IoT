# NẠP ESP32-S3 GATEWAY / ESP-IDF không dùng trong gói này

## Project

Mở **thư mục `esp32_platformio`** từ bộ V4 bằng VS Code + PlatformIO (đúng board `esp32-s3-devkitc-1`, framework Arduino trong `platformio.ini`). Nếu bo thực khác, sửa board environment theo bo thật, không ép nạp sai target.

1. Copy `include/secrets.example.h` thành `include/secrets.h`. Giữ file này **riêng trên máy**, không tải lên chat/repository/web.
2. Điền `WIFI_SSID`, `WIFI_PASS`, `FIREBASE_API_KEY`, `FIREBASE_DATABASE_URL`, `FIREBASE_DEVICE_EMAIL`, `FIREBASE_DEVICE_PASSWORD` từ dự án đã chạy.
3. Điền thêm `LOCAL_AP_SSID`, `LOCAL_AP_PASSWORD`, `LOCAL_ADMIN_USER`, `LOCAL_ADMIN_PASSWORD`. Dùng mật khẩu mạnh, không giữ chuỗi `CHANGE_ME_...`.
4. Build/Upload/Monitor 115200. ESP cần Internet để Firebase và đồng bộ NTP. Local AP chạy độc lập tại 192.168.4.1.
5. Dây Node0→ESP: STM PA2 TX→ESP GPIO18 RX, STM PA3 RX←ESP GPIO17 TX, GND chung. GPIO dùng logic 3.3 V.
6. Kiểm tra log: `UART bytes`, `G`, `N`, `A`, `D`, `BAD=0`; STA có IP, Firebase Device signed in; dữ liệu RTDB cập nhật. Nếu UART không có byte, ưu tiên dây và UART config; nếu bytes>0 mà BAD>0 xem checksum/baud/GND; nếu login Firebase lỗi xem Device email/API key/DB URL/NTP.
7. Chỉ sau đó mở Web Cloud và thử Node1 PWM70. Khi nhận `mode_requested`, đó chỉ là Node0 chấp thuận chế độ, không phải xác nhận từng LED.

## Điểm nâng cấp V4 so với source Gateway V1

- Telemetry thêm `maxNodes:6`, `protocol:"RF_0x04_26B"`, `gatewayType:"ESP32-S3"` để Web biết **giới hạn phần cứng thật**, không nhầm 100 slot trình duyệt.
- Local AP tên/mật khẩu lấy từ `secrets.h`; `POST /api/control` và `/api/mode` dùng Basic Auth `LOCAL_ADMIN_*` thay vì để ai có quyền vào AP cũng điều khiển. **Basic Auth qua HTTP không bảo đảm bảo mật nếu AP bị xâm nhập**, không mở cổng router public. Giữ STA Firebase qua HTTPS.
- Poll lệnh Cloud giữ tối đa 50 lệnh gần nhất. Gói lệnh vẫn theo `C,id,node,pwm`/`M,id,mode`; giới hạn Node 0..5.
- Vẫn dùng NVS `lastKey`, Cloud Result chờ UART A/D; không báo `confirmed` trước khi có D thành công từ Node0.

## Rollback

Khi ESP mới gặp lỗi, hãy quay lại firmware Gateway V1 cũ và khôi phục cấu hình Wi-Fi/Firebase **riêng của bạn**. Không đồng thời nạp lại sáu node để debug một lỗi Gateway. Không xóa dữ liệu RTDB hay Rules chỉ để thử lại.

## Chưa có

- Scheduler AUTO cố định 5 mốc giờ có trong V4; chỉ kích hoạt bằng Web Admin khi Rules đã cho phép `mode=AUTO`. Mốc GMT+7: 00:00→40%, 04:30→60%, 05:30→0%, 18:00→100%, 22:00→70%. ESP ghi `smart_sched/enabled` trong NVS, dùng NTP để xác định giờ, gửi C từng node, không phụ thuộc trình duyệt. Khi mất Internet sau khi đã đồng bộ đồng hồ, lịch vẫn tiếp tục; khi mới bật nguồn không có thời gian hợp lệ, lịch **không chạy**. Lệnh thủ công từ Web/AP sẽ tắt AUTO. Chỉ thử sau khi đã bảo đảm xác nhận STATUS thực từ từng node.
- Cơ chế queue đảm bảo không mất kết quả khi mất điện giữa lúc xử lý chưa kiểm chứng; cần test power-cut thực.
- Không có AES/CMAC bảo mật RF; chỉ TLS cho kênh ESP32–Firebase và WPA cho AP.
