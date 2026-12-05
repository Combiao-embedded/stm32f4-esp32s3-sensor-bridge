/* USER CODE BEGIN Header */
/**
  ******************************************************************************
  * @file           : main.c
  * @brief          : Main program body
  ******************************************************************************
  * @attention
  *
  * Copyright (c) 2026 STMicroelectronics.
  * All rights reserved.
  *
  * This software is licensed under terms that can be found in the LICENSE file
  * in the root directory of this software component.
  * If no LICENSE file comes with this software, it is provided AS-IS.
  *
  ******************************************************************************
  */
/* USER CODE END Header */
/* Includes ------------------------------------------------------------------*/
#include "main.h"

/* Private includes ----------------------------------------------------------*/
/* USER CODE BEGIN Includes */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
/* USER CODE END Includes */

/* Private typedef -----------------------------------------------------------*/
/* USER CODE BEGIN PTD */

/* USER CODE END PTD */

/* Private define ------------------------------------------------------------*/
/* USER CODE BEGIN PD */

/* USER CODE END PD */

/* Private macro -------------------------------------------------------------*/
/* USER CODE BEGIN PM */

/* USER CODE END PM */

/* Private variables ---------------------------------------------------------*/
TIM_HandleTypeDef htim3;

UART_HandleTypeDef huart1;
UART_HandleTypeDef huart2;

/* USER CODE BEGIN PV */
static uint8_t uart1_rx_byte;

/* Single-byte command queue: interrupt writes, main loop reads. */
static volatile uint8_t command_queue[256];
static volatile uint8_t command_head = 0;
static volatile uint8_t command_tail = 0;
static volatile uint8_t command_rx_lost = 0;

static uint8_t door_open_candidate;
static uint8_t door_open;
static uint32_t reed_changed_at = 0;
static uint32_t telemetry_at = 0;
static uint8_t alarm_active;
static uint8_t saved_buzzer;
static uint8_t saved_rgb[3];
static uint8_t telemetry_pending = 1;

static uint8_t buzzer_on = 0;
static uint8_t rgb_r = 0;
static uint8_t rgb_g = 0;
static uint8_t rgb_b = 0;
/* USER CODE END PV */

/* Private function prototypes -----------------------------------------------*/
void SystemClock_Config(void);
static void MX_GPIO_Init(void);
static void MX_USART2_UART_Init(void);
static void MX_TIM3_Init(void);
static void MX_USART1_UART_Init(void);
/* USER CODE BEGIN PFP */

/* USER CODE END PFP */

/* Private user code ---------------------------------------------------------*/
/* USER CODE BEGIN 0 */
static void Send_Telemetry(const char *text)
{
  uint16_t length = (uint16_t)strlen(text);

  /* USART1 -> ESP32 */
  HAL_UART_Transmit(&huart1, (uint8_t *)text, length, 100);

  /* USART2 -> ST-LINK Virtual COM */
  HAL_UART_Transmit(&huart2, (uint8_t *)text, length, 100);
}

static void Set_RGB(uint8_t red, uint8_t green, uint8_t blue)
{
  rgb_r = red;
  rgb_g = green;
  rgb_b = blue;

  /* TIM3 ARR = 999: convert 0..255 to 0..1000. */
  __HAL_TIM_SET_COMPARE(
      &htim3, TIM_CHANNEL_1, ((uint32_t)red * 1000U) / 255U);

  __HAL_TIM_SET_COMPARE(
      &htim3, TIM_CHANNEL_2, ((uint32_t)green * 1000U) / 255U);

  __HAL_TIM_SET_COMPARE(
      &htim3, TIM_CHANNEL_3, ((uint32_t)blue * 1000U) / 255U);
}

static void Set_Buzzer(uint8_t enabled)
{
  buzzer_on = enabled ? 1U : 0U;

  HAL_GPIO_WritePin(
      GPIOC,
      GPIO_PIN_1,
      buzzer_on ? GPIO_PIN_SET : GPIO_PIN_RESET);

}

static void Latch_Alarm(void)
{
  saved_buzzer = buzzer_on;
  saved_rgb[0] = rgb_r;
  saved_rgb[1] = rgb_g;
  saved_rgb[2] = rgb_b;
  alarm_active = 1;
  Set_Buzzer(1);
  Set_RGB(255, 0, 0);
}

static void Apply_Command(const char *line)
{
  char red[4], green[4], blue[4];
  int end = 0;

  if (sscanf(line, " { \"ack\" : 1 } %n", &end) == 0 &&
      end > 0 && line[end] == '\0')
  {
    if (alarm_active)
    {
      alarm_active = 0;
      Set_Buzzer(saved_buzzer);
      Set_RGB(saved_rgb[0], saved_rgb[1], saved_rgb[2]);
      telemetry_pending = 1;
    }
    return;
  }

  if (alarm_active)
  {
    return;
  }

  char buzzer[2];
  end = 0;
  if (sscanf(line, " { \"buzzer\" : %1[01] } %n", buzzer, &end) == 1 &&
      end > 0 && line[end] == '\0')
  {
    Set_Buzzer(buzzer[0] == '1');
    telemetry_pending = 1;
    return;
  }

  end = 0;
  if (sscanf(line, " { \"rgb\" : [ %3[0-9] , %3[0-9] , %3[0-9] ] } %n",
             red, green, blue, &end) == 3 && end > 0 && line[end] == '\0')
  {
    int r = atoi(red);
    int g = atoi(green);
    int b = atoi(blue);
    if (r <= 255 && g <= 255 && b <= 255)
    {
      Set_RGB((uint8_t)r, (uint8_t)g, (uint8_t)b);
      telemetry_pending = 1;
    }
  }
}

static void Receive_Commands(void)
{
  static char line[96];
  static size_t length;
  static uint8_t discard_line;

  while (command_tail != command_head || command_rx_lost)
  {
    __disable_irq();
    if (command_rx_lost)
    {
      command_tail = command_head;
      command_rx_lost = 0;
      discard_line = 1;
    }
    if (command_tail == command_head)
    {
      __enable_irq();
      break;
    }
    uint8_t byte = command_queue[command_tail];
    command_tail = (uint8_t)(command_tail + 1U);
    __enable_irq();

    if (byte == '\n')
    {
      if (!discard_line)
      {
        line[length] = '\0';
        Apply_Command(line);
      }
      length = 0;
      discard_line = 0;
    }
    else if (!discard_line)
    {
      if (byte == '\0' || length == sizeof(line) - 1U)
      {
        discard_line = 1;
      }
      else
      {
        line[length++] = (char)byte;
      }
    }
  }
}

/* USER CODE END 0 */

/**
  * @brief  The application entry point.
  * @retval int
  */
int main(void)
{

  /* USER CODE BEGIN 1 */

  /* USER CODE END 1 */

  /* MCU Configuration--------------------------------------------------------*/

  /* Reset of all peripherals, Initializes the Flash interface and the Systick. */
  HAL_Init();

  /* USER CODE BEGIN Init */

  /* USER CODE END Init */

  /* Configure the system clock */
  SystemClock_Config();

  /* USER CODE BEGIN SysInit */

  /* USER CODE END SysInit */

  /* Initialize all configured peripherals */
  MX_GPIO_Init();
  MX_USART2_UART_Init();
  MX_TIM3_Init();
  MX_USART1_UART_Init();
  /* USER CODE BEGIN 2 */
  Set_Buzzer(0);
  Set_RGB(0, 0, 0);

  if (HAL_TIM_PWM_Start(&htim3, TIM_CHANNEL_1) != HAL_OK)
  {
    Error_Handler();
  }

  if (HAL_TIM_PWM_Start(&htim3, TIM_CHANNEL_2) != HAL_OK)
  {
    Error_Handler();
  }

  if (HAL_TIM_PWM_Start(&htim3, TIM_CHANNEL_3) != HAL_OK)
  {
    Error_Handler();
  }

  /* The pull-up reads low when the magnet closes the reed contact. */
  door_open_candidate = HAL_GPIO_ReadPin(GPIOC, GPIO_PIN_0) == GPIO_PIN_RESET;
  door_open = 0;

  reed_changed_at = HAL_GetTick();
  telemetry_at = HAL_GetTick();

  if (HAL_UART_Receive_IT(&huart1, &uart1_rx_byte, 1) != HAL_OK)
  {
    Error_Handler();
  }

  /* USER CODE END 2 */

  /* Infinite loop */
  /* USER CODE BEGIN WHILE */
  while (1)
  {
    /* USER CODE END WHILE */

    /* USER CODE BEGIN 3 */
    uint32_t now = HAL_GetTick();
    uint8_t magnet_present = HAL_GPIO_ReadPin(GPIOC, GPIO_PIN_0) == GPIO_PIN_RESET;

    if (magnet_present != door_open_candidate)
    {
      door_open_candidate = magnet_present;
      reed_changed_at = now;
    }

    if (door_open_candidate != door_open &&
        (uint32_t)(now - reed_changed_at) >= 30U)
    {
      door_open = door_open_candidate;
      HAL_GPIO_WritePin(GPIOA, GPIO_PIN_5, door_open ? GPIO_PIN_SET : GPIO_PIN_RESET);
      if (door_open && !alarm_active)
      {
        Latch_Alarm();
      }
      telemetry_pending = 1;
    }

    Receive_Commands();

    if (telemetry_pending || (uint32_t)(now - telemetry_at) >= 500U)
    {
      char message[96];
      telemetry_pending = 0;
      telemetry_at = now;

      snprintf(message, sizeof(message),
               "{\"reed\":%u,\"alarm\":%u,\"buzzer\":%u,\"rgb\":[%u,%u,%u]}\r\n",
               (unsigned int)(door_open),
               (unsigned int)alarm_active,
               (unsigned int)buzzer_on,
               (unsigned int)rgb_r,
               (unsigned int)rgb_g,
               (unsigned int)rgb_b);

      Send_Telemetry(message);
    }
  }
  /* USER CODE END 3 */
}

/**
  * @brief System Clock Configuration
  * @retval None
  */
void SystemClock_Config(void)
{
  RCC_OscInitTypeDef RCC_OscInitStruct = {0};
  RCC_ClkInitTypeDef RCC_ClkInitStruct = {0};

  /** Configure the main internal regulator output voltage
  */
  __HAL_RCC_PWR_CLK_ENABLE();
  __HAL_PWR_VOLTAGESCALING_CONFIG(PWR_REGULATOR_VOLTAGE_SCALE1);

  /** Initializes the RCC Oscillators according to the specified parameters
  * in the RCC_OscInitTypeDef structure.
  */
  RCC_OscInitStruct.OscillatorType = RCC_OSCILLATORTYPE_HSI;
  RCC_OscInitStruct.HSIState = RCC_HSI_ON;
  RCC_OscInitStruct.HSICalibrationValue = RCC_HSICALIBRATION_DEFAULT;
  RCC_OscInitStruct.PLL.PLLState = RCC_PLL_ON;
  RCC_OscInitStruct.PLL.PLLSource = RCC_PLLSOURCE_HSI;
  RCC_OscInitStruct.PLL.PLLM = 16;
  RCC_OscInitStruct.PLL.PLLN = 336;
  RCC_OscInitStruct.PLL.PLLP = RCC_PLLP_DIV4;
  RCC_OscInitStruct.PLL.PLLQ = 4;
  if (HAL_RCC_OscConfig(&RCC_OscInitStruct) != HAL_OK)
  {
    Error_Handler();
  }

  /** Initializes the CPU, AHB and APB buses clocks
  */
  RCC_ClkInitStruct.ClockType = RCC_CLOCKTYPE_HCLK|RCC_CLOCKTYPE_SYSCLK
                              |RCC_CLOCKTYPE_PCLK1|RCC_CLOCKTYPE_PCLK2;
  RCC_ClkInitStruct.SYSCLKSource = RCC_SYSCLKSOURCE_PLLCLK;
  RCC_ClkInitStruct.AHBCLKDivider = RCC_SYSCLK_DIV1;
  RCC_ClkInitStruct.APB1CLKDivider = RCC_HCLK_DIV2;
  RCC_ClkInitStruct.APB2CLKDivider = RCC_HCLK_DIV1;

  if (HAL_RCC_ClockConfig(&RCC_ClkInitStruct, FLASH_LATENCY_2) != HAL_OK)
  {
    Error_Handler();
  }
}

/**
  * @brief TIM3 Initialization Function
  * @param None
  * @retval None
  */
static void MX_TIM3_Init(void)
{

  /* USER CODE BEGIN TIM3_Init 0 */

  /* USER CODE END TIM3_Init 0 */

  TIM_ClockConfigTypeDef sClockSourceConfig = {0};
  TIM_MasterConfigTypeDef sMasterConfig = {0};
  TIM_OC_InitTypeDef sConfigOC = {0};

  /* USER CODE BEGIN TIM3_Init 1 */

  /* USER CODE END TIM3_Init 1 */
  htim3.Instance = TIM3;
  htim3.Init.Prescaler = 83;
  htim3.Init.CounterMode = TIM_COUNTERMODE_UP;
  htim3.Init.Period = 999;
  htim3.Init.ClockDivision = TIM_CLOCKDIVISION_DIV1;
  htim3.Init.AutoReloadPreload = TIM_AUTORELOAD_PRELOAD_DISABLE;
  if (HAL_TIM_Base_Init(&htim3) != HAL_OK)
  {
    Error_Handler();
  }
  sClockSourceConfig.ClockSource = TIM_CLOCKSOURCE_INTERNAL;
  if (HAL_TIM_ConfigClockSource(&htim3, &sClockSourceConfig) != HAL_OK)
  {
    Error_Handler();
  }
  if (HAL_TIM_PWM_Init(&htim3) != HAL_OK)
  {
    Error_Handler();
  }
  sMasterConfig.MasterOutputTrigger = TIM_TRGO_RESET;
  sMasterConfig.MasterSlaveMode = TIM_MASTERSLAVEMODE_DISABLE;
  if (HAL_TIMEx_MasterConfigSynchronization(&htim3, &sMasterConfig) != HAL_OK)
  {
    Error_Handler();
  }
  sConfigOC.OCMode = TIM_OCMODE_PWM1;
  sConfigOC.Pulse = 0;
  sConfigOC.OCPolarity = TIM_OCPOLARITY_HIGH;
  sConfigOC.OCFastMode = TIM_OCFAST_DISABLE;
  if (HAL_TIM_PWM_ConfigChannel(&htim3, &sConfigOC, TIM_CHANNEL_1) != HAL_OK)
  {
    Error_Handler();
  }
  if (HAL_TIM_PWM_ConfigChannel(&htim3, &sConfigOC, TIM_CHANNEL_2) != HAL_OK)
  {
    Error_Handler();
  }
  if (HAL_TIM_PWM_ConfigChannel(&htim3, &sConfigOC, TIM_CHANNEL_3) != HAL_OK)
  {
    Error_Handler();
  }
  /* USER CODE BEGIN TIM3_Init 2 */

  /* USER CODE END TIM3_Init 2 */
  HAL_TIM_MspPostInit(&htim3);

}

/**
  * @brief USART1 Initialization Function
  * @param None
  * @retval None
  */
static void MX_USART1_UART_Init(void)
{

  /* USER CODE BEGIN USART1_Init 0 */

  /* USER CODE END USART1_Init 0 */

  /* USER CODE BEGIN USART1_Init 1 */

  /* USER CODE END USART1_Init 1 */
  huart1.Instance = USART1;
  huart1.Init.BaudRate = 115200;
  huart1.Init.WordLength = UART_WORDLENGTH_8B;
  huart1.Init.StopBits = UART_STOPBITS_1;
  huart1.Init.Parity = UART_PARITY_NONE;
  huart1.Init.Mode = UART_MODE_TX_RX;
  huart1.Init.HwFlowCtl = UART_HWCONTROL_NONE;
  huart1.Init.OverSampling = UART_OVERSAMPLING_16;
  if (HAL_UART_Init(&huart1) != HAL_OK)
  {
    Error_Handler();
  }
  /* USER CODE BEGIN USART1_Init 2 */

  /* USER CODE END USART1_Init 2 */

}

/**
  * @brief USART2 Initialization Function
  * @param None
  * @retval None
  */
static void MX_USART2_UART_Init(void)
{

  /* USER CODE BEGIN USART2_Init 0 */

  /* USER CODE END USART2_Init 0 */

  /* USER CODE BEGIN USART2_Init 1 */

  /* USER CODE END USART2_Init 1 */
  huart2.Instance = USART2;
  huart2.Init.BaudRate = 115200;
  huart2.Init.WordLength = UART_WORDLENGTH_8B;
  huart2.Init.StopBits = UART_STOPBITS_1;
  huart2.Init.Parity = UART_PARITY_NONE;
  huart2.Init.Mode = UART_MODE_TX_RX;
  huart2.Init.HwFlowCtl = UART_HWCONTROL_NONE;
  huart2.Init.OverSampling = UART_OVERSAMPLING_16;
  if (HAL_UART_Init(&huart2) != HAL_OK)
  {
    Error_Handler();
  }
  /* USER CODE BEGIN USART2_Init 2 */

  /* USER CODE END USART2_Init 2 */

}

/**
  * @brief GPIO Initialization Function
  * @param None
  * @retval None
  */
static void MX_GPIO_Init(void)
{
  GPIO_InitTypeDef GPIO_InitStruct = {0};
  /* USER CODE BEGIN MX_GPIO_Init_1 */

  /* USER CODE END MX_GPIO_Init_1 */

  /* GPIO Ports Clock Enable */
  __HAL_RCC_GPIOC_CLK_ENABLE();
  __HAL_RCC_GPIOH_CLK_ENABLE();
  __HAL_RCC_GPIOA_CLK_ENABLE();
  __HAL_RCC_GPIOB_CLK_ENABLE();

  /*Configure GPIO pin Output Level */
  HAL_GPIO_WritePin(BUZZER_GPIO_Port, BUZZER_Pin, GPIO_PIN_RESET);

  /*Configure GPIO pin Output Level */
  HAL_GPIO_WritePin(LD2_GPIO_Port, LD2_Pin, GPIO_PIN_RESET);

  /*Configure GPIO pin : B1_Pin */
  GPIO_InitStruct.Pin = B1_Pin;
  GPIO_InitStruct.Mode = GPIO_MODE_IT_FALLING;
  GPIO_InitStruct.Pull = GPIO_NOPULL;
  HAL_GPIO_Init(B1_GPIO_Port, &GPIO_InitStruct);

  /*Configure GPIO pin : REED_Pin */
  GPIO_InitStruct.Pin = REED_Pin;
  GPIO_InitStruct.Mode = GPIO_MODE_INPUT;
  GPIO_InitStruct.Pull = GPIO_PULLUP;
  HAL_GPIO_Init(REED_GPIO_Port, &GPIO_InitStruct);

  /*Configure GPIO pin : BUZZER_Pin */
  GPIO_InitStruct.Pin = BUZZER_Pin;
  GPIO_InitStruct.Mode = GPIO_MODE_OUTPUT_PP;
  GPIO_InitStruct.Pull = GPIO_NOPULL;
  GPIO_InitStruct.Speed = GPIO_SPEED_FREQ_LOW;
  HAL_GPIO_Init(BUZZER_GPIO_Port, &GPIO_InitStruct);

  /*Configure GPIO pin : LD2_Pin */
  GPIO_InitStruct.Pin = LD2_Pin;
  GPIO_InitStruct.Mode = GPIO_MODE_OUTPUT_PP;
  GPIO_InitStruct.Pull = GPIO_NOPULL;
  GPIO_InitStruct.Speed = GPIO_SPEED_FREQ_LOW;
  HAL_GPIO_Init(LD2_GPIO_Port, &GPIO_InitStruct);

  /* USER CODE BEGIN MX_GPIO_Init_2 */

  /* USER CODE END MX_GPIO_Init_2 */
}

/* USER CODE BEGIN 4 */
void HAL_UART_RxCpltCallback(UART_HandleTypeDef *huart)
{
  if (huart->Instance == USART1)
  {
    uint8_t next_head =
        (uint8_t)((command_head + 1U) % sizeof(command_queue));

    if (next_head != command_tail && !command_rx_lost)
    {
      command_queue[command_head] = uart1_rx_byte;
      command_head = next_head;
    }
    else
    {
      command_rx_lost = 1;
    }

    HAL_UART_Receive_IT(&huart1, &uart1_rx_byte, 1);
  }
}
void HAL_UART_ErrorCallback(UART_HandleTypeDef *huart)
{
  if (huart->Instance == USART1)
  {
    command_rx_lost = 1;
    HAL_UART_Receive_IT(&huart1, &uart1_rx_byte, 1);
  }
}
/* USER CODE END 4 */

/**
  * @brief  This function is executed in case of error occurrence.
  * @retval None
  */
void Error_Handler(void)
{
  /* USER CODE BEGIN Error_Handler_Debug */
  /* User can add his own implementation to report the HAL error return state */
  __disable_irq();
  while (1)
  {
  }
  /* USER CODE END Error_Handler_Debug */
}
#ifdef USE_FULL_ASSERT
/**
  * @brief  Reports the name of the source file and the source line number
  *         where the assert_param error has occurred.
  * @param  file: pointer to the source file name
  * @param  line: assert_param error line source number
  * @retval None
  */
void assert_failed(uint8_t *file, uint32_t line)
{
  /* USER CODE BEGIN 6 */
  /* User can add his own implementation to report the file name and line number,
     ex: printf("Wrong parameters value: file %s on line %d\r\n", file, line) */
  /* USER CODE END 6 */
}
#endif /* USE_FULL_ASSERT */
