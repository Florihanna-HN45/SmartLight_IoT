# Release V4.1 — 2026-11-26

## Thay đổi từ các nguồn trước

- Giữ `stm32` Node 0..5 và Gateway UART bridge từ bộ `SMART_STREET_LIGHT_GATEWAY_ESP32S3_STM32_V1` (RF `0x04`, 26 byte), **không trộn Mesh V2 `0x03`**.
- Giữ ESP32-S3 `SMART_STREET_FIREBASE_GATEWAY_V1` đã từng được người dùng kiểm tra thực tế qua Wi-Fi và Firebase, bổ sung `maxNodes=6` cho telemetry, cấu hình AP/local HTTP trong `secrets.h`, Basic Authentication cho local control và giới hạn đọc 50 lệnh Cloud gần nhất.
- Viết lại Web SCADA sáng theo ảnh mẫu LumiLink: sơ đồ tuyến, bảng, inspector, filter, phân trang, biểu đồ phiên, alerts, audit kết hợp Firebase commands/results, demo 6/20/50/100, CSV, dark mode, login/reset/cooldown.
- Sửa lỗi quan trọng trong hiển thị: `faultFlags=2` nghĩa **ADC_OK**, không phải `FAULT_CURRENT`. Đếm lỗi LED chỉ khi `(flags & 1) != 0`.
- `rssi=-127` là không rõ/không có mẫu, không tự đánh dấu RF yếu.
- Tách `displayCapacity` (6/20/50/100) và `installedCapacity` (`telemetry.maxNodes`, hiện 6). Không cho điều khiển slot chưa lắp.
- Không đưa Device Firebase password, Wi-Fi password hay `secrets.h` vào gói. `firebase-config.js` không được ghi đè từ ví dụ.
- Đưa Rules hiện có theo ba UID Admin cũ, Admin mới, Device vào `database.rules.json` để tham khảo. Khi deploy V4 chỉ dùng `--only hosting`; Rules tương lai nằm riêng trong `reference_rules`.

## Giới hạn

- **AUTO đã có mã trên ESP32-S3**: 5 mốc cố định GMT+7; NVS lưu chế độ, đồng hồ đã đồng bộ NTP cho phép tiếp tục chạy khi mất Wi-Fi. Lệnh theo lịch được phát tuần tự qua UART cho sáu node. Kết quả `schedule_enabled` chỉ xác nhận bật lịch, không phải xác nhận từng đèn. Lõi giờ đã qua unit test; **chưa kiểm tra mạch thật** và chưa chỉnh lịch trên Web.
- **Chưa có** lịch sử Cloud dài hạn, RF AES/CMAC, backend RF 20/50/100 node thực tế, bảo vệ 5 lần sai mật khẩu phía máy chủ, bộ hiệu chuẩn INA180 và đo đạc RF thực địa. Bản Web mở rộng số slot **khác** với việc hỗ trợ 100 node RF thật. Không cam kết độ mượt, thời gian phản hồi hoặc PDR của hệ thống vật lý khi chưa đo.
