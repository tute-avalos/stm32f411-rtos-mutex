/**
 * Copyright (c) 2025 Matías S. Ávalos (@tute_avalos)
 *
 * This software is released under the MIT License.
 * https://opensource.org/licenses/MIT
 */
#include <FreeRTOS.h>
#include <libopencm3/stm32/gpio.h>
#include <task.h>

void vApplicationMallocFailedHook(void) {
  // Lógica de manejo de error si pvPortMalloc() retorna NULL
  gpio_clear(GPIOD, GPIO12);
  while (true) {
    gpio_toggle(GPIOD, GPIO12);
    for (volatile int i = 0; i < 100000; i++);
  }
}

void vApplicationStackOverflowHook(TaskHandle_t xTask, char *pcTaskName) {
  // Lógica de manejo de error en caso de desbordamiento de pila
  (void)xTask;
  (void)pcTaskName;
  gpio_clear(GPIOD, GPIO12);
  while (true) {
    gpio_toggle(GPIOD, GPIO12);
    for (volatile int i = 0; i < 100000; i++);
  }
}