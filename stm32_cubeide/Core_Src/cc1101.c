/**
 ******************************************************************************
 * @file    cc1101.c
 * @brief   Driver CC1101 (E07-M1101D) - polling, dùng HAL SPI1
 ******************************************************************************
 */
#include "cc1101.h"
#include <string.h>

extern SPI_HandleTypeDef hspi1;

/* ---- Strobe command ------------------------------------------------------ */
#define CMD_SRES        0x30U
#define CMD_SRX         0x34U
#define CMD_STX         0x35U
#define CMD_SIDLE       0x36U
#define CMD_SFRX        0x3AU
#define CMD_SFTX        0x3BU

/* ---- Thanh ghi trạng thái (đọc với bit burst 0x40 | read 0x80) ----------- */
#define REG_PARTNUM     0x30U
#define REG_VERSION     0x31U
#define REG_RSSI        0x34U
#define REG_MARCSTATE   0x35U
#define REG_RXBYTES     0x3BU

#define REG_PATABLE     0x3EU
#define FIFO_TX_BURST   0x7FU   /* 0x3F | burst */
#define FIFO_RX_SINGLE  0xBFU   /* 0x3F | read  */
#define FIFO_RX_BURST   0xFFU   /* 0x3F | read | burst */

static uint8_t s_partnum, s_version;
static uint8_t s_current_power = 0xFFU;

/* ---- Bảng cấu hình radio (addr, value) ------------------------------------
 * 433.92 MHz | GFSK | 38.4 kBaud | dev 19 kHz | RX BW 101 kHz | xtal 26 MHz
 * FREQ = 0x10B071 -> 433.92 MHz ; MDMCFG4/3 = 0xCA/0x83 -> 38.4 kBaud        */
static const uint8_t k_cfg[][2] = {
    {0x00, 0x2E},  /* IOCFG2   GDO2: high-Z (không dùng)                      */
    {0x01, 0x2E},  /* IOCFG1   GDO1/SO: high-Z khi CSn = 1                    */
    {0x02, 0x06},  /* IOCFG0   GDO0 = 1 từ sync word đến hết gói              */
    {0x03, 0x47},  /* FIFOTHR                                                 */
    {0x04, 0xD3},  /* SYNC1                                                   */
    {0x05, 0x91},  /* SYNC0                                                   */
    {0x06, 0x3D},  /* PKTLEN   tối đa 61 byte                                 */
    {0x07, 0x0C},  /* PKTCTRL1 CRC autoflush, append RSSI+LQI, không lọc addr */
    {0x08, 0x45},  /* PKTCTRL0 whitening, CRC on, độ dài biến đổi             */
    {0x09, 0x00},  /* ADDR                                                    */
    {0x0A, 0x00},  /* CHANNR                                                  */
    {0x0B, 0x06},  /* FSCTRL1  IF ~152 kHz                                    */
    {0x0C, 0x00},  /* FSCTRL0                                                 */
    {0x0D, 0x10},  /* FREQ2                                                   */
    {0x0E, 0xB0},  /* FREQ1                                                   */
    {0x0F, 0x71},  /* FREQ0                                                   */
    {0x10, 0xCA},  /* MDMCFG4  CHANBW 101 kHz, DRATE_E = 10                   */
    {0x11, 0x83},  /* MDMCFG3  DRATE_M = 131  -> 38.4 kBaud                   */
    {0x12, 0x13},  /* MDMCFG2  GFSK, sync 30/32 bit                           */
    {0x13, 0x22},  /* MDMCFG1  preamble 4 byte                                */
    {0x14, 0xF8},  /* MDMCFG0  channel spacing 200 kHz                        */
    {0x15, 0x34},  /* DEVIATN  ~19 kHz                                        */
    {0x17, 0x0F},  /* MCSM1    không CCA; sau RX -> RX; sau TX -> RX          */
    {0x18, 0x18},  /* MCSM0    tự hiệu chuẩn khi IDLE -> RX/TX                */
    {0x19, 0x16},  /* FOCCFG                                                  */
    {0x1A, 0x6C},  /* BSCFG                                                   */
    {0x1B, 0x43},  /* AGCCTRL2                                                */
    {0x1C, 0x40},  /* AGCCTRL1                                                */
    {0x1D, 0x91},  /* AGCCTRL0                                                */
    {0x21, 0x56},  /* FREND1                                                  */
    {0x22, 0x10},  /* FREND0   PA_POWER = 0 -> dùng PATABLE[0]                */
    {0x23, 0xE9},  /* FSCAL3                                                  */
    {0x24, 0x2A},  /* FSCAL2                                                  */
    {0x25, 0x00},  /* FSCAL1                                                  */
    {0x26, 0x1F},  /* FSCAL0                                                  */
    {0x2C, 0x81},  /* TEST2                                                   */
    {0x2D, 0x35},  /* TEST1                                                   */
    {0x2E, 0x09},  /* TEST0                                                   */
};

/* ---- Low-level SPI ------------------------------------------------------- */
static inline void cs_low(void)  { HAL_GPIO_WritePin(CC1101_CS_PORT, CC1101_CS_PIN, GPIO_PIN_RESET); }
static inline void cs_high(void) { HAL_GPIO_WritePin(CC1101_CS_PORT, CC1101_CS_PIN, GPIO_PIN_SET); }

/* Sau khi kéo CSn xuống, chip kéo SO (MISO) xuống thấp khi xtal ổn định */
static int wait_miso_low(void)
{
    uint32_t t = 30000U;
    while (HAL_GPIO_ReadPin(CC1101_MISO_PORT, CC1101_MISO_PIN) == GPIO_PIN_SET) {
        if (--t == 0U) {
            return -1;
        }
    }
    return 0;
}

static int spi_xfer(const uint8_t *tx, uint8_t *rx, uint16_t n)
{
    return (HAL_SPI_TransmitReceive(&hspi1, (uint8_t *)tx, rx, n, 10U) == HAL_OK) ? 0 : -1;
}

static uint8_t strobe(uint8_t cmd)
{
    uint8_t rx = 0xFFU;
    cs_low();
    if (wait_miso_low() == 0) {
        (void)spi_xfer(&cmd, &rx, 1U);
    }
    cs_high();
    return rx;
}

static int write_reg(uint8_t addr, uint8_t val)
{
    uint8_t tx[2] = { addr, val };
    uint8_t rx[2];
    int rc;
    cs_low();
    rc=wait_miso_low();
    if (rc==0) rc=spi_xfer(tx,rx,2U);
    cs_high();
    return rc;
}

static uint8_t read_reg(uint8_t addr)      /* thanh ghi cấu hình 0x00..0x2E */
{
    uint8_t tx[2] = { (uint8_t)(addr | 0x80U), 0U };
    uint8_t rx[2] = { 0xFFU, 0xFFU };
    cs_low();
    if (wait_miso_low() == 0) {
        (void)spi_xfer(tx, rx, 2U);
    }
    cs_high();
    return rx[1];
}

static uint8_t read_status(uint8_t addr)   /* thanh ghi trạng thái 0x30..0x3D */
{
    uint8_t tx[2] = { (uint8_t)(addr | 0xC0U), 0U };
    uint8_t rx[2] = { 0xFFU, 0xFFU };
    cs_low();
    if (wait_miso_low() == 0) {
        (void)spi_xfer(tx, rx, 2U);
    }
    cs_high();
    return rx[1];
}

/* RXBYTES có errata: phải đọc đến khi 2 lần liên tiếp giống nhau */
static uint8_t read_rxbytes(void)
{
    uint8_t a = read_status(REG_RXBYTES);
    uint8_t b;
    uint8_t guard = 8U;
    do {
        b = a;
        a = read_status(REG_RXBYTES);
    } while ((a != b) && (--guard != 0U));
    return a;
}

static void wait_idle(void)
{
    uint32_t t0 = HAL_GetTick();
    while ((read_status(REG_MARCSTATE) & 0x1FU) != CC1101_STATE_IDLE) {
        if ((HAL_GetTick() - t0) > 5U) {
            break;
        }
    }
}

static int16_t rssi_to_dbm(uint8_t raw)
{
    int16_t r = (raw >= 128U) ? ((int16_t)raw - 256) : (int16_t)raw;
    return (int16_t)(r / 2 - 74);          /* RSSI_offset ~74 dB @433 MHz, 38.4k */
}

/* ---- API ----------------------------------------------------------------- */
uint8_t CC1101_GetPartnum(void) { return s_partnum; }
uint8_t CC1101_GetVersion(void) { return s_version; }

uint8_t CC1101_IsReceiving(void)
{
    return (HAL_GPIO_ReadPin(CC1101_GDO0_PORT, CC1101_GDO0_PIN) == GPIO_PIN_SET) ? 1U : 0U;
}

uint8_t CC1101_GetState(void)
{
    return (uint8_t)(read_status(REG_MARCSTATE) & 0x1FU);
}

void CC1101_StartRx(void)
{
    (void)strobe(CMD_SIDLE);
    wait_idle();
    (void)strobe(CMD_SFRX);
    (void)strobe(CMD_SFTX);
    (void)strobe(CMD_SRX);
}

int CC1101_Init(void)
{
    uint8_t c;
    uint8_t r;
    uint8_t pa[9];
    uint8_t rx9[9];

    /* SPI1: 16 MHz / 4 = 4 MHz (burst FIFO của CC1101 tối đa 6.5 MHz) */
    __HAL_SPI_DISABLE(&hspi1);
    MODIFY_REG(hspi1.Instance->CR1, SPI_CR1_BR, SPI_BAUDRATEPRESCALER_4);

    /* Reset theo đúng trình tự datasheet (mục 19.1.2) */
    cs_high();
    HAL_Delay(5);
    cs_low();  HAL_Delay(1);
    cs_high(); HAL_Delay(1);
    cs_low();
    if (wait_miso_low() != 0) {
        cs_high();
        return -1;
    }
    c = CMD_SRES;
    (void)spi_xfer(&c, &r, 1U);
    if (wait_miso_low() != 0) {
        cs_high();
        return -2;
    }
    cs_high();
    HAL_Delay(2);

    s_partnum = read_status(REG_PARTNUM);
    s_version = read_status(REG_VERSION);
    if ((s_version == 0x00U) || (s_version == 0xFFU)) {
        return -3;
    }

    for (uint32_t i = 0; i < (sizeof(k_cfg) / sizeof(k_cfg[0])); i++) {
        if (write_reg(k_cfg[i][0], k_cfg[i][1])!=0) return -5;
    }

    /* Công suất phát: PATABLE[0] */
    memset(pa, 0, sizeof(pa));
    pa[0] = 0x7EU;                       /* PATABLE burst write */
    pa[1] = (uint8_t)CC1101_TX_POWER;
    cs_low();
    c=(uint8_t)(wait_miso_low()==0 && spi_xfer(pa,rx9,9U)==0);
    cs_high();
    if (!c) return -6;

    /* Đọc lại để chắc chắn MOSI/MISO/SCK đều chạy */
    if ((read_reg(0x10) != 0xCAU) || (read_reg(0x0F) != 0x71U) || (read_reg(0x15) != 0x34U)) {
        return -4;
    }

    s_current_power = (uint8_t)CC1101_TX_POWER;
    CC1101_StartRx();
    return 0;
}

int CC1101_SetTxPower(uint8_t pa)
{
    /* In the 433 MHz application allow only two tested PA values. */
    if (pa != CC1101_PA_0DBM && pa != CC1101_PA_P10DBM) return -1;
    if (s_current_power == pa) return 0;
    (void)strobe(CMD_SIDLE);
    wait_idle();
    if (write_reg(REG_PATABLE, pa)!=0) {
        (void)strobe(CMD_SRX);
        return -2; /* Don't claim power was changed if SPI write failed. */
    }
    s_current_power = pa;
    (void)strobe(CMD_SRX);
    return 0;
}

int CC1101_Send(const uint8_t *data, uint8_t len)
{
    uint8_t buf[2U + CC1101_MAX_PAYLOAD];
    uint8_t rx[2U + CC1101_MAX_PAYLOAD];
    uint32_t t0;
    uint8_t started;

    if ((len == 0U) || (len > CC1101_MAX_PAYLOAD)) {
        return -1;
    }

    (void)strobe(CMD_SIDLE);
    wait_idle();
    (void)strobe(CMD_SFTX);

    buf[0] = FIFO_TX_BURST;
    buf[1] = len;                         /* byte độ dài (chế độ gói biến đổi) */
    memcpy(&buf[2], data, len);
    cs_low();
    int fifo_ok=(wait_miso_low()==0 && spi_xfer(buf,rx,(uint16_t)(len+2U))==0);
    cs_high();
    if (!fifo_ok) {
        CC1101_StartRx();
        return -3; /* Previously a failed FIFO write was silently ignored. */
    }

    (void)strobe(CMD_STX);

    /* Chờ GDO0 lên 1 (đã phát sync) rồi xuống 0 (hết gói) */
    t0 = HAL_GetTick();
    while ((CC1101_IsReceiving() == 0U) && ((HAL_GetTick() - t0) < 20U)) { }
    started = CC1101_IsReceiving();
    while ((CC1101_IsReceiving() != 0U) && ((HAL_GetTick() - t0) < 80U)) { }

    /* MCSM1: TXOFF_MODE = RX nên chip tự về RX; kiểm tra cho chắc */
    if (CC1101_GetState() != CC1101_STATE_RX) {
        CC1101_StartRx();
    }
    return (started != 0U && CC1101_IsReceiving()==0U) ? 0 : -2;
}

int CC1101_Receive(cc1101_pkt_t *pkt)
{
    uint8_t n;
    uint8_t tx[2U + CC1101_MAX_PAYLOAD + 2U];
    uint8_t rx[2U + CC1101_MAX_PAYLOAD + 2U];
    uint8_t len;

    if (CC1101_IsReceiving() != 0U) {
        return 0;                         /* đang thu dở -> đợi hết gói */
    }

    n = read_rxbytes();
    if ((n & 0x80U) != 0U) {              /* RX FIFO overflow */
        CC1101_StartRx();
        return -1;
    }
    n &= 0x7FU;
    if (n == 0U) {
        return 0;
    }

    /* Byte đầu tiên trong FIFO = độ dài payload */
    tx[0] = FIFO_RX_SINGLE;
    tx[1] = 0U;
    cs_low();
    int read_ok=(wait_miso_low()==0 && spi_xfer(tx,rx,2U)==0);
    cs_high();
    if (!read_ok) { CC1101_StartRx();return -4; }
    len = rx[1];

    if ((len == 0U) || (len > CC1101_MAX_PAYLOAD) || ((uint16_t)len + 3U > n)) {
        CC1101_StartRx();                 /* FIFO rác -> xóa */
        return -2;
    }

    /* Đọc payload + 2 byte trạng thái (RSSI, LQI|CRC_OK) */
    memset(tx, 0, (size_t)len + 3U);
    tx[0] = FIFO_RX_BURST;
    cs_low();
    read_ok=(wait_miso_low()==0 && spi_xfer(tx,rx,(uint16_t)(len+3U))==0);
    cs_high();
    if (!read_ok) { CC1101_StartRx();return -5; }

    pkt->len = len;
    memcpy(pkt->data, &rx[1], len);
    pkt->rssi_dbm = rssi_to_dbm(rx[1U + len]);
    pkt->lqi      = (uint8_t)(rx[2U + len] & 0x7FU);
    pkt->crc_ok   = (uint8_t)((rx[2U + len] & 0x80U) != 0U);
    return pkt->crc_ok ? (int)len : -3;
}
