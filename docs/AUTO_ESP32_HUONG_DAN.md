# CHẾ ĐỘ TỰ ĐỘNG (AUTO) — ESP32-S3 V4

**Đây là mã nguồn scheduler thực trên ESP32, không phải bộ hẹn giờ trình duyệt.**

## Cách kích hoạt

1. Sau khi Backup và nạp Gateway ESP32 V4 thành công, kiểm tra telemetry có `supportsAutoSchedule:true`.
2. Backup Rules đang Publish, cập nhật Rules từ `firebase_web/database.rules.json` nếu đã đối chiếu đúng ba UID Admin cũ/Admin mới/Device và các quyền ghi/đọc. Quy tắc mới chỉ bổ sung `mode=AUTO`, giữ giới hạn node 0..5. Publish.
3. Trên Web V4 chọn **TỰ ĐỘNG THEO LỊCH**. Lệnh được ghi Firebase; Gateway xác nhận trạng thái `schedule_enabled`. Đây là xác nhận **bật lịch**, không phải ACK từng đèn.
4. ESP ghi cờ AUTO trong NVS, tính giờ GMT+7 trên đồng hồ NTP. Nó phát lần lượt 6 lệnh `C` xuống Node0 theo khung giờ đang có; mỗi lệnh vẫn phải đi qua trạng thái A/D.
5. Chọn một lệnh thủ công khác (PWM, ALLON, ALLOFF, CHASE hoặc STOP) để tắt AUTO.

## Mốc hiện có

| Giờ VN | PWM |
|---|---:|
| 00:00 | 40% |
| 04:30 | 60% |
| 05:30 | 0% |
| 18:00 | 100% |
| 22:00 | 70% |

Không có DST ở Việt Nam. Múi giờ được tính trong `scheduler_core.h` qua offset +420 phút. Chỉ cần thay schedule khi kiểm thử xong và đánh giá phù hợp điều kiện an toàn thực tế.

## Điều kiện an toàn

- Khởi động mà chưa đồng bộ thời gian từ Internet: **không tự điều khiển** cho đến khi đồng hồ hợp lệ.
- Nếu mất Internet sau khi đã đồng bộ, đồng hồ ESP vẫn chạy và Auto tiếp tục; cần đo drift/khởi động thực tế.
- Web phải hiện `supportsAutoSchedule:true` mới cho bật AUTO; Web-only deploy lên Gateway cũ sẽ khóa nút.
- Không cho rằng `schedule_enabled` là xác nhận sáu đèn đã sáng.
- Việc bật Auto trên phần cứng thật cần thử an toàn với bóng công suất thấp/sa bàn trước, có công tắc ngắt nguồn.
- Chưa chỉnh lịch trực tiếp từ Web. Đó là mục tiêu nâng cấp sau.
