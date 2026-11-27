#ifndef GATEWAY_UART_H
#define GATEWAY_UART_H
#include "app.h"

/* Only Node0 uses USART2 -> ESP32-S3 (115200 8N1, 3.3V UART).
   Keep the RF application App_Init()/App_Run() unchanged in main.c. */
#if APP_NODE_ID == 0U
void Gateway_UART_Init(void);
void Gateway_UART_Task(void);
#endif
#endif
