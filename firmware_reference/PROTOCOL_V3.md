# Giao thức Mesh V3 — RF version `0x04`

**Sử dụng riêng cho sáu bo V3**. Gói RF 26 byte, CRC16-CCITT của firmware trên byte 0..23 và CRC CC1101 ở phần radio. CRC không phải bảo mật hoặc xác thực người gửi.

| Offset | Byte | Nội dung |
|:--:|--:|---|
| 0 | 1 | Magic `0xA7` |
| 1 | 1 | Version `0x04` (V2 cũ dùng `0x03`) |
| 2 | 1 | Type: CMD=1, STATUS=2, HOP_ACK=3, PROBE=4 |
| 3 | 1 | Origin |
| 4 | 1 | Destination |
| 5 | 1 | Next hop (địa chỉ node nhận trực tiếp) |
| 6 | 1 | Previous hop |
| 7..8 | 2 | Sequence (little endian) |
| 9 | 1 | TTL tối đa 10 |
| 10 | 1 | Flags (bypass = 1) |
| 11 | 1 | PWM (%) |
| 12..13 | 2 | Battery (mV) |
| 14..15 | 2 | LED current (µA) |
| 16..17 | 2 | VDDA (mV) |
| 18 | 1 | RSSI (int8) |
| 19 | 1 | Flags sensor/fault |
| 20..21 | 2 | STATUS: command sequence ACK; HOP_ACK: echo src & original type |
| 22 | 1 | Path mask hoặc ACK target ID |
| 23 | 1 | Boot tag (phân biệt một số lần khởi động, không chống phát lại an toàn) |
| 24..25 | 2 | CRC16-CCITT LE |

## Liên kết hồi phục

Node kề nhau gửi PROBE loại 4 trực tiếp (không được relay), PROBE không đổi PWM và không có telemetry. Node được nhắm tới trả HOP_ACK với echo chính xác origin/type/sequence/tag. Hai phản hồi hợp lệ liên tiếp xác nhận link đã phục hồi.

Cấu hình ứng dụng: `APP_LED_CHASE_PCT=70`, `APP_LED_HOLD_MS=450`, `APP_ACTION_TIMEOUT_MS=8000`, `APP_OFFLINE_RETRY_MS=10000`. Thông số tầng hop: `MESH_RETRIES=3` (ba lượt phát tổng cộng), `MESH_RETRY_MS=220`, `MESH_PROBE_INTERVAL_MS=2000`, `MESH_RECOVERY_ACKS=2`.

**Phản hồi thực tế của node đích** là STATUS chứa `confirmed_seq` trùng với lệnh. PROBE_ACK chỉ chứng minh link kề đang hoạt động; không thay cho trạng thái LED của node đích. Nếu không có STATUS, Node 0 không đánh dấu lệnh thành công.
