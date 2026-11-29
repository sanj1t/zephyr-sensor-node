#include <zephyr/ztest.h>
#include "sensor_logic.h"

ZTEST(sensor_logic, test_normal_cycles_20_to_30)
{
    int32_t normal = SENSOR_NORMAL_MIN;

    for (int i = 0; i <= (SENSOR_NORMAL_MAX - SENSOR_NORMAL_MIN); i++) {
        int32_t value = sensor_logic_generate(FAULT_NONE, i, 0, &normal);

        zassert_equal(value, SENSOR_NORMAL_MIN + i,
                      "expected %d, got %d", SENSOR_NORMAL_MIN + i, value);
    }

    zassert_equal(normal, SENSOR_NORMAL_MIN,
                  "normal value should wrap back to %d", SENSOR_NORMAL_MIN);
}

ZTEST(sensor_logic, test_range_fault_returns_out_of_range)
{
    int32_t normal = SENSOR_NORMAL_MIN;

    zassert_equal(sensor_logic_generate(FAULT_RANGE, 0, 0, &normal),
                  SENSOR_FAULT_RANGE_VALUE, "range fault must return %d",
                  SENSOR_FAULT_RANGE_VALUE);

    zassert_equal(normal, SENSOR_NORMAL_MIN,
                  "range fault must not advance the normal value");
}

ZTEST(sensor_logic, test_stuck_fault_holds_value)
{
    int32_t normal = 25;

    zassert_equal(sensor_logic_generate(FAULT_STUCK, 0, 0, &normal), 25, NULL);
    zassert_equal(sensor_logic_generate(FAULT_STUCK, 1, 1, &normal), 25, NULL);
    zassert_equal(normal, 25, "stuck fault must not advance the normal value");
}

ZTEST(sensor_logic, test_noisy_fault_varies_with_sequence)
{
    int32_t normal = 25;

    zassert_equal(sensor_logic_generate(FAULT_NOISY, 0, 0, &normal), 25, NULL);
    zassert_equal(sensor_logic_generate(FAULT_NOISY, 3, 0, &normal), 28, NULL);
    zassert_equal(normal, 25, "noisy fault must not advance the normal value");
}

ZTEST(sensor_logic, test_stall_does_not_advance_normal_value)
{
    int32_t normal = 25;

    zassert_equal(sensor_logic_generate(FAULT_STALL, 0, 0, &normal), 25, NULL);
    zassert_equal(normal, 25, "stall must not advance the normal value");
}

ZTEST(sensor_logic, test_should_produce_only_false_for_stall)
{
    zassert_true(sensor_logic_should_produce(FAULT_NONE), NULL);
    zassert_true(sensor_logic_should_produce(FAULT_RANGE), NULL);
    zassert_true(sensor_logic_should_produce(FAULT_STUCK), NULL);
    zassert_true(sensor_logic_should_produce(FAULT_NOISY), NULL);
    zassert_true(sensor_logic_should_produce(FAULT_DRIFT), NULL);
    zassert_false(sensor_logic_should_produce(FAULT_STALL), NULL);
}

ZTEST(sensor_logic, test_drift_ramps_linearly_with_fault_age)
{
    int32_t normal = 25;

    zassert_equal(sensor_logic_generate(FAULT_DRIFT, 0, 0, &normal), 25, NULL);
    zassert_equal(sensor_logic_generate(FAULT_DRIFT, 1, 1, &normal),
                  25 + SENSOR_DRIFT_STEP, NULL);
    zassert_equal(sensor_logic_generate(FAULT_DRIFT, 2, 5, &normal),
                  25 + 5 * SENSOR_DRIFT_STEP, NULL);
}

ZTEST(sensor_logic, test_drift_does_not_advance_normal_value)
{
    int32_t normal = 25;

    sensor_logic_generate(FAULT_DRIFT, 0, 3, &normal);
    sensor_logic_generate(FAULT_DRIFT, 1, 4, &normal);

    zassert_equal(normal, 25, "drift must hold the base value, as stuck does");
}

ZTEST(sensor_logic, test_drift_eventually_leaves_normal_range)
{
    int32_t normal = SENSOR_NORMAL_MIN;
    uint32_t age = 0;
    int32_t value = sensor_logic_generate(FAULT_DRIFT, 0, age, &normal);

    while (value <= SENSOR_NORMAL_MAX && age < 1000) {
        age++;
        value = sensor_logic_generate(FAULT_DRIFT, age, age, &normal);
    }

    zassert_true(value > SENSOR_NORMAL_MAX,
                 "drift should exceed the normal range, got %d", value);
    zassert_true(age <= (SENSOR_NORMAL_MAX - SENSOR_NORMAL_MIN) + 1,
                 "drift took too long to leave range: age %u", age);
}

ZTEST_SUITE(sensor_logic, NULL, NULL, NULL, NULL, NULL);
