/* мок CMSIS только для синтаксической проверки */
#include <stdint.h>
#define __IO volatile
typedef struct { __IO uint32_t MODER, OTYPER, OSPEEDR, PUPDR, IDR, ODR, BSRR, LCKR, AFR[2]; } GPIO_TypeDef;
typedef struct { __IO uint32_t CR1, CR2, SMCR, DIER, SR, EGR, CCMR1, CCMR2, CCER, CNT, PSC, ARR, RCR, CCR1, CCR2, CCR3, CCR4, BDTR; } TIM_TypeDef;
typedef struct { __IO uint32_t CR1, CR2, SR, DR; } SPI_TypeDef;
typedef struct { __IO uint32_t SR, CR1, CR2, SMPR1, SMPR2, SQR1, SQR2, SQR3, DR; } ADC_TypeDef;
typedef struct { __IO uint32_t CSR, CCR, CDR; } ADC_Common_TypeDef;
typedef struct { __IO uint32_t CR, NDTR, PAR, M0AR, M1AR, FCR; } DMA_Stream_TypeDef;
typedef struct { __IO uint32_t LISR, HISR, LIFCR, HIFCR; } DMA_TypeDef;
typedef struct { __IO uint32_t AHB1ENR, APB1ENR, APB2ENR, APB2RSTR; } RCC_TypeDef;
typedef struct { __IO uint32_t ACR, KEYR, OPTKEYR, SR, CR; } FLASH_TypeDef;
typedef struct { __IO uint32_t CTRL; } SysTick_Type;
typedef struct { __IO uint32_t ICER[8], ICPR[8]; } NVIC_Type;
typedef struct { __IO uint32_t VTOR; } SCB_Type;
extern GPIO_TypeDef *GPIOA, *GPIOB, *GPIOC; extern TIM_TypeDef *TIM1, *TIM2, *TIM5, *TIM9;
extern SPI_TypeDef *SPI1, *SPI2; extern ADC_TypeDef *ADC1; extern ADC_Common_TypeDef *ADC1_COMMON;
extern DMA_Stream_TypeDef *DMA1_Stream4; extern DMA_TypeDef *DMA1; extern RCC_TypeDef *RCC; extern FLASH_TypeDef *FLASH;
extern SysTick_Type *SysTick; extern NVIC_Type *NVIC; extern SCB_Type *SCB;
typedef enum { TIM5_IRQn = 50, TIM1_BRK_TIM9_IRQn = 24, OTG_FS_IRQn = 67 } IRQn_Type;
void NVIC_SetPriority(IRQn_Type, uint32_t); void NVIC_EnableIRQ(IRQn_Type); void NVIC_SystemReset(void);
uint32_t __get_PRIMASK(void); void __disable_irq(void); void __enable_irq(void); void __set_MSP(uint32_t); void __DSB(void);
#define B(n) (1u<<(n))
#define RCC_AHB1ENR_GPIOAEN B(0)
#define RCC_AHB1ENR_GPIOBEN B(1)
#define RCC_AHB1ENR_GPIOCEN B(2)
#define RCC_AHB1ENR_DMA1EN B(21)
#define RCC_APB1ENR_TIM2EN B(0)
#define RCC_APB1ENR_TIM5EN B(3)
#define RCC_APB1ENR_SPI2EN B(14)
#define RCC_APB2ENR_TIM1EN B(0)
#define RCC_APB2ENR_TIM9EN B(16)
#define RCC_APB2ENR_ADC1EN B(8)
#define RCC_APB2ENR_SPI1EN B(12)
#define RCC_APB2RSTR_SPI1RST B(12)
#define TIM_CR1_CEN B(0)
#define TIM_CR1_ARPE B(7)
#define TIM_CCMR1_OC1PE B(3)
#define TIM_CCER_CC1E B(0)
#define TIM_BDTR_MOE B(15)
#define TIM_EGR_UG B(0)
#define TIM_DIER_UIE B(0)
#define TIM_SR_UIF B(0)
#define ADC_CCR_ADCPRE (3u<<16)
#define ADC_CCR_ADCPRE_0 B(16)
#define ADC_CR2_ADON B(0)
#define ADC_CR2_SWSTART B(30)
#define ADC_SR_EOC B(1)
#define SPI_CR1_MSTR B(2)
#define SPI_CR1_BR_0 B(3)
#define SPI_CR1_SSM B(9)
#define SPI_CR1_SSI B(8)
#define SPI_CR1_SPE B(6)
#define SPI_CR1_BIDIMODE B(15)
#define SPI_CR1_BIDIOE B(14)
#define SPI_CR1_DFF B(11)
#define SPI_CR2_TXDMAEN B(1)
#define SPI_SR_TXE B(1)
#define SPI_SR_RXNE B(0)
#define SPI_SR_BSY B(7)
#define DMA_SxCR_EN B(0)
#define DMA_SxCR_MSIZE_0 B(13)
#define DMA_SxCR_PSIZE_0 B(11)
#define DMA_SxCR_MINC B(10)
#define DMA_SxCR_DIR_0 B(6)
#define DMA_SxCR_PL_1 B(17)
#define DMA_HISR_TCIF4 B(5)
#define FLASH_SR_BSY B(16)
#define FLASH_CR_LOCK B(31)
#define FLASH_CR_PSIZE_1 B(9)
#define FLASH_CR_SER B(1)
#define FLASH_CR_STRT B(16)
#define FLASH_CR_PG B(0)
