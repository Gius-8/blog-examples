#include <stdlib.h>
#include <zephyr/kernel.h>
#include <zephyr/device.h>
#include <zephyr/drivers/gpio.h>
#include <zephyr/drivers/sensor.h>
#include <zephyr/logging/log.h>
#include <zephyr/bluetooth/bluetooth.h>
#include <zephyr/bluetooth/conn.h>
#include <zephyr/bluetooth/hci.h>
#include <zephyr/bluetooth/uuid.h>

#include <app_version.h>

#include "service.h"

LOG_MODULE_REGISTER(ble_sensor, CONFIG_BLE_SENSOR_LOG_LEVEL);

#if !DT_NODE_EXISTS(DT_ALIAS(status_led))
#error "Missing status-led alias: add an overlay in boards/ for this board"
#endif

static const struct gpio_dt_spec led = GPIO_DT_SPEC_GET(DT_ALIAS(status_led), gpios);
static const struct gpio_dt_spec button = GPIO_DT_SPEC_GET(DT_ALIAS(sw0), gpios);
static const struct device *const temp_dev = DEVICE_DT_GET(DT_NODELABEL(temp));
static struct gpio_callback button_cb;

/* Advertising data: flags, name and UUID of the Environmental Sensing service. */
static const struct bt_data ad[] = {
	BT_DATA_BYTES(BT_DATA_FLAGS, (BT_LE_AD_GENERAL | BT_LE_AD_NO_BREDR)),
	BT_DATA(BT_DATA_NAME_COMPLETE, CONFIG_BT_DEVICE_NAME, sizeof(CONFIG_BT_DEVICE_NAME) - 1),
	BT_DATA_BYTES(BT_DATA_UUID16_ALL, BT_UUID_16_ENCODE(BT_UUID_ESS_VAL)),
};

static void measure(struct k_work *work);
static K_WORK_DELAYABLE_DEFINE(measure_work, measure);
static void start_advertising(struct k_work *work);
static K_WORK_DEFINE(adv_work, start_advertising);

/* Read the chip temperature, publish it and schedule the next measurement. */
static void measure(struct k_work *work)
{
	struct sensor_value val;

	if (sensor_sample_fetch(temp_dev) == 0 &&
	    sensor_channel_get(temp_dev, SENSOR_CHAN_DIE_TEMP, &val) == 0) {
		int16_t centi = (int16_t)sensor_value_to_centi(&val);

		service_update_temperature(centi);
		LOG_INF("temperature %s%d.%02d °C", centi < 0 ? "-" : "",
			abs(centi) / 100, abs(centi) % 100);
	} else {
		LOG_WRN("sensor read failed");
	}
	k_work_reschedule(&measure_work, K_SECONDS(service_period_s()));
}

static void period_changed(uint16_t period_s)
{
	LOG_INF("new period: %u s", period_s);
	k_work_reschedule(&measure_work, K_NO_WAIT);
}

/* Button interrupt: measure now, without waiting for the period. */
static void button_pressed(const struct device *dev, struct gpio_callback *cb,
			   uint32_t pins)
{
	k_work_reschedule(&measure_work, K_NO_WAIT);
}

static void start_advertising(struct k_work *work)
{
	int err = bt_le_adv_start(BT_LE_ADV_CONN_FAST_2, ad, ARRAY_SIZE(ad), NULL, 0);

	if (err) {
		LOG_ERR("advertising failed to start (%d)", err);
		return;
	}
	LOG_INF("advertising as \"%s\"", CONFIG_BT_DEVICE_NAME);
}

static void connected(struct bt_conn *conn, uint8_t err)
{
	if (err) {
		LOG_WRN("connection failed: 0x%02x %s", err, bt_hci_err_to_str(err));
		return;
	}
	struct bt_conn_info info;

	bt_conn_get_info(conn, &info);
	LOG_INF("connected, interval %u.%02u ms", info.le.interval_us / 1000,
		(info.le.interval_us % 1000) / 10);
	gpio_pin_set_dt(&led, 1);
}

static void disconnected(struct bt_conn *conn, uint8_t reason)
{
	LOG_INF("disconnected: 0x%02x %s", reason, bt_hci_err_to_str(reason));
	gpio_pin_set_dt(&led, 0);
}

/* The connection object has been released: advertising can start again. */
static void recycled(void)
{
	k_work_submit(&adv_work);
}

static void le_param_updated(struct bt_conn *conn, uint16_t interval,
			     uint16_t latency, uint16_t timeout)
{
	uint32_t us = interval * 1250U;

	LOG_INF("parameters: interval %u.%02u ms, latency %u, timeout %u ms",
		us / 1000, (us % 1000) / 10, latency, timeout * 10U);
}

BT_CONN_CB_DEFINE(conn_callbacks) = {
	.connected = connected,
	.disconnected = disconnected,
	.recycled = recycled,
	.le_param_updated = le_param_updated,
};

int main(void)
{
	int err;

	if (!gpio_is_ready_dt(&led) || !gpio_is_ready_dt(&button) ||
	    !device_is_ready(temp_dev)) {
		LOG_ERR("devices not ready");
		return 0;
	}
	gpio_pin_configure_dt(&led, GPIO_OUTPUT_INACTIVE);
	gpio_pin_configure_dt(&button, GPIO_INPUT);
	gpio_pin_interrupt_configure_dt(&button, GPIO_INT_EDGE_TO_ACTIVE);
	gpio_init_callback(&button_cb, button_pressed, BIT(button.pin));
	gpio_add_callback_dt(&button, &button_cb);

	err = bt_enable(NULL);
	if (err) {
		LOG_ERR("Bluetooth init failed (%d)", err);
		return 0;
	}

	LOG_INF("firmware %s", APP_VERSION_STRING);

	service_set_period_cb(period_changed);
	k_work_submit(&adv_work);
	k_work_reschedule(&measure_work, K_NO_WAIT);
	return 0;
}
