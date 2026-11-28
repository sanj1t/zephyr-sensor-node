#include <zephyr/kernel.h>
#include <zephyr/logging/log.h>
#include <zephyr/sys/atomic.h>
#include <zephyr/task_wdt/task_wdt.h>

#include "watchdog_module.h"
#include "app_state.h"

LOG_MODULE_REGISTER(watchdog_module, LOG_LEVEL_INF);

#define PRODUCER_TIMEOUT_MS 3000
#define CONSUMER_TIMEOUT_MS 3000

static int producer_ch = -1;
static int consumer_ch = -1;
static struct k_work expiry_work;
static atomic_t expired_channel = ATOMIC_INIT(-1);

static const char *channel_name(int ch)
{
    if (ch == producer_ch) {
        return "producer";
    }
    if (ch == consumer_ch) {
        return "consumer";
    }
    return "unknown";
}

static void expiry_work_handler(struct k_work *work)
{
    ARG_UNUSED(work);

    int ch = (int)atomic_get(&expired_channel);

    app_state_record_watchdog_expiry();
    LOG_ERR("Task watchdog expired: %s (channel %d)", channel_name(ch), ch);
}

static void wdt_callback(int channel_id, void *user_data)
{
    ARG_UNUSED(user_data);

    atomic_set(&expired_channel, channel_id);
    k_work_submit(&expiry_work);
}

int watchdog_module_init(void)
{
    int ret = task_wdt_init(NULL);

    if (ret != 0) {
        LOG_ERR("task_wdt_init failed: %d", ret);
        return ret;
    }

    k_work_init(&expiry_work, expiry_work_handler);

    producer_ch = task_wdt_add(PRODUCER_TIMEOUT_MS, wdt_callback, NULL);
    if (producer_ch < 0) {
        LOG_ERR("Failed to add producer channel: %d", producer_ch);
        return producer_ch;
    }

    consumer_ch = task_wdt_add(CONSUMER_TIMEOUT_MS, wdt_callback, NULL);
    if (consumer_ch < 0) {
        LOG_ERR("Failed to add consumer channel: %d", consumer_ch);
        return consumer_ch;
    }

    LOG_INF("Task watchdog active: producer=%d consumer=%d", producer_ch, consumer_ch);

    return 0;
}

void watchdog_feed_producer(void)
{
    if (producer_ch >= 0) {
        task_wdt_feed(producer_ch);
    }
}

void watchdog_feed_consumer(void)
{
    if (consumer_ch >= 0) {
        task_wdt_feed(consumer_ch);
    }
}
