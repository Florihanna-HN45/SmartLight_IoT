/* Desktop UART bridge smoke test. Does not use real radio or STM32 HAL. */
#include <assert.h>
#include <stdio.h>
#include <string.h>
#include <stdlib.h>
#include "gateway_uart.h"

USART_TypeDef mock_usart2;
UART_HandleTypeDef huart2={&mock_usart2};
volatile app_t g_app;
static uint32_t ticks=0U;
static uint8_t *receive_byte;
static char sent[32768];
static size_t sent_len;
static uint8_t busy=0, done=0,req_node,req_pwm;
static uint16_t req_id;
uint32_t HAL_GetTick(void){return ticks;}
int HAL_UART_Receive_IT(UART_HandleTypeDef *h,uint8_t *b,uint16_t n){(void)h;assert(n==1);receive_byte=b;return 0;}
int HAL_UART_AbortReceive(UART_HandleTypeDef *h){(void)h;return 0;}
int HAL_UART_Transmit(UART_HandleTypeDef *h,const uint8_t *b,uint16_t n,uint32_t timeout){(void)h;(void)timeout; assert(sent_len+n<sizeof(sent));memcpy(sent+sent_len,b,n);sent_len+=n;sent[sent_len]='\0';return 0;}
void HAL_UART_IRQHandler(UART_HandleTypeDef *h){(void)h;}
void HAL_NVIC_SetPriority(int i,uint32_t p,uint32_t q){(void)i;(void)p;(void)q;}
void HAL_NVIC_EnableIRQ(int i){(void)i;}
uint8_t App_GatewaySubmit(uint8_t node,uint8_t pwm,uint16_t id){if(busy)return 0;busy=1;done=0;req_node=node;req_pwm=pwm;req_id=id;return 1;}
uint8_t App_GatewayBusy(void){return busy;}
uint8_t App_GatewayTakeResult(uint16_t *id,uint8_t *node,uint8_t *pwm,uint8_t *success){if(!done)return 0;done=0;busy=0;*id=req_id;*node=req_node;*pwm=req_pwm;*success=1;return 1;}
void App_GatewayPause(void){g_app.auto_test=0;}
uint8_t App_GatewayResumeChase(void){if(busy)return 0;g_app.auto_test=1;return 1;}
void HAL_UART_RxCpltCallback(UART_HandleTypeDef *h);
static void feed(const char *payload){
 unsigned char crc=0;char f[110];unsigned n=0;f[n++]='$';
 for(const char *p=payload;*p;p++){f[n++]=*p;crc^=*p;}
 const char *hex="0123456789ABCDEF";f[n++]='*';f[n++]=hex[crc>>4];f[n++]=hex[crc&15];f[n++]='\n';
 for(unsigned i=0;i<n;i++){*receive_byte=(uint8_t)f[i];HAL_UART_RxCpltCallback(&huart2);}
}
int main(void){
 g_app.vbat_mV=3940;g_app.radio_ok=1;g_app.auto_test=1;
 Gateway_UART_Init();
 feed("C,7,4,70");Gateway_UART_Task();
 assert(req_id==7 && req_node==4 && req_pwm==70);
 assert(strstr(sent,"$A,7,1*")!=NULL);
 done=1;ticks=50;Gateway_UART_Task();
 assert(strstr(sent,"$D,7,4,70,1*")!=NULL);
 feed("M,8,ALLON");ticks=100;Gateway_UART_Task();
 assert(strstr(sent,"$A,8,1*")!=NULL);
 /* Node0,1,...6 auto requests, following 70% and ACK sequencing */
 assert(busy && req_node==0 && req_pwm==70 && req_id>=60000);
 done=1;ticks=150;Gateway_UART_Task();
 assert(busy && req_node==1 && req_pwm==70);
 printf("PASS UART framed command, ACK, DONE, ALLON 70%% scheduler\n");
 return 0;
}
