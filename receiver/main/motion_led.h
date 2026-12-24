#ifndef MOTION_LED_H
#define MOTION_LED_H

// Include header file
#include <stdbool.h>
#include <stdint.h>

// Macro definition
#define MOTION_LED_GPIO         2       // Built-in LED on DevKit V1

// Structure and enum declaration
typedef void void_t;
typedef bool boolean_t;

// Function declaration
void_t vMotionInit(void_t);
boolean_t bMotionIsActive(void_t);
void_t vMotionUpdate(const int8_t *piCsiBuf, uint16_t uLen);

#endif // MOTION_LED_H
