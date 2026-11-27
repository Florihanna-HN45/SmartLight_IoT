/**
 ******************************************************************************
 * @file    cc1101.h
 * @brief   Driver CC1101 (module E07-M1101D) cho STM32G030F6P6 + HAL
 *
 * Đấu nối theo sơ đồ nguyên lý:
 *   SPI1 : PA5 = SCK, PA6 = MISO (cũng là GDO1), PA7 = MOSI
 *   PA4  : CSN (GPIO output)
 *   PA0  : GDO0 (GPIO input)  -> =1 từ lúc gửi/nhận xong sync word đến hết gói
 *
 * Cấu hình radio: 433.92 MHz, GFSK, 38.4 kBaud, dev ~19 kHz, RX BW ~100 kHz,
 * gói độ dài biến đổi, whitening + CRC16 phần cứng. Thạch anh 26 MHz.
 ******************************************************************************
 */
#ifndef CC1101_H
#define CC1101_H

#include "main.h"
#include <stdint.h>

/* ---- Chân (đổi ở đây nếu vẽ lại mạch) ------------------------------------ */
#define CC1101_CS_PORT      GPIOA
#define CC1101_CS_PIN       GPIO_PIN_4
#define CC1101_MISO_PORT    GPIOA
#define CC1101_MISO_PIN     GPIO_PIN_6
#define CC1101_GDO0_PORT    GPIOA
#define CC1101_GDO0_PIN     GPIO_PIN_0

/* Độ dài payload tối đa (không tính byte length, CRC, RSSI, LQI) */
#define CC1101_MAX_PAYLOAD  40U

/* ---- Công suất phát @433 MHz (giá trị PATABLE theo datasheet TI) --------- */
#define CC1101_PA_M20DBM    0x0E
#define CC1101_PA_M10DBM    0x34
#define CC1101_PA_0DBM      0x60
#define CC1101_PA_P5DBM     0x84
#define CC1101_PA_P10DBM    0xC0
#ifndef CC1101_TX_POWER
#define CC1101_TX_POWER     CC1101_PA_0DBM   /* test để bàn: 0 dBm / -10 dBm là đủ */
#endif

/* MARCSTATE */
#define CC1101_STATE_IDLE   0x01U
#define CC1101_STATE_RX     0x0DU

typedef struct {
    uint8_t  len;                          /* số byte payload */
    uint8_t  data[CC1101_MAX_PAYLOAD];
    int16_t  rssi_dbm;                     /* RSSI của gói vừa nhận (dBm) */
    uint8_t  lqi;                          /* 0..127, càng nhỏ càng tốt */
    uint8_t  crc_ok;
} cc1101_pkt_t;

/** Reset + nạp cấu hình + vào RX. Trả 0 nếu OK, <0 nếu lỗi:
 *  -1/-2: chip không phản hồi (MISO không xuống thấp)
 *  -3   : đọc VERSION = 0x00/0xFF (chưa cắm module / sai dây SPI)
 *  -4   : ghi thanh ghi rồi đọc lại không khớp (lỗi MOSI/SCK) */
int      CC1101_Init(void);

uint8_t  CC1101_GetPartnum(void);
uint8_t  CC1101_GetVersion(void);

/** Gửi 1 gói (blocking, ~7 ms). Xong tự quay về RX. 0 = OK, <0 = lỗi. */
int      CC1101_Send(const uint8_t *data, uint8_t len);

/** Change PATABLE[0] for the next transmission: low=0x60, high=0xC0.
 *  Must comply with antenna/module, supply and local RF regulations. */
int      CC1101_SetTxPower(uint8_t pa);

/** Lấy 1 gói từ RX FIFO nếu có. >0: có gói, 0: chưa có, <0: lỗi (đã flush). */
int      CC1101_Receive(cc1101_pkt_t *pkt);

/** Về RX (flush FIFO). */
void     CC1101_StartRx(void);

/** MARCSTATE hiện tại (0x0D = RX). */
uint8_t  CC1101_GetState(void);

/** 1 nếu radio đang thu giữa chừng 1 gói (GDO0 = 1) -> không nên phát lúc này. */
uint8_t  CC1101_IsReceiving(void);

#endif /* CC1101_H */
