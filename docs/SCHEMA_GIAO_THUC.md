# HỢP ĐỒNG TƯƠNG THÍCH HỆ THỐNG

## RF
- **26 byte**, magic `0xA7`, version `0x04`; STM32 Node0–5 phải thống nhất version; không nạp V2 `0x03` vào một trong sáu node.
- CMD=1, STATUS=2, HOP_ACK=3, PROBE=4; CRC16-CCITT trong 2 byte cuối. CRC chỉ xác minh dữ liệu không lỗi bit, **không** chống người khác giả mạo.
- `status.flags`: bit0 (`1`)=lỗi dòng đèn, bit1 (`2`)=ADC đang hoạt động. *Không được* coi `flags=2` là đèn hỏng.
- STATUS `confirmed_seq` đúng theo lệnh với PWM khớp là cơ sở xác nhận thực thi; `HOP_ACK` chỉ xác nhận một chặng.

## UART giữa STM32 Node0 và ESP32
- USART2 PA2 TX→ESP GPIO18 RX, USART2 PA3 RX←ESP GPIO17 TX, chung GND, 115200/8N1/logic 3.3V.
- Frame `$PAYLOAD*HH\n`, `HH` là XOR chữ ASCII payload (không phải bảo mật).
- Lệnh xuống Node0: `C,requestId,node,pwm`, `M,requestId,CHASE|ALLON|ALLOFF|STOP`. Chế độ `AUTO` chỉ là Cloud command xử lý **nội bộ tại ESP32**; không truyền `M,AUTO` xuống Node0. ESP gửi tuần tự từng `C` theo lịch.
- Lệnh lên: `G,mode,radio,tx,ok,fail,offlineMask,linkDownMask,uptime`, `N,id,seen,online,pwm,vbat,iled,vdda,rssi,age,flags`, `A,requestId,accepted`, `D,requestId,node,pwm,success`.
- V4 ESP vẫn giới hạn `node 0..5`. Máy chủ không làm điều khiển RF trực tiếp, chỉ nhận và trả trạng thái.

## Firebase RTDB / Auth

```
streetlight/v1/telemetry          PUT Device (gateway, nodes[], updatedAt, maxNodes=6, counters...)
streetlight/v1/commands/{key}    PUSH Admin, type=node|mode, node/pwm hoặc mode, requestedBy, createdAt=serverTimestamp()
streetlight/v1/results/{key}     PUT Device, state, requestId, updatedAt
```

UID được quản lý trong Rules (`firebase_web/database.rules.json`) và Console; browser không chứa Device password; file bí mật `include/secrets.h` không nằm trong ZIP. `firebase-config.js` là cấu hình Web công khai (không chứa password).

## Trạng thái Web
- `confirmed`: Node0 nhận STATUS đúng node và PWM cho lệnh điều khiển riêng.
- `mode_requested`: Node0 đã chấp nhận lệnh chế độ; **chưa** bảo đảm 6 đèn đều thực thi.
- `failed_timeout`, `uart_ack_timeout`, `expired`, `gateway_offline`: không được hiển thị thành công.
- `updatedAt` quá 16 giây hoặc Gateway false: Web đánh dấu mất kết nối, không tin vào `online:true` cũ lưu trong RTDB.
- `maxNodes` chỉ thể hiện số node Gateway thật đang hỗ trợ, không bằng `capacity` do người dùng chọn trên Web.
