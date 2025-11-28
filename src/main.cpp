// Copyright (C) 2025 Matías S. Ávalos (@tute-avalos)
//
// This file is part of stm32f411-rtos-mutex.
//
// stm32f411-rtos-mutex is free software: you can redistribute it and/or modify
// it under the terms of the GNU General Public License as published by
// the Free Software Foundation, either version 3 of the License, or
// (at your option) any later version.
//
// stm32f411-rtos-mutex is distributed in the hope that it will be useful,
// but WITHOUT ANY WARRANTY; without even the implied warranty of
// MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
// GNU General Public License for more details.
//
// You should have received a copy of the GNU General Public License
// along with stm32f411-rtos-mutex.  If not, see <https://www.gnu.org/licenses/>.
/**
 * @file main.cpp
 * @author Matías S. Ávalos (msavalos@gmail.com)
 * @brief Ejemplo mínimo de uso de mutex y notificaciones en FreeRTOS con STM32F411ve y libopencm3
 * @version 0.1
 * @date 2025-11-28
 *
 * @copyright Copyright (c) 2025
 *
 */
#include <FreeRTOS.h>
#include <libopencm3/cm3/nvic.h>
#include <libopencm3/cm3/systick.h>
#include <libopencm3/stm32/exti.h>
#include <libopencm3/stm32/flash.h>
#include <libopencm3/stm32/gpio.h>
#include <libopencm3/stm32/rcc.h>
#include <semphr.h>
#include <task.h>

static volatile bool sentido_giro{true};
// Handle de la Tarea Manejadora (necesario para la ISR)
static TaskHandle_t xHandlerTask{NULL};
// Handle del Mutex (para acceso exclusivo a g_shared_counter)
static SemaphoreHandle_t xMutex{NULL};

void setup_pll();
void setup_io();
void vGiroTask(void *pvParameters);
void vLEDSequenceTask(void *pvParameters);

int main() {
  // 1. Configurar el hardware (relojes, LEDs, botones, etc.)
  setup_pll();
  setup_io();
  // 2. Crear la tarea
  xMutex = xSemaphoreCreateMutex();
  if (xMutex != NULL) {
    // xTaskCreate( código, nombre, stack en palabras, parámetro, prioridad, handle )
    xTaskCreate(vGiroTask,                // Puntero a la función de la tarea
                "GiroTask",               // Nombre para depuración
                configMINIMAL_STACK_SIZE, // Stack depth: 128 palabras
                NULL,                     // Parámetros (no se usan en este caso)
                configMAX_PRIORITIES - 2, // Prioridad alta menos que la de LEDSequence
                &xHandlerTask);           // Guardar el handle de la tarea "Manejadora"

    // xTaskCreate( código, nombre, stack en palabras, parámetro, prioridad, handle )
    xTaskCreate(vLEDSequenceTask,         // Puntero a la función de la tarea
                "LEDSequence",            // Nombre para depuración
                configMINIMAL_STACK_SIZE, // Stack depth: 128 palabras
                NULL,                     // Parámetros (no se usan en este caso)
                configMAX_PRIORITIES - 1, // Prioridad alta (ej. 4 de 5)
                NULL);                    // Handle de tarea (no necesario aquí)
  }

  // 3. Iniciar el Scheduler (Esta función nunca debería retornar)
  vTaskStartScheduler();

  while (true);
}

void setup_pll() {
  // Configura el reloj a 96 MHz usando HSE como fuente
  const struct rcc_clock_scale myclock = {
      .pllm = 4,                             // Divisor del HSE, 8 MHz / 8 = 2 MHz
      .plln = 192,                           // Multiplicador PLL, 2 MHz * 192 = 384 MHz
      .pllp = 4,                             // PLLP divisor: 384 MHz / 4 = 96 MHz para CPU
      .pllq = 8,                             // PLLQ divisor: 384 MHz / 8 = 48 MHz para USB
      .pllr = 0,                             // PLLR
      .pll_source = RCC_CFGR_PLLSRC_HSE_CLK, // Fuente del PLL el HSE (8Mhz)
      .flash_config = FLASH_ACR_DCEN | FLASH_ACR_ICEN | FLASH_ACR_LATENCY_2WS,
      .hpre = RCC_CFGR_HPRE_DIV_NONE,  // No se divide el bus AHB
      .ppre1 = RCC_CFGR_PPRE_DIV_2,    // APB1 se divide por 2, 96 MHz / 2 = 48 MHz
      .ppre2 = RCC_CFGR_PPRE_DIV_NONE, // APB2 no se divide, 96 MHz
      .voltage_scale = PWR_SCALE1,     // Voltaje para frecuencias altas
      .ahb_frequency = 96000000UL,     // Frecuencia del bus AHB: 96 MHz
      .apb1_frequency = 48000000UL,    // Frecuencia del bus APB1: 48 MHz
      .apb2_frequency = 96000000UL,    // Frecuencia del bus APB2: 96 MHz
  };
  // Llamar a la función para configurar el reloj del sistema
  rcc_clock_setup_pll(&myclock);
}

void setup_io() {
  rcc_periph_clock_enable(RCC_GPIOD);
  rcc_periph_clock_enable(RCC_GPIOA);
  // Configuración de los LEDs
  gpio_mode_setup(GPIOD, GPIO_MODE_OUTPUT, GPIO_PUPD_NONE, GPIO12 | GPIO13 | GPIO14 | GPIO15);
  gpio_clear(GPIOD, GPIO12 | GPIO13 | GPIO14 | GPIO15);
  // Configuración del botón en PA0 con EXTI0
  rcc_periph_clock_enable(RCC_SYSCFG);
  gpio_mode_setup(GPIOA, GPIO_MODE_INPUT, GPIO_PUPD_NONE, GPIO0);
  exti_select_source(EXTI0, GPIOA);
  exti_set_trigger(EXTI0, EXTI_TRIGGER_RISING);
  exti_enable_request(EXTI0);
  // No usar prioridad 0 (la más alta), para que FreeRTOS pueda gestionar las interrupciones
  nvic_set_priority(NVIC_EXTI0_IRQ, 5);
  nvic_enable_irq(NVIC_EXTI0_IRQ);
}

void vGiroTask(void *pvParameters __attribute__((unused))) {
  const TickType_t xMaxWaitTime{pdMS_TO_TICKS(4)};
  while (true) {
    // 1. Esperar la notificación del ISR.
    // ulTaskNotifyTake(pdTRUE, ...) actúa como un semáforo binario
    // (limpia el contador al salir)
    uint32_t ulEvents{ulTaskNotifyTake(pdTRUE, portMAX_DELAY)}; // Espera indefinida
    if (ulEvents > 0) {
      // Antirebote software de 125 ms
      static TickType_t xLastWakeTime{0};
      TickType_t xNow{xTaskGetTickCount()};
      if ((xNow - xLastWakeTime) >= pdMS_TO_TICKS(125)) {
        xLastWakeTime = xNow;
        // Si han pasado 125 ms desde el último evento:
        // 2. Evento recibido. Intentar tomar el Mutex para modificar sentido_giro.
        if (xSemaphoreTake(xMutex, xMaxWaitTime) == pdPASS) {
          // Zona crítica: acceso exclusivo al recurso.
          sentido_giro = !sentido_giro;
          gpio_clear(GPIOD, GPIO12 | GPIO13 | GPIO14 | GPIO15);
          // Fin de la zona crítica.
          xSemaphoreGive(xMutex); // 3. Liberar el Mutex.
        }
      }
    }
  }
}

void vLEDSequenceTask(void *pvParameters __attribute__((unused))) {
  const TickType_t xMaxWaitTime{pdMS_TO_TICKS(4)};
  const int LEDS[]{GPIO12, GPIO13, GPIO14, GPIO15};
  int8_t i{0};
  bool sentido_giro_local{true};
  while (true) {
    // 1. Intentar tomar el Mutex. Bloquea si la Manejadora lo tiene.
    if (xSemaphoreTake(xMutex, xMaxWaitTime) == pdPASS) {
      // Zona crítica: leer la variable.
      sentido_giro_local = sentido_giro;
      // Fin de la zona crítica.
      xSemaphoreGive(xMutex); // 2. Liberar el Mutex.
    }
    gpio_toggle(GPIOD, LEDS[i]);
    if (sentido_giro_local) {
      i++;
      i %= 4;
    } else {
      i--;
      if (i == -1) i = 3;
    }
    vTaskDelay(pdMS_TO_TICKS(125)); // Retardo de 125 ms
  }
}

void exti0_isr() {
  // Notificar a la tarea manejadora desde la ISR
  BaseType_t xHigherPriorityTaskWoken{pdFALSE};
  vTaskNotifyGiveFromISR(xHandlerTask, &xHigherPriorityTaskWoken);
  // Limpiar la petición de EXTI0
  exti_reset_request(EXTI0);
  // Realizar un cambio de contexto si es necesario
  portYIELD_FROM_ISR(xHigherPriorityTaskWoken);
}
