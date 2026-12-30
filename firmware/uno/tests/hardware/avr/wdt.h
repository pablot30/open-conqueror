// A stand-in for avr-libc's watchdog. robot.cpp notices when it would reset.
#ifndef OC_TESTS_WDT_H
#define OC_TESTS_WDT_H

const int WDTO_250MS = 250;  // milliseconds here, a register value on the UNO

void wdt_enable(int timeout);
void wdt_reset();

#endif  // OC_TESTS_WDT_H
