/**
 * @file app.c
 * @brief STM32G030 + CC1101 six-node lab mesh (no ESP32 required).
 *
 * Extends the verified two-node design: HAL ADC1 + TIM3_CH1 PWM + CC1101
 * polling, but the RF payload is VERSION 4, incompatible with V2 and TEST 2-node.
 * ALL 6 boards MUST run this version, each with a different APP_NODE_ID.
 * WWDG intentionally disabled, no UART, no printf, no dynamic allocation.
 */
#include "app.h"
#include "cc1101.h"
#if APP_NODE_ID == 0U
#include "gateway_uart.h"
#endif
#include <string.h>

extern ADC_HandleTypeDef hadc1;
extern TIM_HandleTypeDef htim3;

#define ADC_SAMPLES              12U
#define APP_RADIO_CHECK_MS     1000U
#define APP_RADIO_REINIT_MS    5000U
#define APP_STATUS_LED_PIN     GPIO_PIN_14
#define APP_STATUS_LED_PORT    GPIOC
#ifndef APP_VREF_CAL_VALUE
#define APP_VREF_CAL_VALUE (*(const uint16_t *)(uintptr_t)0x1FFF75AAUL)
#endif

enum {
    CH_CLEAR=0, CH_CLEAR_WAIT, CH_ON, CH_ON_WAIT,
    CH_HOLD, CH_OFF, CH_OFF_WAIT, CH_ADVANCE
};

volatile app_t g_app;
static mesh_core_t s_mesh;
static mesh_io_t s_io;
static uint32_t s_adc_due, s_telemetry_due, s_radio_check, s_radio_retry;
static uint32_t s_rx_busy_since;
static uint32_t s_last_command_ms, s_status_due;
static uint16_t s_last_cmd_seq;
static uint8_t s_status_pending, s_ch_target, s_ch_phase;
static uint32_t s_phase_due;
static uint8_t s_action_waiting, s_action_result, s_action_pwm, s_action_node;
static uint16_t s_action_seq;
static uint32_t s_action_deadline, s_last_user_token;
static uint8_t s_manual_pending;
static uint8_t s_blink_last;
#if APP_NODE_ID == 0U
/* The bridge owns one command at a time to avoid overwriting any in-flight
   Mesh ACK/STATUS correlation. 0 idle, 1 queued, 2 sent/wait, 3 completed. */
static uint8_t s_gw_stage, s_gw_node, s_gw_pwm, s_gw_success;
static uint16_t s_gw_req_id;
#endif
/* On Node0, unavailable lamp must not stall all the healthy lamps every lap.
   Retry the missing lamp periodically while relays probe the bypassed hop. */
static uint32_t s_retry_node_after[MESH_NODES];

static uint8_t time_due(uint32_t now,uint32_t when) { return (int32_t)(now-when)>=0; }

static void status_led(uint32_t now)
{
    uint8_t on;
    /* Flash quickly on RF faults, otherwise short heartbeat every 1/2 seconds. */
    if (!g_app.radio_ok) on=(uint8_t)((now%240U)<30U);
    else on=(uint8_t)((now % ((g_app.node_id==0U)?1000U:2000U))<35U);
    if (on!=s_blink_last) {
        HAL_GPIO_WritePin(APP_STATUS_LED_PORT,APP_STATUS_LED_PIN,on?GPIO_PIN_SET:GPIO_PIN_RESET);
        s_blink_last=on;
    }
}
static void pwm_set(uint8_t pct)
{
    uint32_t arr,compare;
    if (pct>100U) pct=100U;
    arr=__HAL_TIM_GET_AUTORELOAD(&htim3);
    /* ARR 799 prevents 100% overflowing the 16-bit CCR to zero. */
    compare=((arr+1U)*(uint32_t)pct)/100U;
    __HAL_TIM_SET_COMPARE(&htim3,TIM_CHANNEL_1,compare);
    g_app.pwm_pct=pct;
}
static void adc_setup(void)
{
    GPIO_InitTypeDef io={0};
    io.Mode=GPIO_MODE_ANALOG; io.Pull=GPIO_NOPULL;
    io.Pin=GPIO_PIN_1;HAL_GPIO_Init(GPIOA,&io); /* INA180 PA1 */
    io.Pin=GPIO_PIN_0;HAL_GPIO_Init(GPIOB,&io); /* Battery divider PB0 */
    if (HAL_ADC_DeInit(&hadc1)!=HAL_OK) g_app.adc_errors++;
    hadc1.Init.SamplingTimeCommon1=ADC_SAMPLETIME_160CYCLES_5;
    if (HAL_ADC_Init(&hadc1)!=HAL_OK) g_app.adc_errors++;
    if (HAL_ADCEx_Calibration_Start(&hadc1)!=HAL_OK) g_app.adc_errors++;
}
static uint8_t adc_avg(uint32_t channel,uint16_t *out)
{
    ADC_ChannelConfTypeDef cfg={0};uint32_t sum=0;
    cfg.Channel=channel;cfg.Rank=ADC_REGULAR_RANK_1;
    cfg.SamplingTime=ADC_SAMPLINGTIME_COMMON_1;
    if (HAL_ADC_ConfigChannel(&hadc1,&cfg)!=HAL_OK) {g_app.adc_errors++;return 0;}
    for (uint8_t i=0;i<ADC_SAMPLES;i++) {
        if (HAL_ADC_Start(&hadc1)!=HAL_OK || HAL_ADC_PollForConversion(&hadc1,5U)!=HAL_OK) {
            (void)HAL_ADC_Stop(&hadc1);g_app.adc_errors++;return 0;
        }
        sum+=HAL_ADC_GetValue(&hadc1);
    }
    (void)HAL_ADC_Stop(&hadc1);
    *out=(uint16_t)(sum/ADC_SAMPLES);return 1;
}
static void measure(void)
{
    uint16_t ref,bat,ina,cal=(uint16_t)APP_VREF_CAL_VALUE;
    uint32_t vdda=3300U,bat_mv,ina_mv;
    if (!adc_avg(ADC_CHANNEL_VREFINT,&ref) || !adc_avg(ADC_CHANNEL_8,&bat) ||
        !adc_avg(ADC_CHANNEL_1,&ina)) {g_app.adc_ok=0U;return;}
    if (ref && cal && cal!=0xFFFFU) {
        uint32_t tmp=(3000UL*cal)/ref;
        if (tmp>=2400U && tmp<=3700U) vdda=tmp;
    }
    bat_mv=((uint32_t)bat*vdda*32U+4095U*11U)/(4095U*22U);
    ina_mv=((uint32_t)ina*vdda+2047U)/4095U;
    g_app.vdda_mV=(uint16_t)vdda;
    g_app.vbat_mV=(uint16_t)bat_mv;
    g_app.vina_mV=(uint16_t)ina_mv;
    g_app.iled_uA=(uint16_t)(ina_mv*10U); /* INA180A3 gain100, shunt1ohm */
    g_app.adc_ok=1U;
    g_app.status_flags=MESH_FLAG_ADC_OK;
#if APP_LED_OPEN_THRESHOLD_UA > 0
    if (g_app.pwm_pct>=50U && g_app.iled_uA < APP_LED_OPEN_THRESHOLD_UA)
        g_app.status_flags|=MESH_FAULT_CURRENT;
#endif
}
static int radio_transmit(const uint8_t *pkt,uint8_t len,uint8_t high,void *user)
{
    int rc; (void)user;
    if (!g_app.radio_ok || CC1101_IsReceiving()) return -1;
    rc=CC1101_SetTxPower(high ? CC1101_PA_P10DBM : CC1101_PA_0DBM);
    if (rc!=0) return rc;
    rc=CC1101_Send(pkt,len);
    if (rc!=0) g_app.radio_error++;
    return rc;
}
static void on_command(uint8_t src,uint8_t pwm,uint16_t seq,void *user)
{
    (void)user;
    if (g_app.node_id==0U || src!=0U || pwm>100U) return;
    g_app.rx_cmd++;
    pwm_set(pwm);
    s_last_cmd_seq=seq;
    s_last_command_ms=HAL_GetTick();
    s_status_pending=1U;
    s_status_due=HAL_GetTick()+100U;
}
static void on_status(const mesh_status_t *s,void *user)
{
    (void)user;
    if (g_app.node_id!=0U || s->src==0U || s->src>=MESH_NODES) return;
    volatile app_node_info_t *dst=&g_app.remote[s->src];
    uint32_t now=HAL_GetTick();
    dst->valid=1U;dst->last_seen_ms=now;dst->last_seq=s->seq;
    dst->vbat_mv=s->battery_mv;dst->vdda_mv=s->vdda_mv;
    dst->iled_ua=s->led_ua;dst->pwm_pct=s->pwm;
    dst->fault_flags=s->fault_flags;
    dst->rssi_dbm=s->rssi_dbm;dst->path_mask=s->path_mask;
    g_app.remote_vbat_mV=s->battery_mv;
    g_app.remote_iled_uA=s->led_ua;
    g_app.remote_pwm_pct=s->pwm;
    g_app.rx_status++;
    /* Any valid STATUS from a formerly unreachable device is evidence that
       it is back online. The next chase lap may target it immediately. */
    g_app.offline_nodes_mask &= (uint8_t)~(1U<<s->src);
    s_retry_node_after[s->src]=0U;
    if (s_action_waiting && s->src==s_action_node &&
        s->confirmed_seq==s_action_seq && s->pwm==s_action_pwm) {
        s_action_waiting=0U;s_action_result=1U;
        g_app.cmd_ok++;g_app.last_confirmed_seq=s->confirmed_seq;
    }
}
static int command_start(uint8_t dst,uint8_t pct,uint32_t now)
{
    uint16_t seq;
    if (s_action_waiting) return 0;
    s_action_result=0U;
    if (dst==0U) {
        pwm_set(pct);s_action_result=1U;return 1;
    }
    if (mesh_command(&s_mesh,dst,pct,now,&seq)!=0) return 0;
    s_action_node=dst;s_action_pwm=pct;s_action_seq=seq;
    s_action_waiting=1U;
    s_action_deadline=now+((g_app.auto_test && s_ch_phase==CH_CLEAR)?APP_CLEAR_TIMEOUT_MS:APP_ACTION_TIMEOUT_MS);
    g_app.pending_cmd_node=dst;g_app.pending_cmd_seq=seq;
    g_app.tx_cmd++;
    return 1;
}
static void command_wait_service(uint32_t now)
{
    if (s_action_waiting && time_due(now,s_action_deadline)) {
        /* Prevent local queued copies of a timed-out command from being sent
         * AFTER the next chase lamp has turned on. Relays also prune old TX. */
        mesh_cancel_command(&s_mesh,s_action_node,s_action_seq);
        s_action_waiting=0U;s_action_result=2U;g_app.cmd_fail++;
        g_app.offline_nodes_mask |= (uint8_t)(1U<<s_action_node);
        s_retry_node_after[s_action_node]=now+APP_OFFLINE_RETRY_MS;
    }
}
#if APP_NODE_ID == 0U
uint8_t App_GatewayBusy(void)
{
    return (uint8_t)(s_gw_stage!=0U);
}
void App_GatewayPause(void)
{
    g_app.auto_test=0U;
    s_manual_pending=0U;
}
uint8_t App_GatewayResumeChase(void)
{
    if (s_gw_stage!=0U || s_action_waiting) return 0U;
    s_manual_pending=0U;
    pwm_set(0U); /* Node0 might still be lit from ALLON/manual mode */
    s_ch_target=1U;
    s_ch_phase=CH_CLEAR; /* reset old lamp states before chasing */
    g_app.auto_test=1U;
    return 1U;
}
uint8_t App_GatewaySubmit(uint8_t node, uint8_t pct, uint16_t request_id)
{
    if (node>=MESH_NODES || pct>100U || request_id==0U || s_gw_stage!=0U)
        return 0U;
    App_GatewayPause();
    s_gw_node=node;s_gw_pwm=pct;s_gw_req_id=request_id;
    s_gw_success=0U;s_gw_stage=1U;
    return 1U;
}
uint8_t App_GatewayTakeResult(uint16_t *request_id,uint8_t *node,
                               uint8_t *pwm,uint8_t *success)
{
    if (s_gw_stage!=3U) return 0U;
    if (request_id) *request_id=s_gw_req_id;
    if (node) *node=s_gw_node;
    if (pwm) *pwm=s_gw_pwm;
    if (success) *success=s_gw_success;
    s_gw_stage=0U;
    return 1U;
}
static void gateway_action_service(uint32_t now)
{
    if (s_gw_stage==1U && !s_action_waiting) {
        if (command_start(s_gw_node,s_gw_pwm,now)) s_gw_stage=2U;
        /* Queue may be full; retry on next iteration without blocking. */
    }
    if (s_gw_stage==2U && !s_action_waiting && s_action_result!=0U) {
        s_gw_success=(uint8_t)(s_action_result==1U);
        s_gw_stage=3U;
    }
}
#endif

static void chase_step(uint32_t now)
{
    if (!g_app.auto_test || s_manual_pending) return;
    g_app.chase_target=s_ch_target;g_app.chase_phase=s_ch_phase;
    switch (s_ch_phase) {
    case CH_CLEAR: /* Reset all lamps 1..5 on boot to avoid stale ON states. */
        if (command_start(s_ch_target,0U,now)) s_ch_phase=CH_CLEAR_WAIT;
        break;
    case CH_CLEAR_WAIT:
        if (s_action_result) {
            if (s_action_result==2U) g_app.chase_skip_count++;
            if (s_ch_target<5U) {s_ch_target++;s_ch_phase=CH_CLEAR;}
            else {s_ch_target=(APP_INCLUDE_NODE0_LED?0U:1U);s_ch_phase=CH_ON;}
        }
        break;
    case CH_ON:
        if (s_ch_target!=0U && (g_app.offline_nodes_mask&(1U<<s_ch_target)) &&
            !time_due(now,s_retry_node_after[s_ch_target])) {
            /* Previous attempt exhausted the 8 s bound. Skip this lap, but
               attempt it again periodically even while RF relays probe links. */
            g_app.chase_skip_count++;s_ch_phase=CH_ADVANCE;
        } else if (command_start(s_ch_target,APP_LED_CHASE_PCT,now)) s_ch_phase=CH_ON_WAIT;
        break;
    case CH_ON_WAIT:
        if (s_action_result) {
            if (s_action_result==1U) {s_phase_due=now+APP_LED_HOLD_MS;s_ch_phase=CH_HOLD;}
            else {g_app.chase_skip_count++;s_ch_phase=CH_ADVANCE;}
        }
        break;
    case CH_HOLD:
        if (time_due(now,s_phase_due)) s_ch_phase=CH_OFF;
        break;
    case CH_OFF:
        if (command_start(s_ch_target,0U,now)) s_ch_phase=CH_OFF_WAIT;
        break;
    case CH_OFF_WAIT:
        if (s_action_result) {
            if (s_action_result==2U) g_app.chase_skip_count++;
            s_ch_phase=CH_ADVANCE;
        }
        break;
    default:
        s_ch_target=(s_ch_target>=5U)?(APP_INCLUDE_NODE0_LED?0U:1U):(uint8_t)(s_ch_target+1U);
        s_ch_phase=CH_ON;
        break;
    }
}
static void status_service(uint32_t now)
{
    if (g_app.node_id==0U || !g_app.radio_ok) return;
    if (s_status_pending && !time_due(now,s_status_due)) return;
    if (s_status_pending || time_due(now,s_telemetry_due)) {
        /* Periodic samples are best-effort; never crowd out CMD or relay.
         * Limit unsolicited traffic across all five relay nodes. */
        if (!s_status_pending && mesh_pending_count(&s_mesh)>0U) return;
        if (mesh_status(&s_mesh,g_app.pwm_pct,g_app.vbat_mV,g_app.iled_uA,
                        g_app.vdda_mV,g_app.status_flags,s_last_cmd_seq,now)==0) {
            g_app.tx_status++;s_status_pending=0U;
            s_telemetry_due=now+APP_TELEMETRY_MS+(uint32_t)g_app.node_id*420U;
        }
    }
}
void App_Init(void)
{
    uint32_t now;
    memset((void *)&g_app,0,sizeof(g_app));
    g_app.node_id=(uint8_t)APP_NODE_ID;
    g_app.auto_test=(APP_NODE_ID==0U)?1U:0U;
    g_app.last_rssi_dbm=-127;
    /* Keep CubeMX-configured TIM3 CH1/PB4 alternate function intact. */
    __HAL_TIM_SET_AUTORELOAD(&htim3,799U);
    __HAL_TIM_SET_COMPARE(&htim3,TIM_CHANNEL_1,0U);
    (void)HAL_TIM_PWM_Start(&htim3,TIM_CHANNEL_1);
    pwm_set(0U);
    adc_setup();measure();
    mesh_init(&s_mesh,(uint8_t)APP_NODE_ID);
    now=HAL_GetTick();
    /* Best-effort boot discriminator, NOT cryptographic anti-replay. */
    s_mesh.boot_tag=(uint8_t)((now>>1) ^ g_app.vbat_mV ^ g_app.vina_mV ^ (APP_NODE_ID*43U));
    s_io.tx=radio_transmit;s_io.command=on_command;s_io.status=on_status;s_io.user=0;
    g_app.radio_ok=(CC1101_Init()==0)?1U:0U;
    g_app.cc_version=CC1101_GetVersion();
    s_adc_due=now+APP_ADC_INTERVAL_MS;
    /* Avoid telemetry collisions with Node0's initial CLEAR/chase. A real
     * command always triggers an immediate STATUS regardless of this timer. */
    s_telemetry_due=now+15000U+(uint32_t)APP_NODE_ID*730U;
    s_radio_check=now;s_radio_retry=now;s_rx_busy_since=0U;
    s_last_command_ms=now;
    s_last_user_token=0U;
    s_ch_target=1U;s_ch_phase=CH_CLEAR;
    s_status_pending=0U;
#if APP_NODE_ID == 0U
    Gateway_UART_Init();
#endif
}
void App_Run(void)
{
    uint32_t now=HAL_GetTick();
    status_led(now);
#if APP_NODE_ID == 0U
    Gateway_UART_Task();
#endif
    if (time_due(now,s_adc_due)) {s_adc_due=now+APP_ADC_INTERVAL_MS;measure();}
    if (!g_app.radio_ok) {
        if (time_due(now,s_radio_retry+APP_RADIO_REINIT_MS)) {
            s_radio_retry=now;
            g_app.radio_ok=(CC1101_Init()==0)?1U:0U;
            g_app.cc_version=CC1101_GetVersion();
        }
#if APP_NODE_ID == 0U
        command_wait_service(now);
        gateway_action_service(now);
#endif
        return;
    }
    /* Poll RX several frames, cap work so PC14/ADC/chase stay responsive. */
    for (uint8_t i=0;i<3U;i++) {
        cc1101_pkt_t p;int rc=CC1101_Receive(&p);
        if (rc>0) mesh_receive(&s_mesh,p.data,p.len,(int8_t)p.rssi_dbm,now,&s_io);
        else {if (rc<0)g_app.radio_error++;break;}
    }
    now=HAL_GetTick();
    mesh_tick(&s_mesh,now,&s_io);
    if (g_app.node_id==0U) {
        command_wait_service(now);
        if (g_app.request_token!=s_last_user_token) {
            s_last_user_token=g_app.request_token;
            g_app.auto_test=0U;
            s_manual_pending=1U;
        }
        if (s_manual_pending) {
            if (s_action_waiting==0U && command_start(g_app.request_node,g_app.request_pwm,now))
                s_manual_pending=0U;
        } else {
#if APP_NODE_ID == 0U
            gateway_action_service(now);
            if (s_gw_stage==0U) chase_step(now);
#else
            chase_step(now);
#endif
        }
    } else {
        /* Fail-safe: after losing commands, turn off a previously lit lamp. */
        if (g_app.pwm_pct>0U && (uint32_t)(now-s_last_command_ms)>APP_LED_FAILSAFE_MS) {
            pwm_set(0U);s_status_pending=1U;s_status_due=now+30U;
        }
        status_service(now);
    }
    /* GDO0 high should last only a short packet at 38.4 kbps. Recover if
     * input stays high >250ms due to stuck RX; this used to block ACK/relay. */
    if (CC1101_IsReceiving()) {
        if (!s_rx_busy_since) s_rx_busy_since=now;
        else if ((uint32_t)(now-s_rx_busy_since)>250U) {
            CC1101_StartRx();s_rx_busy_since=0U;g_app.radio_error++;
        }
    } else s_rx_busy_since=0U;
    /* Radio recover only if no packet is actively on-air. */
    if (time_due(now,s_radio_check+APP_RADIO_CHECK_MS)) {
        s_radio_check=now;
        if (!CC1101_IsReceiving() && CC1101_GetState()!=CC1101_STATE_RX) CC1101_StartRx();
    }
    g_app.mesh_relay=s_mesh.relay_count;g_app.mesh_bypass=s_mesh.bypass_count;
    g_app.mesh_retry=s_mesh.retry_count;g_app.mesh_route_fail=s_mesh.route_fail;
    g_app.mesh_bad_crc=s_mesh.crc_error;g_app.mesh_rx_duplicate=s_mesh.duplicate;
    g_app.mesh_queue_full=s_mesh.queue_full;g_app.failed_next=s_mesh.last_failed_next;
    g_app.mesh_link_down_mask=s_mesh.link_down_mask;
    g_app.mesh_probe_sent=s_mesh.probe_sent;
    g_app.mesh_probe_ack=s_mesh.probe_ack;
    g_app.mesh_probe_rx=s_mesh.probe_rx;
    g_app.mesh_probe_recovered=s_mesh.probe_recovered;
    g_app.last_rssi_dbm=s_mesh.last_rssi_dbm;
    g_app.tx_ack=s_mesh.hop_ack_sent;g_app.rx_ack=s_mesh.hop_ack_received;
    g_app.link_ok=(s_mesh.last_rx_ms && (uint32_t)(now-s_mesh.last_rx_ms)<8000UL)?1U:0U;
}
