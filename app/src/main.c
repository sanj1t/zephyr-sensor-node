#include <zephyr/kernel.h>
#include <zephyr/logging/log.h>
#include "app_state.h"
#include "sensor_module.h"
#include "command_module.h"
#include "watchdog_module.h"

LOG_MODULE_REGISTER(app, LOG_LEVEL_INF);

#define CONSUMER_POLL_MS 1000

int main(void)
{
    int ret = app_state_init();
    if (ret != 0) {
        LOG_ERR("Failed to initialize app state: %d", ret);
        return ret;
    }

    ret = watchdog_module_init();
    if (ret != 0) {
        LOG_ERR("Failed to initialize watchdog module: %d", ret);
        return ret;
    }

    ret = sensor_module_init();
    if (ret != 0) {
        LOG_ERR("Failed to initialize sensor module: %d", ret);
        return ret;
    }

    ret = command_module_init();
    if (ret != 0) {
        LOG_ERR("Failed to initialize command module: %d", ret);
        return ret;
    }

    LOG_INF("zephyr-sensor-node booting on native_sim");
    LOG_INF("Shell-based command interface active");

    struct k_msgq *sensor_q = sensor_module_get_msgq();
    struct k_sem *sample_sem = sensor_module_get_sample_sem();

    while (1) {
        if (k_sem_take(sample_sem, K_MSEC(CONSUMER_POLL_MS)) == 0) {
            sensor_sample_t sample;

            if (k_msgq_get(sensor_q, &sample, K_NO_WAIT) == 0) {
                app_state_inc_samples_processed();
                app_state_update_processing_seen(k_uptime_get());

                system_state_t state = app_state_get_copy();

                LOG_INF("Consumed sample seq=%u value=%d produced=%u processed=%u drops=%u fault_mode=%d",
                        sample.seq,
                        sample.value,
                        state.samples_produced,
                        state.samples_processed,
                        state.queue_drops,
                        state.fault_mode_enabled);
            }
        }

        app_state_inc_heartbeat();
        watchdog_feed_consumer();
    }

    return 0;
}
