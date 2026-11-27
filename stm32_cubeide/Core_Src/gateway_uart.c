/* Smart Street Light Gateway V1 - STM32 Node0 UART bridge.
 * No Arduino/json/printf dependencies. Frames $payload*XX\n with XOR checksum.
 * UART interrupt byte-ring; RF timing remains controlled by App_Run().
 */
#include "gateway_uart.h"
#if APP_NODE_ID == 0U
#include <string.h>

extern UART_HandleTypeDef huart2;
#define GW_RXBUF 256U
#define GW_LINE_MAX 95U
#define GW_MODE_CHASE 0U
#define GW_MODE_MANUAL 1U
#define GW_MODE_ALLON 2U
#define GW_MODE_ALLOFF 3U
#define GW_MODE_STOP 4U
#define GW_REFRESH_ALLON_MS 4500UL
#define GW_REFRESH_MANUAL_MS 3500UL
#define GW_ALL_ON_PCT 70U
#define GW_SEND_NODE_MS 650UL
#define GW_SEND_SUMMARY_MS 1800UL

static volatile uint8_t s_rx[GW_RXBUF];
static volatile uint8_t s_r, s_w, s_byte;
static char s_line[GW_LINE_MAX];
static uint8_t s_line_len;
static uint8_t s_mode=GW_MODE_CHASE;
static uint8_t s_batch_next, s_batch_wait, s_batch_mode;
static uint8_t s_manual_mask, s_manual_pwm[6];
static uint16_t s_batch_reqid;
static uint16_t s_internal_req=60000U;
static uint32_t s_batch_due, s_node_due, s_sum_due;
static uint8_t s_node_cursor;

/* Minimal fixed-buffer decimal formatter, avoids pulling full printf into MCU. */
typedef struct { char b[128]; uint8_t n; } sb_t;
static void sb_char(sb_t *s,char c) { if(s->n<sizeof(s->b)-1U) s->b[s->n++]=c; }
static void sb_text(sb_t *s,const char *p) { while(*p) sb_char(s,*p++); }
static void sb_num(sb_t *s,uint32_t n)
{
    char t[11];uint8_t i=0U;
    do {t[i++]=(char)('0'+n%10U);n/=10U;} while(n && i<sizeof(t));
    while(i) sb_char(s,t[--i]);
}
static void sb_signed(sb_t *s,int32_t n)
{
    if(n<0) {sb_char(s,'-');n=-n;}
    sb_num(s,(uint32_t)n);
}
static char hexd(uint8_t n) {return (char)(n<10U ? (int)('0'+n) : (int)('A'+n-10U));}
static int hexv(char c)
{
    if(c>='0'&&c<='9') return c-'0';
    if(c>='A'&&c<='F') return c-'A'+10;
    if(c>='a'&&c<='f') return c-'a'+10;
    return -1;
}
static void send_sb(sb_t *s)
{
    uint8_t f[135];uint8_t i=0U,crc=0U;
    f[i++]='$';
    for(uint8_t k=0;k<s->n;k++) { f[i++]=(uint8_t)s->b[k];crc^=(uint8_t)s->b[k]; }
    f[i++]='*';f[i++]=(uint8_t)hexd(crc>>4);f[i++]=(uint8_t)hexd(crc&15U);
    f[i++]='\n';
    (void)HAL_UART_Transmit(&huart2,f,i,35U);
}
static void send_ack(uint16_t id,uint8_t ok)
{
    sb_t s={{0},0};sb_text(&s,"A,");sb_num(&s,id);sb_char(&s,',');sb_num(&s,ok);send_sb(&s);
}
static void send_done(uint16_t id,uint8_t node,uint8_t pwm,uint8_t ok)
{
    sb_t s={{0},0};sb_text(&s,"D,");sb_num(&s,id);sb_char(&s,',');
    sb_num(&s,node);sb_char(&s,',');sb_num(&s,pwm);sb_char(&s,',');
    sb_num(&s,ok);send_sb(&s);
}
/* Return 0 for invalid, else parse bounded uint16. */
static uint8_t read_num(const char **p,uint16_t *v,uint8_t trailing)
{
    uint32_t n=0U;uint8_t digits=0U;
    while(**p>='0' && **p<='9') {
        n=n*10U+(uint32_t)(*(*p)++-'0');if(n>65535U) return 0U;
        digits=1U;
    }
    if(!digits) return 0U;
    if(trailing) { if(**p!=',') return 0U; ++*p; }
    else if(**p!='\0') return 0U;
    *v=(uint16_t)n;return 1U;
}
static void switch_mode(uint8_t next,uint32_t now)
{
    App_GatewayPause();
    s_mode=next;
    s_batch_next=0U;s_batch_wait=0U;s_batch_due=now;
}
static void handle_payload(char *p,uint32_t now)
{
    const char *r;
    uint16_t id,node,pwm;
    if(p[0]=='C' && p[1]==',') {
        r=p+2;
        if(!read_num(&r,&id,1U)||!read_num(&r,&node,1U)||
           !read_num(&r,&pwm,0U)||id==0U||id>=60000U||node>=6U||pwm>100U) return;
        if(App_GatewaySubmit((uint8_t)node,(uint8_t)pwm,id)) {
            if(s_mode!=GW_MODE_MANUAL) s_manual_mask=0U;
            s_manual_pwm[node]=(uint8_t)pwm;
            if(pwm) s_manual_mask|=(uint8_t)(1U<<node);
            else s_manual_mask&=(uint8_t)~(1U<<node);
            switch_mode(GW_MODE_MANUAL,now);
            s_batch_due=now+GW_REFRESH_MANUAL_MS;
            send_ack(id,1U);
        } else send_ack(id,0U);
        return;
    }
    if(p[0]=='M' && p[1]==',') {
        r=p+2;
        if(!read_num(&r,&id,1U)||id==0U||id>=60000U) return;
        if(!strcmp(r,"CHASE")) {switch_mode(GW_MODE_CHASE,now);send_ack(id,1U);}
        else if(!strcmp(r,"ALLON")) {switch_mode(GW_MODE_ALLON,now);send_ack(id,1U);}
        else if(!strcmp(r,"ALLOFF") || !strcmp(r,"STOP")) {
            switch_mode(GW_MODE_ALLOFF,now);send_ack(id,1U);
        } else send_ack(id,0U);
    }
}
static void rx_line(char *line,uint32_t now)
{
    size_t n=strlen(line);int a,b;uint8_t c=0U;
    if(n<5U||line[0]!='$'||line[n-3U]!='*') return;
    a=hexv(line[n-2U]);b=hexv(line[n-1U]);if(a<0||b<0) return;
    for(size_t i=1U;i<n-3U;i++) c^=(uint8_t)line[i];
    if(c!=(uint8_t)((a<<4)|b)) return;
    line[n-3U]='\0';handle_payload(line+1,now);
}
static void rx_drain(uint32_t now)
{
    for(uint8_t k=0;k<96U;k++) {
        if(s_r==s_w) break;
        uint8_t x=s_rx[s_r++]; /* uint8_t index wraps automatically */
        if(x=='\r') continue;
        if(x=='\n') {
            s_line[s_line_len]='\0';rx_line(s_line,now);s_line_len=0U;
        } else if(s_line_len<GW_LINE_MAX-1U) s_line[s_line_len++]=(char)x;
        else s_line_len=0U;
    }
}
void HAL_UART_RxCpltCallback(UART_HandleTypeDef *huart)
{
    if(huart->Instance==USART2) {
        uint8_t next=(uint8_t)(s_w+1U);
        if(next!=s_r) {s_rx[s_w]=s_byte;s_w=next;}
        (void)HAL_UART_Receive_IT(&huart2,(uint8_t *)&s_byte,1U);
    }
}
void HAL_UART_ErrorCallback(UART_HandleTypeDef *huart)
{
    if(huart->Instance==USART2) {
        (void)HAL_UART_AbortReceive(huart);
        (void)HAL_UART_Receive_IT(&huart2,(uint8_t *)&s_byte,1U);
    }
}
/* If CubeMX already generated USART2_IRQHandler in stm32g0xx_it.c, define
   GW_UART_IRQ_IN_IT_C and ensure that file calls HAL_UART_IRQHandler(&huart2).
   Otherwise the implementation below supplies the NVIC ISR automatically. */
#ifndef GW_UART_IRQ_IN_IT_C
void USART2_IRQHandler(void) { HAL_UART_IRQHandler(&huart2); }
#endif
void Gateway_UART_Init(void)
{
    uint32_t now=HAL_GetTick();
    s_r=s_w=0U;s_line_len=0U;
    s_node_due=now+250U;s_sum_due=now+250U;s_batch_due=now;
    HAL_NVIC_SetPriority(USART2_IRQn,2U,0U);
    HAL_NVIC_EnableIRQ(USART2_IRQn);
    (void)HAL_UART_Receive_IT(&huart2,(uint8_t *)&s_byte,1U);
}
static void send_node(uint8_t id,uint32_t now)
{
    sb_t s={{0},0};uint8_t online=0,seen=0,pwm=0,flags=0;
    uint16_t batt=0,iled=0,vdda=0;int8_t rssi=-127;
    uint32_t age=999999U;
    if(id==0U) {
        seen=1U;online=g_app.radio_ok;pwm=g_app.pwm_pct;
        batt=g_app.vbat_mV;iled=g_app.iled_uA;vdda=g_app.vdda_mV;
        rssi=g_app.last_rssi_dbm;flags=g_app.status_flags;age=0U;
    } else {
        volatile app_node_info_t *r=&g_app.remote[id];
        seen=r->valid;
        if(seen) {
            age=(uint32_t)(now-r->last_seen_ms);online=(uint8_t)(age<=90000UL);
            pwm=r->pwm_pct;batt=r->vbat_mv;iled=r->iled_ua;
            vdda=r->vdda_mv;rssi=r->rssi_dbm;flags=r->fault_flags;
        }
    }
    sb_text(&s,"N,");sb_num(&s,id);sb_char(&s,',');sb_num(&s,seen);sb_char(&s,',');
    sb_num(&s,online);sb_char(&s,',');sb_num(&s,pwm);sb_char(&s,',');
    sb_num(&s,batt);sb_char(&s,',');sb_num(&s,iled);sb_char(&s,',');
    sb_num(&s,vdda);sb_char(&s,',');sb_signed(&s,rssi);sb_char(&s,',');
    sb_num(&s,age);sb_char(&s,',');sb_num(&s,flags);send_sb(&s);
}
static void send_summary(uint32_t now)
{
    sb_t s={{0},0};sb_text(&s,"G,");sb_num(&s,s_mode);sb_char(&s,',');
    sb_num(&s,g_app.radio_ok);sb_char(&s,',');sb_num(&s,g_app.tx_cmd);sb_char(&s,',');
    sb_num(&s,g_app.cmd_ok);sb_char(&s,',');sb_num(&s,g_app.cmd_fail);sb_char(&s,',');
    sb_num(&s,g_app.offline_nodes_mask);sb_char(&s,',');
    sb_num(&s,g_app.mesh_link_down_mask);sb_char(&s,',');sb_num(&s,now);
    send_sb(&s);
}
void Gateway_UART_Task(void)
{
    uint16_t id;uint8_t n,pwm,ok;uint32_t now=HAL_GetTick();
    rx_drain(now);
    if(App_GatewayTakeResult(&id,&n,&pwm,&ok)) {
        if(id>=60000U) {
            if(s_batch_wait && id==s_batch_reqid && s_mode==s_batch_mode) {
                s_batch_wait=0U;
                if(s_mode==GW_MODE_ALLON || s_mode==GW_MODE_ALLOFF ||
                   s_mode==GW_MODE_MANUAL) s_batch_next++;
            }
        } else send_done(id,n,pwm,ok);
    }
    if(s_mode==GW_MODE_CHASE && !g_app.auto_test && !App_GatewayBusy())
        (void)App_GatewayResumeChase();
    if((s_mode==GW_MODE_MANUAL || s_mode==GW_MODE_ALLON || s_mode==GW_MODE_ALLOFF) &&
       !s_batch_wait && (int32_t)(now-s_batch_due)>=0 && !App_GatewayBusy()) {
        if(s_mode==GW_MODE_MANUAL) {
            while(s_batch_next<6U && !(s_manual_mask & (1U<<s_batch_next)))
                s_batch_next++;  /* No heartbeat required for lights already off. */
        }
        if(s_batch_next<6U) {
            uint8_t value=(s_mode==GW_MODE_ALLON)?GW_ALL_ON_PCT:
                          (s_mode==GW_MODE_MANUAL)?s_manual_pwm[s_batch_next]:0U;
            if(s_internal_req>=65000U) s_internal_req=60000U;
            s_batch_reqid=++s_internal_req;
            if(App_GatewaySubmit(s_batch_next,value,s_batch_reqid)) {
                s_batch_wait=1U;s_batch_mode=s_mode;
            }
        } else if(s_mode==GW_MODE_ALLON || s_mode==GW_MODE_MANUAL) {
            s_batch_next=0U;
            s_batch_due=now+((s_mode==GW_MODE_ALLON)?GW_REFRESH_ALLON_MS:GW_REFRESH_MANUAL_MS);
        } else {
            s_mode=GW_MODE_STOP;
        }
    }
    /* Distribute six snapshots over ~4s instead of blocking all mesh hops. */
    if((int32_t)(now-s_node_due)>=0) {
        send_node(s_node_cursor,now);s_node_cursor=(uint8_t)((s_node_cursor+1U)%6U);
        s_node_due=now+GW_SEND_NODE_MS;
    }
    if((int32_t)(now-s_sum_due)>=0) {
        send_summary(now);s_sum_due=now+GW_SEND_SUMMARY_MS;
    }
}
#endif
