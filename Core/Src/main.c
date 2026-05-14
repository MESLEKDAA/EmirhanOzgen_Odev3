/* USER CODE BEGIN Header */
/**
  * @file           : main.c
  * @brief          : BSM316 - STM32F103C8T6 Komple Proje (Flash, EXTI, TIM2)
  */
/* USER CODE END Header */

#include "main.h"

/* --- HOCANIN İSTEDİĞİ FLASH HAFIZA ADRESİ (PAGE 63) --- */
#define FLASH_USER_PAGE_ADDR 0x0800FC00

TIM_HandleTypeDef htim2;

/* Kesme (Interrupt) değişkenleri (volatile olmak zorundalar) */
volatile uint32_t blink_count = 4;       // Şık d: 4 ile 7 arası değişecek
volatile uint16_t toggle_counter = 0;    // Yanıp sönme turunu sayar
volatile uint8_t is_waiting = 0;         // 5sn bekleme modunu tutar
volatile uint16_t wait_seconds = 0;      // Beklenen saniyeyi sayar
volatile uint32_t prev_tick_count = 0;   // Bouncing engellemek için (Sayfa 47)
volatile uint8_t save_to_flash_flag = 0; // Ana döngüde Flash'a yazmak için bayrak

void SystemClock_Config(void);
static void MX_GPIO_Init(void);
static void MX_TIM2_Init(void);

/* =================================================================
   ŞIK E & F: FLASH HAFIZA OKUMA VE YAZMA FONKSİYONLARI
   ================================================================= */
uint32_t Read_Flash(void) {
    return *(volatile uint32_t*)FLASH_USER_PAGE_ADDR;
}

void Write_Flash(uint32_t data) {
    HAL_FLASH_Unlock();
    FLASH_EraseInitTypeDef EraseInitStruct;
    uint32_t PageError;
    EraseInitStruct.TypeErase   = FLASH_TYPEERASE_PAGES;
    EraseInitStruct.PageAddress = FLASH_USER_PAGE_ADDR;
    EraseInitStruct.NbPages     = 1;

    // Önce o sayfayı sil, sonra yeni değeri yaz
    if (HAL_FLASHEx_Erase(&EraseInitStruct, &PageError) == HAL_OK) {
        HAL_FLASH_Program(FLASH_TYPEPROGRAM_WORD, FLASH_USER_PAGE_ADDR, data);
    }
    HAL_FLASH_Lock();
}

int main(void)
{
  HAL_Init();
  SystemClock_Config();
  MX_GPIO_Init();
  // TIM2'yi henüz BAŞLATMIYORUZ, çünkü önce 3 saniye buton kontrolü var.

  /* =================================================================
     ŞIK G: SİSTEM BAŞLARKEN 3 SANİYE BUTONA BASILI TUTMA KONTROLÜ
     ================================================================= */
  uint32_t start_time = HAL_GetTick();
  uint8_t is_factory_reset = 0;

  // Cihaza elektrik verildiği an PA0 pini (buton) aktif mi?
  if (HAL_GPIO_ReadPin(GPIOA, GPIO_PIN_0) == GPIO_PIN_SET) 
  {
      // Eğer basılıysa, bırakana kadar veya 3 saniye dolana kadar burada bekle
      while (HAL_GPIO_ReadPin(GPIOA, GPIO_PIN_0) == GPIO_PIN_SET) 
      {
          if ((HAL_GetTick() - start_time) >= 3000) // Tam 3 saniye dolduysa
          {
              is_factory_reset = 1; // Fabrika ayarlarına dön bayrağını çek
              break; // Döngüden çık
          }
      }
      
      // İşlem bitene kadar parmağını çekmesini bekle ki sistem normale dönsün
      while(HAL_GPIO_ReadPin(GPIOA, GPIO_PIN_0) == GPIO_PIN_SET);
      HAL_Delay(100); 
      __HAL_GPIO_EXTI_CLEAR_IT(GPIO_PIN_0); // Cımbız çekerken oluşan sahte kesmeleri temizle
  }

  /* =================================================================
     ŞIK E & F: FLASH'TAN DEĞER OKUMA VEYA SIFIRLAMA
     ================================================================= */
  if (is_factory_reset == 1) 
  {
      blink_count = 4; // Fabrika ayarı
      Write_Flash(4);  // Şık g gereği flash'a yaz
  }
  else 
  {
      uint32_t flash_val = Read_Flash();
      
      // Şık f: Eğer Flash daha önce hiç yazılmamışsa (0xFFFF...) veya değer bozuksa
      if (flash_val > 7 || flash_val < 4) 
      {
          blink_count = 4;
          Write_Flash(4);
      }
      else 
      {
          blink_count = flash_val; // Şık e: Sorun yoksa son değeri Flash'tan al
      }
  }

  /* İşlemler bitti, artık periyodik zamanlayıcıyı başlatabiliriz */
  MX_TIM2_Init();
  HAL_TIM_Base_Start_IT(&htim2); // Şık a: TIM2 kesmesini başlat

  /* --- ANA DÖNGÜ --- */
  while (1)
  {
      // Şık e: Değer her değiştiğinde MCU Flash'ına yaz.
      // (Flash yazma işlemi ağır olduğu için kesme (interrupt) içinde değil, 
      // ana döngüde yapılması en doğru mühendislik pratiğidir.)
      if (save_to_flash_flag == 1) 
      {
          Write_Flash(blink_count); 
          save_to_flash_flag = 0;
      }
  }
}

void SystemClock_Config(void)
{
  RCC_OscInitTypeDef RCC_OscInitStruct = {0};
  RCC_ClkInitTypeDef RCC_ClkInitStruct = {0};

  RCC_OscInitStruct.OscillatorType = RCC_OSCILLATORTYPE_HSI;
  RCC_OscInitStruct.HSIState = RCC_HSI_ON;
  RCC_OscInitStruct.HSICalibrationValue = RCC_HSICALIBRATION_DEFAULT;
  RCC_OscInitStruct.PLL.PLLState = RCC_PLL_NONE;
  if (HAL_RCC_OscConfig(&RCC_OscInitStruct) != HAL_OK) { Error_Handler(); }

  RCC_ClkInitStruct.ClockType = RCC_CLOCKTYPE_HCLK|RCC_CLOCKTYPE_SYSCLK|RCC_CLOCKTYPE_PCLK1|RCC_CLOCKTYPE_PCLK2;
  RCC_ClkInitStruct.SYSCLKSource = RCC_SYSCLKSOURCE_HSI;
  RCC_ClkInitStruct.AHBCLKDivider = RCC_SYSCLK_DIV1;
  RCC_ClkInitStruct.APB1CLKDivider = RCC_HCLK_DIV1;
  RCC_ClkInitStruct.APB2CLKDivider = RCC_HCLK_DIV1;

  if (HAL_RCC_ClockConfig(&RCC_ClkInitStruct, FLASH_LATENCY_0) != HAL_OK) { Error_Handler(); }
}

/* ŞIK A: TIM2 KONFİGÜRASYONU (Saniyede 1 Kere Interrupt) */
static void MX_TIM2_Init(void)
{
  TIM_ClockConfigTypeDef sClockSourceConfig = {0};
  TIM_MasterConfigTypeDef sMasterConfig = {0};

  htim2.Instance = TIM2;
  htim2.Init.Prescaler = 7999;
  htim2.Init.CounterMode = TIM_COUNTERMODE_UP;
  htim2.Init.Period = 999; // 8MHz / 8000 / 1000 = 1 Hz (Tam 1 Saniye)
  htim2.Init.ClockDivision = TIM_CLOCKDIVISION_DIV1;
  htim2.Init.AutoReloadPreload = TIM_AUTORELOAD_PRELOAD_DISABLE;
  if (HAL_TIM_Base_Init(&htim2) != HAL_OK) { Error_Handler(); }
  
  sClockSourceConfig.ClockSource = TIM_CLOCKSOURCE_INTERNAL;
  if (HAL_TIM_ConfigClockSource(&htim2, &sClockSourceConfig) != HAL_OK) { Error_Handler(); }
  
  sMasterConfig.MasterOutputTrigger = TIM_TRGO_RESET;
  sMasterConfig.MasterSlaveMode = TIM_MASTERSLAVEMODE_DISABLE;
  if (HAL_TIMEx_MasterConfigSynchronization(&htim2, &sMasterConfig) != HAL_OK) { Error_Handler(); }
}

static void MX_GPIO_Init(void)
{
  GPIO_InitTypeDef GPIO_InitStruct = {0};

  __HAL_RCC_GPIOC_CLK_ENABLE();
  __HAL_RCC_GPIOA_CLK_ENABLE();

  /* PC13 (Dahili LED) Konfigürasyonu */
  HAL_GPIO_WritePin(GPIOC, GPIO_PIN_13, GPIO_PIN_SET); // SET = Sönük
  GPIO_InitStruct.Pin = GPIO_PIN_13;
  GPIO_InitStruct.Mode = GPIO_MODE_OUTPUT_PP;
  GPIO_InitStruct.Pull = GPIO_NOPULL;
  GPIO_InitStruct.Speed = GPIO_SPEED_FREQ_LOW;
  HAL_GPIO_Init(GPIOC, &GPIO_InitStruct);

  /* ŞIK H: PA1 GPIO Output ve Lojik 0 Olarak Ayarlanması */
  HAL_GPIO_WritePin(GPIOA, GPIO_PIN_1, GPIO_PIN_RESET); // RESET = Lojik 0
  GPIO_InitStruct.Pin = GPIO_PIN_1;
  GPIO_InitStruct.Mode = GPIO_MODE_OUTPUT_PP;
  GPIO_InitStruct.Pull = GPIO_NOPULL;
  GPIO_InitStruct.Speed = GPIO_SPEED_FREQ_LOW;
  HAL_GPIO_Init(GPIOA, &GPIO_InitStruct);

  /* PA0 (Buton) EXTI Konfigürasyonu */
  GPIO_InitStruct.Pin = GPIO_PIN_0;
  GPIO_InitStruct.Mode = GPIO_MODE_IT_RISING; // Yükselen kenar tetiklemesi
  GPIO_InitStruct.Pull = GPIO_PULLDOWN;       // Dahili pull-down direnci
  HAL_GPIO_Init(GPIOA, &GPIO_InitStruct);

  /* EXTI line0 Kesme Önceliği (Bouncing için önemli) */
  HAL_NVIC_SetPriority(EXTI0_IRQn, 0, 0); 
  HAL_NVIC_EnableIRQ(EXTI0_IRQn);
}

// PA0 Butonu için Donanımsal Kesme Yönlendiricisi
void EXTI0_IRQHandler(void)
{
  HAL_GPIO_EXTI_IRQHandler(GPIO_PIN_0);
}

/* =================================================================
   ŞIK D: BUTONA BASILMA KESMESİ (Bouncing Effect ile birlikte)
   ================================================================= */
void HAL_GPIO_EXTI_Callback(uint16_t GPIO_Pin)
{
    uint32_t cur_tick = HAL_GetTick(); 
    
    // Hocanın Notları Sayfa 47: Bouncing çözümü. 
    // Cımbız kullandığın için hocanın 300 değerini cımbıza uyumlu 400 yaptık.
    if((cur_tick - prev_tick_count) < 400) return; 
    else prev_tick_count = cur_tick; 

    if (GPIO_Pin == GPIO_PIN_0) 
    {
        // Şık d: Değer 7'den küçükse artır, 7 ise 4'e dön
        if (blink_count < 7) {
            blink_count++;
        } else {
            blink_count = 4;
        }
        
        save_to_flash_flag = 1; // Flash'a yazılmak üzere ana döngüye haber gönder

        // Değer değiştiği an mevcut döngüyü sıfırla ki yeni sayıya anında geçsin
        toggle_counter = 0;
        is_waiting = 0;
        wait_seconds = 0;
        HAL_GPIO_WritePin(GPIOC, GPIO_PIN_13, GPIO_PIN_SET); // LED'i söndür
    }
}

/* =================================================================
   ŞIK B & C: HAL_Delay KULLANMADAN TIM2 KESMESİ İLE YÖNETİM
   ================================================================= */
void HAL_TIM_PeriodElapsedCallback(TIM_HandleTypeDef *htim)
{
    if (htim->Instance == TIM2) 
    {
        // YANIP SÖNME AŞAMASI
        if (is_waiting == 0) 
        {
            HAL_GPIO_TogglePin(GPIOC, GPIO_PIN_13); // Şık b
            toggle_counter++; 

            // 1 Yanma + 1 Sönme işlemi 2 tur sayıldığı için *2 yapıyoruz
            if (toggle_counter >= (blink_count * 2)) 
            {
                is_waiting = 1;     // Bekleme aşamasına geç
                toggle_counter = 0; // Sayacı bir sonraki döngü için sıfırla
                HAL_GPIO_WritePin(GPIOC, GPIO_PIN_13, GPIO_PIN_SET); // Şık c: Tamamen söndür
            }
        }
        // BEKLEME AŞAMASI
        else 
        {
            wait_seconds++; 
            if (wait_seconds >= 5) // Şık c: 5 saniye bekle
            {
                is_waiting = 0;    // Başa dön, yanıp sönme aşamasına geç
                wait_seconds = 0;  
            }
        }
    }
}

void Error_Handler(void)
{
  __disable_irq();
  while (1) {}
}

#ifdef  USE_FULL_ASSERT
void assert_failed(uint8_t *file, uint32_t line) {}
#endif