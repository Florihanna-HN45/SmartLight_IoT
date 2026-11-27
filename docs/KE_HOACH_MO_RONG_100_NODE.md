# KIẾN TRÚC MỞ RỘNG 6 → 20 → 50 → 100 NODE

## Trạng thái mã hiện tại (không được nhầm lẫn)

| Lớp | 6 node | 20 / 50 / 100 |
|---|---|---|
| Web bố cục/bảng/sơ đồ/tìm kiếm/CSV | Có | Có; phân trang/bấm quy mô; có DEMO 100 |
| Web dữ liệu từ RTDB | Mảng nodes[0..5] | Adapter đã nhận arrays/objects đến 100; **chưa thử Cloud thật 100** |
| Firebase Database Rules | Chỉ `node<=5` | Mẫu future100 **chưa deploy** trong `reference_rules/` |
| ESP32 UART parser / Cloud | `nodes[6]`, lệnh 0..5 | **Chưa viết phần điều phối nhiều gateway hoặc 100 telemetry** |
| STM32 RF Mesh | `MESH_NODES=6`, uint8 bitmask, TTL10, 26B `0x04` | **Chưa hỗ trợ**. Cần protocol version mới + thử tải |

## Hướng triển khai khuyến nghị

**Không ghép 100 node nối tuyến chỉ bằng cách đổi `#define MESH_NODES 6` thành 100.** Lý do: mặt nạ 8-bit, cấu trúc mảng RAM, TTL, timeouts, hàng đợi UART, băng thông 433 MHz, số gói STATUS/ACK và tốc độ phản hồi của mạng bán song công đều phải thay đổi.

1. **Giai đoạn 6 → 20:** Tạo firmware RF `V5` tách hoàn toàn với `0x04`, hỗ trợ nodeID 0..19, bitset 3 bytes, dynamic TTL, thống kê per-hop RTT, anti-duplicate, kiểm tra RAM/Flash; kiểm tra mất Node 3/7/12 và khôi phục. Cân nhắc 2 Gateway / 2 phân đoạn RF thay vì 20-hop một đường.
2. **20 → 50:** Chia tuyến thành 3–5 phân đoạn (10–20 trạm/phân đoạn); mỗi Gateway ESP32-S3 quản lý một Node0, định danh `gatewayId`. RTDB nên có `fleet/{gatewayId}/nodes/{nodeId}` hoặc shard riêng để tránh ghi lại snapshot khổng lồ liên tục; Web gom trạng thái theo Gateway.
3. **50 → 100:** 5–10 Gateway/segment tùy điều kiện thực địa, điều phối lịch phát theo gateway, QoS retry/backoff, giới hạn tốc độ và phân quyền admin theo khu vực. Không giả định 100 trạm hoạt động với 1 CC1101 duy nhất.
4. **Cấu trúc Web:** Tách `displayCapacity`, `installedCapacity`, `gatewayId`, `hardwareCommandLimit` và `liveState`. Slot chưa lắp giữ màu xám, nút điều khiển disabled; không được hiển thị 100/100 online chỉ nhờ số chọn.
5. **Dữ liệu lịch sử:** Đừng ghi snapshot chứa 100 node mỗi 1 giây vào Firebase. Lưu dữ liệu bất thường ngay, telemetry theo min–max/mean và mẫu downsample; phân biệt dữ liệu thời gian thực/lịch sử.
6. **Bảo mật:** Các gateway có Device UID riêng; rules phân quyền qua `gatewayId`; chống replay và xác thực gói RF với khóa/nonce quản lý đúng cách, thay toàn mạng qua quá trình chuyển đổi có rollback.

## Thử tải bắt buộc

- PDR theo node và theo chặng, RTT P50/P95/P99; tỉ lệ lệnh thực sự `confirmed`; thời gian phát hiện node offline và phục hồi.
- Tỷ lệ va chạm khi đồng loạt 20/50/100 node gửi STATUS; số lần phát lại, queue overflow, pin và dòng ESP/G030.
- Network loss, Power cut, NTP chưa đồng bộ, Firebase throttling, 2 operator cùng điều khiển, lỗi cấu hình Rules.
- Không lấy số RTT/PDR của mạng SIC 8 trạm làm số liệu cho V4 6 trạm hoặc V5 100 trạm.

## Mẫu Rules 100 node

`firebase_web/reference_rules/database.rules.future100_UNTESTED.json` chỉ để nghiên cứu; **không được deploy** cho đến khi Gateway thực tế gửi số `maxNodes` chính xác và Node0/ESP đã hỗ trợ giao thức mở rộng và phân quyền Gateway mới.
