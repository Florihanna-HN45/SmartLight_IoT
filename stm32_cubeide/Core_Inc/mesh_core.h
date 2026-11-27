#ifndef MESH_CORE_H
#define MESH_CORE_H
#include <stdint.h>

/* Mesh 0-1-2-3-4-5: lab firmware. Frame CRC16, NOT encrypted. */
#define MESH_NODES           6U
#define MESH_FRAME_SIZE      26U
#define MESH_TX_SLOTS         3U
#define MESH_ACK_SLOTS        4U
#define MESH_RETRIES         3U
#define MESH_RETRY_MS      220U
#define MESH_ACK_DELAY_MS   16U
#define MESH_TX_MAX_AGE_MS  6500UL /* Discard stale packets */
#define MESH_ACK_MAX_AGE_MS  500UL /* Never let blocked ACK freeze relays */
#define MESH_DUP_MS      30000UL
#define MESH_TTL            10U
#define MESH_TYPE_CMD        1U
#define MESH_TYPE_STATUS     2U
#define MESH_TYPE_ACK        3U
#define MESH_TYPE_PROBE      4U /* 1-hop diagnostic PING; uses hop ACK as PONG */
#define MESH_PROBE_INTERVAL_MS 2000UL
#define MESH_PROBE_ACK_TIMEOUT_MS 450UL
#define MESH_RECOVERY_ACKS 2U /* Require two consecutive successes to rejoin */
#define MESH_FLAG_BYPASS     1U
#define MESH_FAULT_CURRENT  1U
#define MESH_FLAG_ADC_OK    2U

typedef struct {
    uint16_t seq;
    uint32_t time_ms;
    uint8_t valid;
    uint8_t boot_tag;
} mesh_seen_t;

typedef struct {
    uint8_t packet[MESH_FRAME_SIZE];
    uint32_t last_tx_ms;
    uint32_t enqueued_ms; /* Prevent delayed old commands from arriving later */
    uint8_t used;
    uint8_t attempts;
    uint8_t bypass;
    uint8_t next;
} mesh_tx_t;

typedef struct {
    uint8_t packet[MESH_FRAME_SIZE];
    uint32_t due_ms;
    uint32_t born_ms;
    uint8_t used;
    uint8_t high;
} mesh_ack_t;

typedef struct {
    uint8_t src;
    uint16_t seq;
    uint16_t confirmed_seq;
    uint8_t pwm;
    uint16_t battery_mv;
    uint16_t led_ua;
    uint16_t vdda_mv;
    uint8_t fault_flags;
    uint8_t path_mask;
    int8_t rssi_dbm;
} mesh_status_t;

typedef struct {
    uint8_t id;
    uint8_t boot_tag;
    uint16_t next_seq;
    mesh_tx_t tx[MESH_TX_SLOTS];
    mesh_ack_t ack[MESH_ACK_SLOTS];
    mesh_seen_t seen[MESH_NODES][2]; /* CMD indexed by dest, STATUS by origin */
    uint32_t sent, received, hop_ack_received, hop_ack_sent;
    uint32_t relay_count, bypass_count, retry_count, route_fail;
    uint32_t crc_error, invalid, duplicate, queue_full, radio_error;
    uint32_t last_rx_ms;
    int8_t last_rssi_dbm;
    uint8_t last_failed_next;
    /* Per-board local neighbor health; bit n means direct (1-hop) link to n failed.
       Only direct neighbors (id+1/id-1) are probed. */
    uint8_t link_down_mask;
    uint8_t probe_pending_mask;
    uint8_t probe_good[MESH_NODES];
    uint16_t probe_seq[MESH_NODES];
    uint32_t probe_last_ms[MESH_NODES];
    uint32_t probe_sent, probe_ack, probe_rx, probe_recovered;
} mesh_core_t;

typedef struct {
    /* tx returns 0 when CC1101 reports frame sent, negative if unavailable. */
    int (*tx)(const uint8_t *pkt, uint8_t len, uint8_t high_power, void *user);
    void (*command)(uint8_t src, uint8_t pwm, uint16_t seq, void *user);
    void (*status)(const mesh_status_t *status, void *user);
    void *user;
} mesh_io_t;

/* -1 for unreachable, otherwise next ID. N0 to N5 passes 1,2,3,4,5.
   bypass selects a two-node hop, only if it doesn't overshoot destination. */
int mesh_next_hop(uint8_t me, uint8_t dest, uint8_t bypass);
uint16_t mesh_crc16(const uint8_t *data, uint8_t len);
uint8_t mesh_frame_valid(const uint8_t *data, uint8_t len);
void mesh_init(mesh_core_t *m, uint8_t id);
uint8_t mesh_has_free_slot(const mesh_core_t *m);
/* Command/status enqueued for RF transmission; actual hop completion is asynchronous. */
int mesh_command(mesh_core_t *m, uint8_t dest, uint8_t pct, uint32_t now, uint16_t *seq);
/* When Node0 times out, remove still-queued local copy of that exact command. */
void mesh_cancel_command(mesh_core_t *m, uint8_t dest, uint16_t seq);
/* Return 0..MESH_TX_SLOTS: number of pending non-ACK transmissions. */
uint8_t mesh_pending_count(const mesh_core_t *m);
int mesh_status(mesh_core_t *m, uint8_t pwm, uint16_t battery_mv,
                uint16_t current_ua, uint16_t vdda_mv, uint8_t fault,
                uint16_t cmd_seq, uint32_t now);
void mesh_receive(mesh_core_t *m, const uint8_t *data, uint8_t len, int8_t rssi,
                  uint32_t now, const mesh_io_t *io);
void mesh_tick(mesh_core_t *m, uint32_t now, const mesh_io_t *io);

#endif
