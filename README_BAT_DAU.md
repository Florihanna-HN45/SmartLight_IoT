# SMART STREET LIGHT / LUMILINK SCADA V4 — HỒ SƠ MÃ NGUỒN TÍCH HỢP

> **Đọc trước khi nạp/deploy.** Bản V4 tích hợp mã STM32 RF V3 (`0x04`, 26 byte), bridge UART Node 0, ESP32-S3 Firebase và Web SCADA thiết kế lại. Các phần **đã qua kiểm tra tĩnh/mô phỏng** được phân biệt với những phần **chưa thử trên mạch thật**. Không có bảo đảm hoạt động tuyệt đối nếu chưa nạp, thử trên phần cứng/sơ đồ nguồn/anten chính xác.

## 1. Chức năng đã có trong source

- **6 STM32G030/CC1101 Node 0–5:** 6 cấu hình `APP_NODE_ID`; PWM; ADC/INA180; thu/phát RF 26 byte V3; CRC16; retransmit, bypass, PROBE và recovery; đèn đuổi 70%; phản hồi CMD dựa trên STATUS thực từ node đích. **Chưa có AES/CMAC**. Phát hiện đứt bóng tự động chưa bật vì cần đo/hiệu chuẩn đúng INA180.
- **Node 0 UART bridge:** `C,id,node,pwm`, `M,id,CHASE|ALLON|ALLOFF|STOP` và các frame `G/N/A/D`; 115200 8N1, XOR và giới hạn một lệnh active.
- **ESP32-S3:** AP+STA, Web nội bộ, UART GPIO18 RX/GPIO17 TX, Firebase Auth Device qua REST HTTPS có xác minh chứng chỉ, polling command, ghi telemetry/results, NVS lastKey, lệnh hết hạn không thực thi, xác thực HTTP Basic cho API điều khiển nội bộ. **Lịch AUTO 5 mốc GMT+7** lưu NVS, gửi C từng node, có unit test logic giờ; chỉ bật sau nghiệm thu ESP thật.
- **Web SCADA V4:** giao diện giống cấu trúc ảnh mẫu; login/reset password; 5 lần nhập sai thì giao diện khóa 60 giây (localStorage); dashboard; sơ đồ tuyến, bảng, biểu đồ *trong phiên*, cảnh báo, bảng lệnh+result, CSV, điều khiển riêng và mode; chế độ DEMO riêng và cấu hình **6/20/50/100 node hiển thị**.

**GIỚI HẠN QUAN TRỌNG:** Chọn 20, 50, 100 trong Web **KHÔNG** biến sáu bo STM32 thành mạng RF 100 trạm. Firmware STM32, parser ESP32 và Firebase Rules dùng thật đang hỗ trợ `0..5`. Các slot cao hơn hiển thị *chưa lắp* và bị khóa nút điều khiển. Để điều khiển 100 trạm thực cần thêm phần cứng, đổi giao thức/định tuyến, chia Gateway và đo PDR/RTT; xem `docs/KE_HOACH_MO_RONG_100_NODE.md`.

## 2. Cây thư mục

```
stm32_cubeide/            source STM32 V3 cho sáu node, copy vào project CubeIDE gốc
  Core_Inc/, Core_Src/, NODE_CONFIGS/Node_0..Node_5/
esp32_platformio/          project ESP32-S3 PlatformIO hoàn chỉnh (trừ secrets.h)
  include/{secrets.example.h,scheduler_core.h}, src/{main.cpp,cloud_link.cpp,web_ui.h}
firebase_web/
  public/{index.html,style.css,app.js,model.mjs,firebase-config.example.js}
  database.rules.json     quy tắc chính hiện hành theo UID do bạn cung cấp
  firebase.json
  reference_rules/        tài liệu, KHÔNG tự động deploy
scripts/                  chạy deploy và test
preview/                  để ảnh xem trước nếu tự dựng
firmware_reference/       RF V3 đặc tả

tests/                    mô phỏng RF, UART và Web model
```

## 3. Thứ tự làm an toàn

1. **Backup** thư mục CubeIDE của **từng node**, `esp32_platformio`, `firebase_web` thực tế và **Rules đang Publish** trong Firebase Console. Ghi lại HEX/ELF và tên phiên bản đang nạp từng bo. Không thay đồng thời tất cả.
2. **Web trước:** Copy `index.html`, `style.css`, `app.js`, `model.mjs` từ `firebase_web/public/` V4 vào `firebase_web/public/` V1 trên máy; **giữ nguyên `firebase-config.js` đang hoạt động**. Chạy `firebase deploy --project iot-light-a2223 --only hosting` từ thư mục `firebase_web` sau khi sao lưu. Không deploy Rules trong bước này.
3. **Kiểm thử Web:** Truy cập `https://iot-light-a2223.web.app` dùng Admin mới; refresh Ctrl+F5; kiểm tra 6 node; thử lệnh Node1 70%, chờ `confirmed` và LED thật. Kiểm tra mode `mode_requested` không bị nhầm với ACK từng node.
4. **ESP32 nâng cấp:** Đọc `docs/NAP_ESP32_V4.md`. Tạo `esp32_platformio/include/secrets.h` từ template và điền Wi-Fi/Firebase Device thật cùng mật khẩu AP/local admin mạnh. PlatformIO Build/Upload; kiểm tra UART/Cloud trước khi thử lệnh.
5. **STM32:** Giữ firmware 6 node đang chạy nếu vẫn tương thích `0x04`. Chỉ dùng nguồn trong `stm32_cubeide/` khi cần nạp lại/thay đổi. Đây là **các file nguồn drop-in**, không phải một project CubeMX tự sinh đầy đủ startup/HAL. Xem `docs/NAP_STM32_6_NODE.md`.
6. **Đo/hiệu chuẩn:** Sai số dòng/áp, PDR/RTT, 6 trường hợp mất node trung gian, báo lỗi tải, các chế độ; ghi bằng chứng, không sao chép benchmark SIC cũ.

## 4. Kiểm thử offline

```bash
bash scripts/test_all.sh
```

Windows nếu không có Bash:

```bat
node --test tests\web_model.test.mjs
python tests\integration_check.py
```

Kết quả chỉ xác minh logic phần mềm; **chưa có test board** và không có toolchain PlatformIO/STM32CubeIDE hoàn chỉnh tại môi trường tạo bộ mã.

## 5. Demo không điều khiển thật

Mở terminal trong `firebase_web/public`:

```bat
python -m http.server 8088
```

- `http://localhost:8088/?demo=1` — demo 6 node
- `http://localhost:8088/?demo=20` — demo 20 node
- `http://localhost:8088/?demo=50` — demo 50 node
- `http://localhost:8088/?demo=100` — demo 100 node

**DEMO được gắn nhãn và không khởi tạo Firebase, không gửi lệnh thật.** Không dùng địa chỉ `?demo=` để đánh giá phần cứng.

## 6. Hiện chưa hoàn thiện/không được tuyên bố đã chạy thật

- AUTO theo mẫu cố định SIC đã có trong ESP32-S3: 5 mốc GMT+7, lưu cờ bật/tắt vào NVS và chạy kể cả khi đóng trình duyệt hoặc mất Internet **nếu ESP đã đồng bộ NTP trong lần khởi động đó**. Chỉ bật khi đã cập nhật Gateway V4, Publish Rules mới cho mode AUTO và qua test phần cứng. Chưa hỗ trợ sửa các mốc lịch trên Web hoặc điều phối 100 node.
- Chưa triển khai backend RFID/IAM hoặc khóa 5 lần sai ở **server**. Web chỉ khóa 60 giây trong một trình duyệt, cần Firebase App Check/server policy nếu triển khai thực tế.
- Chưa triển khai AES/CMAC trên RF V3. CRC/XOR không phải xác thực chống giả mạo.
- Chưa lưu lịch sử viễn trắc dài hạn trên Firebase; biểu đồ Web là mẫu trong một phiên.
- Chưa hỗ trợ **điều khiển RF thật >6 node**. Không dùng kết quả mô phỏng 100 node làm số liệu thực địa.

Công việc còn lại và chỉ tiêu kỹ thuật: `docs/KE_HOACH_MO_RONG_100_NODE.md`, `docs/NGHIEM_THU.md`, `docs/KE_HOACH_HOAN_THIEN.md`.
