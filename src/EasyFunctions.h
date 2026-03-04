#ifndef EASY_FUNCTIONS_H_
#define EASY_FUNCTIONS_H_

#include <Arduino.h>

// Function declarations
bool InterruptPending(unsigned long *prev_millis, unsigned int period, int mode);
String IPAddressString(IPAddress address);
String Float2SciStr(float number, int digits);

#endif /* EASY_FUNCTIONS_H_ */
