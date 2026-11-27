# DANH MỤC NGHIỆM THU BẢN SCADA V4

**Không ghi số liệu SIC cũ vào cột kết quả V4.** File source đã có bài test phần mềm; phần cứng cần ghi log/ngày/cấu hình test, ảnh LED và Serial. Có thể dùng sheet trong `SMART_STREET_MASTER_FINAL_PREP_2026-11-25.zip` của hồ sơ cũ để ghi chi tiết hơn.

## G0 — Baseline và rollback

- [ ] Ghi phiên bản RF đang nạp Node0..5, ảnh/wiring từng bo, Backup hex/elf.
- [ ] Sao lưu firmware ESP32 cũ + `secrets.h` (chỉ máy cá nhân); lưu snapshot Rules Firebase đã Publish.
- [ ] Ghi công cụ CubeIDE/PlatformIO và dung lượng Flash/RAM; không dùng mặc định giả định `APP_NODE_ID`.

## G1 — UART / ESP / Cloud

- [ ] G/N frame từ Node0 sang ESP tăng liên tục, UART BAD=0 sau 15 phút.
- [ ] ESP STA kết nối Wi-Fi Internet, AP riêng vẫn hoạt động; không lộ password trong log.
- [ ] Telemetry RTDB `streetlight/v1/telemetry` cập nhật `updatedAt`, `maxNodes=6`.
- [ ] Device User chỉ được ghi telemetry/results, Admin User chỉ được push command, không được ghi đè kết quả.
- [ ] Tắt Wi-Fi Internet 2 phút, đảm bảo ESP/Node0 không treo; khôi phục mạng và lên Cloud lại.

## G2 — Điều khiển end-to-end

- [ ] Đăng nhập Admin mới; thử sai 5 lần => khóa local 60 giây; nút reset password gửi yêu cầu.
- [ ] Node 0,1,2,3,4,5 lần lượt PWM0,20,50,70,100 theo tình trạng an toàn phần cứng.
- [ ] Firebase `commands` có yêu cầu; `results` chỉ `confirmed` khi có D/STATUS thật.
- [ ] Ngắt Node 5, gửi lệnh: không được hiện `confirmed` nếu node không trả STATUS.
- [ ] Thử ALLON70, ALLOFF, CHASE70, STOP: `mode_requested` không tự động tô thành công cho 6 đèn.
- [ ] Chỉ Web Admin điều khiển; đăng nhập Device trên Web bị Rules từ chối write; không xóa Rules.
- [ ] 2 tab đồng thời phát lệnh: không crash và có kết quả minh bạch (kiểm tra hàng đợi).

## G3 — RF và hồi phục

- [ ] Chạy đèn đuổi tối thiểu 30 phút, đếm thành công/thất bại, ghi vòng chase, quá dòng/nhiệt.
- [ ] Tắt Node 1 / 2 / 3 / 4 lần lượt, kiểm tra bypass và node cuối vẫn có phản hồi nếu có đường vô tuyến.
- [ ] Cấp lại nguồn từng node, PROBE/rejoin, không quay lại tuyến hỏng quá sớm.
- [ ] Tách anten/che chắn theo quy trình an toàn để đo RSSI và PDR, không dùng thử phát khi không gắn anten.
- [ ] Đo RTT P50/P95, timeout, số retry thực tế cho các khoảng cách và công suất từng chặng.

## G4 — Cảm biến và bảo trì

- [ ] Đo điện trở shunt thực tế, variant gain INA180 và mức offset ADC; đối chiếu đồng hồ đo dòng/áp ngoài.
- [ ] Chạy ở PWM 20/50/70/100; xác định dòng mẫu, nhiễu PWM/ADC, threshold phù hợp.
- [ ] Tách bit0 `FAULT_CURRENT` và bit1 `ADC_OK`; có cảnh báo sai khi firmware chưa hiệu chuẩn hay không?
- [ ] Chỉ bật cảnh báo đứt tải trong firmware khi có ngưỡng đã hiệu chuẩn và test nhiễu/nguồn chập chờn.

## G5 — Web/UI và mở rộng

- [ ] Web Hosting thật mở được trên PC và điện thoại 4G; Chrome Ctrl+F5 tải tệp mới.
- [ ] Tìm node, lọc, phân trang, tab, xuất CSV, biểu đồ phiên, reset password, responsive.
- [ ] `?demo=20/50/100` có cờ DEMO và **không ghi** Firebase.
- [ ] Chỉ sau khi nạp ESP mới và Rules AUTO, thử bật AUTO tại 17:59/18:00, 21:59/22:00 và các mốc ban đêm với mô phỏng thời gian an toàn; không để đèn thật phát sáng ngoài giờ ngoài dự kiến.
- [ ] Mất Internet sau NTP: ESP vẫn gửi C theo lịch; khởi động mới khi chưa có NTP thì scheduler không tự chạy.
- [ ] Lệnh thủ công Admin/AP tắt AUTO và không bị lịch ghi đè trong cùng khung giờ.
- [ ] Chọn 20/50/100 trên Web thật: node chưa có phần cứng hiển thị xám, không bật nút SET.
- [ ] Dùng dataset 100 node giả lập để thử rendering và bộ nhớ trình duyệt; không gọi đây là thử tải RF 100 node.

## G6 — Bàn giao và trình bày

- [ ] Hoàn thiện sơ đồ khối ESP32 thay RPi, lưu đồ UART + RF + Firebase, bảng phân quyền và lỗi đã giải quyết.
- [ ] Bảng BOM, thông số nguồn, thời gian phản hồi, PDR/RTT, độ chính xác đo dòng, nhận xét sai số.
- [ ] Các giả thuyết chưa chứng minh được ghi rõ là dự kiến, không công bố là kết quả đo thực tế.
