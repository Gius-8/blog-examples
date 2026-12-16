#ifndef SERVICE_H
#define SERVICE_H

#include <stdint.h>

/* Update the temperature (hundredths of a degree) and notify subscribers. */
void service_update_temperature(int16_t centi);

/* Measurement period in seconds, written by the phone or the default value. */
uint16_t service_period_s(void);

/* Function called when the phone changes the period. */
void service_set_period_cb(void (*cb)(uint16_t period_s));

#endif
