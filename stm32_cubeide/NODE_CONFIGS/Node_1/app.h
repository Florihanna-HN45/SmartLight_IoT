#ifndef APP_H
#define APP_H
#include "main.h"
#include "mesh_core.h"
#include <stdint.h>

/* Mesh Recovery V3. Set APP_NODE_ID=0..5, rebuild + flash all boards.
   Node ID/counters are not stored persistently in Flash. */
#ifndef APP_NODE_ID
#define APP_NODE_ID                 1U
#endif
#if (APP_NODE_ID > 5)
#error APP_NODE_ID must be 0..5
#endif
#define APP_LED_CHASE_PCT          70U
/* Faster chase; end-to-end command confirmation is capped at 8 seconds. */
#define APP_LED_HOLD_MS          350U /* Chase faster; verify RF latency on hardware */
#define APP_ACTION_TIMEOUT_MS   8000UL
/* Limit slow initial CLEAR if a lamp is unreachable at boot. */
#define APP_CLEAR_TIMEOUT_MS    2400UL
#define APP_LED_FAILSAFE_MS    45000UL /* Gateway ALLON refreshed; safe-off on gateway loss */
#define APP_ADC_INTERVAL_MS      700U
#define APP_TELEMETRY_MS       20000UL /* Remote telemetry every ~20s, staggered */ /* Reduce background RF traffic */
#define APP_LED_OPEN_THRESHOLD_UA 0U /* Disabled until calibrated on real LED */
#define APP_INCLUDE_NODE0_LED      1U
/* When a destination is confirmed offline, skip it for this many ms between
   full command attempts. Relays still actively probe the broken neighbor. */
#define APP_OFFLINE_RETRY_MS   10000UL

typedef struct {
    uint16_t vbat_mv;
    uint16_t iled_ua;
    uint16_t vdda_mv;
    int8_t rssi_dbm;
    uint8_t pwm_pct;
    uint8_t fault_flags;
    uint8_t path_mask;
    uint32_t last_seen_ms;
    uint16_t last_seq;
    uint8_t valid;
} app_node_info_t;

typedef struct {
    uint8_t node_id, radio_ok, cc_version, adc_ok, link_ok;
    uint16_t vdda_mV, vbat_mV, vina_mV, iled_uA;
    uint8_t pwm_pct, auto_test;
    uint8_t chase_target, chase_phase, chase_skip_count;
    uint8_t request_node, request_pwm;
    uint32_t request_token;
    uint32_t tx_cmd, rx_cmd, tx_status, rx_status, tx_ack, rx_ack;
    uint32_t cmd_ok, cmd_fail, adc_errors, radio_error;
    uint32_t mesh_relay, mesh_bypass, mesh_retry, mesh_route_fail;
    uint32_t mesh_bad_crc, mesh_rx_duplicate, mesh_queue_full;
    uint8_t failed_next;
    uint8_t offline_nodes_mask; /* Node0: destinations whose last CMD timed out */
    uint8_t mesh_link_down_mask; /* local direct link health */
    uint32_t mesh_probe_sent, mesh_probe_ack, mesh_probe_rx, mesh_probe_recovered;
    uint8_t status_flags;
    uint16_t pending_cmd_seq, last_confirmed_seq;
    uint8_t pending_cmd_node;
    uint8_t remote_pwm_pct;
    uint16_t remote_vbat_mV, remote_iled_uA;
    int8_t last_rssi_dbm;
    app_node_info_t remote[6];
} app_t;

extern volatile app_t g_app;
void App_Init(void);
void App_Run(void);
#if APP_NODE_ID == 0U
/* Node0 UART gateway hooks. Main loop calls these from gateway_uart.c only. */
uint8_t App_GatewaySubmit(uint8_t node, uint8_t pwm, uint16_t request_id);
uint8_t App_GatewayBusy(void);
uint8_t App_GatewayTakeResult(uint16_t *request_id, uint8_t *node,
                              uint8_t *pwm, uint8_t *success);
void App_GatewayPause(void);
uint8_t App_GatewayResumeChase(void);
#endif
#endif
