#ifndef WATCHDOG_MODULE_H
#define WATCHDOG_MODULE_H

int watchdog_module_init(void);
void watchdog_feed_producer(void);
void watchdog_feed_consumer(void);

#endif
