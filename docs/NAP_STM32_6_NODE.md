# NẠP STM32 V4 — Sáu node (RF Mesh Recovery V3 0x04)

## Không được bỏ qua bước xác định bo đang chạy

- Bộ này giữ **giao thức RF 26 byte magic 0xA7 / version 0x04**, KHÔNG phải firmware FAST8S V2 version 0x03 hoặc gói 16-byte Header + AES của repository SIC cũ.
- `stm32_cubeide` là **4 file Core_Src + 4 file Core_Inc + 6 app.h cấu hình node**, dùng ghép vào **project STM32CubeIDE/CubeMX đã tạo đúng chip STM32G030 và thiết lập GPIO/ADC/SPI/TIM3/USART2**; không phải gói tự chứa HAL, startup, linker script hay file `.ioc`. Nếu không có project CubeIDE gốc đúng phần cứng, không được nạp mù.
- Theo thiết kế dùng: PWM TIM3 CH1 (PB4); ADC INA180/điện áp dựa trên cấu hình CubeMX; CC1101 qua SPI1; UART USART2 PA2/PA3 chỉ Node0. Chân phần cứng thực tế xác nhận trên schematic/PCB, **không suy đoán chỉ từ tài liệu demo**.

## Sao lưu

1. Sao lưu toàn bộ CubeIDE project cũ và file `.elf/.hex/.bin` nếu có.
2. Trên từng bo ghi nhãn: Node 0, 1, 2, 3, 4, 5, phiên bản, ngày nạp.
3. Kiểm tra nguồn 3,3 V, GND, anten và pin 18650 trước cấp nguồn; không tháo anten khi CC1101 đang phát.

## Nạp lần lượt

1. Copy `Core_Inc/{app.h,cc1101.h,mesh_core.h,gateway_uart.h}` vào `Core/Inc` trong **bản sao** project STM32CubeIDE.
2. Copy `Core_Src/{app.c,cc1101.c,mesh_core.c,gateway_uart.c}` vào `Core/Src`. `gateway_uart.c` cần được build trong project.
3. Chọn Node X: Copy `NODE_CONFIGS/Node_X/app.h` ghi đè `Core/Inc/app.h` vừa copy. Mỗi node chỉ có **một** định nghĩa `APP_NODE_ID` tương ứng.
4. Node 0 cần USART2 115200 8N1; USART2 TX=PA2 → ESP GPIO18, RX=PA3 ← GPIO17, GND chung. Dùng UART logic 3,3 V; không nối nguồn 5 V vào GPIO.
5. CubeMX generated `main.c` phải gọi `App_Init()` **sau khi khởi tạo các peripheral** và `App_Run()` trong `while(1)`. Tất cả sáu node dùng cùng giao thức 0x04.
6. Kiểm tra code `gateway_uart.c` có `USART2_IRQHandler`. Nếu `stm32g0xx_it.c` đã có định nghĩa ISR, sửa theo phần chú thích `GW_UART_IRQ_IN_IT_C` trong source, đảm bảo **chỉ một ISR** và ISR gọi HAL_UART_IRQHandler.
7. Clean + Build; kiểm tra 0 errors, RAM/Flash không vượt target G030F6P6, không hardfault. Chỉ flash **một node tại một thời điểm** và chạy test.

## Logic thực tế

- Node 0 có UART và điều phối chase/manual/mode; Node 1–5 nhận CMD và trả STATUS.
- `confirmed` chỉ khi STATUS `confirmed_seq` và PWM phù hợp sau lệnh, không phải ACK trung gian.
- Hết hạn chờ end-node có thể báo timeout dù hop ACK thành công.
- LED fault: `APP_LED_OPEN_THRESHOLD_UA=0` (mặc định **chưa bật** do INA180 cần hiệu chuẩn). Trong STATUS, flag bit0 = LED current fault; bit1 = ADC_OK, bit này **KHÔNG phải lỗi**.
- V3 có PROBE xác minh link kề qua 2 ACK; bypass chỉ dùng khi có link phù hợp; không suy luận đường thực chỉ từ RSSI.

## Nghiệm thu 6 node

- Nạp Node0 trước, chạy LED Node0 và UART; kiểm tra G/N không lỗi XOR.
- Nạp hoặc kiểm Node1→5 riêng. Thử Node1 PWM70 và OFF, rồi 2→5, mỗi lệnh chờ STATUS phù hợp.
- Chạy CHASE 70% 3 vòng; đo chênh thời gian, không được hai đèn cùng sáng quá thời gian thử.
- Ngắt Node3, ghi thời gian Node2/Node4 bypass và trạng thái Node5; bật Node3 lại, xác minh PROBE/rejoin.
- Rút đèn LED có kiểm soát và đo dòng INA180; hiệu chuẩn ngưỡng bằng V_shunt và gain INA180 đúng variant, không copy `ADC<62`/`R=33 ohm` từ báo cáo SIC.

## Tham số thường dùng

`APP_LED_CHASE_PCT=70`, `APP_LED_HOLD_MS=350`, `APP_ACTION_TIMEOUT_MS=8000`, `APP_LED_FAILSAFE_MS=45000`, `APP_TELEMETRY_MS=20000` (bản bridge trong gói hiện tại). Phải đọc lại code nếu thay biến để tránh mất đèn do failsafe.
