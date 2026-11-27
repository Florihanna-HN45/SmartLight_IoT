/* HAL STM32G0 gia lap: chi dung de kiem tra cu phap C va logic tai PC.
 * KHONG duoc copy file nay vao project STM32CubeIDE! */
#ifndef MOCK_MAIN_H
#define MOCK_MAIN_H
#include <stdint.h>
#include <stddef.h>

typedef struct { uint32_t CR1; } SPI_TypeDef;
typedef struct { uint32_t ARR; uint32_t CCR1; } TIM_TypeDef;
typedef struct { uint32_t SamplingTimeCommon1; } ADC_InitTypeDef;
typedef struct { ADC_InitTypeDef Init; } ADC_HandleTypeDef;
typedef struct { SPI_TypeDef *Instance; } SPI_HandleTypeDef;
typedef struct { TIM_TypeDef *Instance; } TIM_HandleTypeDef;
typedef struct { volatile uint32_t ODR; } GPIO_TypeDef;
typedef struct { uint32_t Channel; uint32_t Rank; uint32_t SamplingTime; } ADC_ChannelConfTypeDef;
typedef struct { uint32_t Pin; uint32_t Mode; uint32_t Pull; } GPIO_InitTypeDef;
extern GPIO_TypeDef mock_gpio_a,mock_gpio_b,mock_gpio_c;
#define GPIOA (&mock_gpio_a)
#define GPIOB (&mock_gpio_b)
#define GPIOC (&mock_gpio_c)
#define GPIO_PIN_0  (1U<<0)
#define GPIO_PIN_1  (1U<<1)
#define GPIO_PIN_4  (1U<<4)
#define GPIO_PIN_6  (1U<<6)
#define GPIO_PIN_14 (1U<<14)
#define GPIO_MODE_ANALOG  1U
#define GPIO_NOPULL       0U
#define GPIO_PIN_RESET 0U
#define GPIO_PIN_SET   1U
#define HAL_OK 0
#define HAL_ERROR 1
#define SPI_CR1_BR 0x38U
#define SPI_BAUDRATEPRESCALER_16 0x18U
#define SPI_BAUDRATEPRESCALER_4 0x08U
#define __HAL_SPI_DISABLE(HANDLE) do {} while (0)
#define MODIFY_REG(REG, MASK, SET) do { (REG) = ((REG) & ~(MASK)) | (SET); } while (0)
#define ADC_SAMPLETIME_160CYCLES_5 7U
#define ADC_REGULAR_RANK_1 1U
#define ADC_SAMPLINGTIME_COMMON_1 1U
#define ADC_CHANNEL_VREFINT  13U
#define ADC_CHANNEL_8 8U
#define ADC_CHANNEL_1 1U
#define TIM_CHANNEL_1 1U
#define __HAL_TIM_GET_AUTORELOAD(H) ((H)->Instance->ARR)
#define __HAL_TIM_SET_AUTORELOAD(H,VALUE) do { (H)->Instance->ARR=(VALUE); } while(0)
#define __HAL_TIM_SET_COMPARE(H, CHANNEL, VALUE) do { (void)(CHANNEL); (H)->Instance->CCR1=(VALUE); } while (0)
uint32_t HAL_GetTick(void);
void HAL_Delay(uint32_t ms);
void HAL_GPIO_Init(GPIO_TypeDef *port, GPIO_InitTypeDef *cfg);
void HAL_GPIO_WritePin(GPIO_TypeDef *port, uint16_t pin, uint32_t value);
uint32_t HAL_GPIO_ReadPin(GPIO_TypeDef *port, uint16_t pin);
int HAL_ADC_DeInit(ADC_HandleTypeDef *h);
int HAL_ADC_Init(ADC_HandleTypeDef *h);
int HAL_ADCEx_Calibration_Start(ADC_HandleTypeDef *h);
int HAL_ADC_ConfigChannel(ADC_HandleTypeDef *h, ADC_ChannelConfTypeDef *c);
int HAL_ADC_Start(ADC_HandleTypeDef *h);
int HAL_ADC_PollForConversion(ADC_HandleTypeDef *h, uint32_t timeout);
uint32_t HAL_ADC_GetValue(ADC_HandleTypeDef *h);
int HAL_ADC_Stop(ADC_HandleTypeDef *h);
int HAL_TIM_PWM_Start(TIM_HandleTypeDef *h, uint32_t channel);
int HAL_SPI_TransmitReceive(SPI_HandleTypeDef *h,uint8_t *tx,uint8_t *rx,uint16_t n,uint32_t timeout);
/* UART simulator definitions for syntax-only checking (not production HAL). */
typedef struct { uint32_t dummy; } USART_TypeDef;
typedef struct { USART_TypeDef *Instance; } UART_HandleTypeDef;
extern USART_TypeDef mock_usart2;
#define USART2 (&mock_usart2)
#define USART2_IRQn 28
int HAL_UART_Transmit(UART_HandleTypeDef *,const uint8_t *,uint16_t,uint32_t);
int HAL_UART_Receive_IT(UART_HandleTypeDef *,uint8_t *,uint16_t);
int HAL_UART_AbortReceive(UART_HandleTypeDef *);
void HAL_UART_IRQHandler(UART_HandleTypeDef *);
void HAL_NVIC_SetPriority(int,uint32_t,uint32_t);
void HAL_NVIC_EnableIRQ(int);
#endif
