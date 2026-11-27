# V4 OFFLINE TEST RESULTS — 2026-11-26

Các thử nghiệm đã chạy trong môi trường tạo bộ mã. **Không bao gồm bài Build PlatformIO trên board, Build STM32CubeIDE với HAL thật hoặc test với 6 PCB/anten/đèn thực tế.**

| Kiểm tra | Kết quả |
|---|---|
| 6 cấu hình STM32 `APP_NODE_ID=0..5` (gcc syntax, HAL mock) | PASS |
| `mesh_core.c`: 6 node xuôi/ngược, Node3 bypass, rejoin qua PROBE, CRC reject, không ACK giả | PASS |
| Random RF loss 12%, 120 vòng mô phỏng | PASS mô phỏng (không phải PDR thực địa) |
| UART frame G/N/A/D, command, ALLON | PASS trên giả lập |
| Web `app.js` và `model.mjs` Node syntax | PASS |
| Web `model.mjs`: 6/20/50/100, dữ liệu cũ, node chưa lắp, cờ lỗi bit0/ADC_OK bit1, CSV | PASS |
| Kiểm tra cross-file DOM ID, Firebase Rules JSON, Node configs, secrets không đóng gói | PASS |
| Giao diện desktop/mobile qua trình duyệt thật và Firebase Hosting | **CHƯA NGHIỆM THU** |
| ESP32-S3 firmware PlatformIO trên bo thật | **CHƯA BUILD/NẠP** |
| 6 STM32 trên RF thực, PWM/INA180/ACK | **CHƯA NẠP/ĐO LẠI V4** |
| Lịch AUTO lõi UTC+7 (mốc giờ, chuyển ngày) | PASS unit test, chưa chạy ESP32/STM32 thật |
| RF AES, RF 20/50/100 trạm thực | **CHƯA TRIỂN KHAI** |

Test bằng `bash scripts/test_all.sh`; xem `docs/NGHIEM_THU.md` để lập biên bản test thật trước bảo vệ đồ án.
