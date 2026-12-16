/*
 * Data capture for gesture recognition: IIS2DH at 100 Hz, ±4 g.
 * BUTTON1 starts a 2 s window; each CSV line holds
 * window, sample, ax, ay, az in m/s².
 */
#include <zephyr/kernel.h>
#include <zephyr/device.h>
#include <zephyr/drivers/gpio.h>
#include <zephyr/drivers/i2c.h>
#include <zephyr/drivers/sensor.h>
#include <zephyr/sys/printk.h>
#include <stdlib.h>

#define SAMPLE_RATE_HZ	100
#define SAMPLES		200	/* 2 s at 100 Hz */
#define FULL_SCALE_G	4

static const struct device *const sensor = DEVICE_DT_GET(DT_NODELABEL(accelerometer));
static const struct gpio_dt_spec led = GPIO_DT_SPEC_GET(DT_ALIAS(led0), gpios);
static const struct gpio_dt_spec button = GPIO_DT_SPEC_GET(DT_ALIAS(sw0), gpios);

static struct gpio_callback button_cb;
static K_SEM_DEFINE(start, 0, 1);
static K_TIMER_DEFINE(sampling, NULL, NULL);

static void button_pressed(const struct device *dev, struct gpio_callback *cb,
			   uint32_t pins)
{
	k_sem_give(&start);
}

/* Print a value in m/s² with two decimals, without floating-point printf. */
static void print_value(const struct sensor_value *v)
{
	int32_t hundredths = v->val1 * 100 + v->val2 / 10000;

	printk(",%s%d.%02d", hundredths < 0 ? "-" : "", abs(hundredths) / 100,
	       abs(hundredths) % 100);
}

/* If the sensor does not answer, list the devices found on the bus. */
static void scan_i2c(void)
{
	const struct device *bus = DEVICE_DT_GET(DT_NODELABEL(arduino_i2c));
	uint8_t data;
	int found = 0;

	printk("# I2C scan (SDA P0.26, SCL P0.27):\n");
	for (uint16_t addr = 0x08; addr < 0x78; addr++) {
		if (i2c_read(bus, &data, 1, addr) == 0) {
			printk("#   device at 0x%02x\n", addr);
			found++;
		}
	}
	if (found == 0) {
		printk("#   no devices: check VDD, VDDIO, GND, SDA and SCL\n");
	} else {
		printk("# the IIS2DH must be at 0x18: SDO to GND and CS to VDD\n");
	}
}

static int configure_sensor(void)
{
	struct sensor_value fs, odr = { .val1 = SAMPLE_RATE_HZ };

	sensor_g_to_ms2(FULL_SCALE_G, &fs);

	/* The driver keeps the sensor powered down until the ODR is set. */
	if (sensor_attr_set(sensor, SENSOR_CHAN_ACCEL_XYZ,
			    SENSOR_ATTR_FULL_SCALE, &fs) < 0 ||
	    sensor_attr_set(sensor, SENSOR_CHAN_ACCEL_XYZ,
			    SENSOR_ATTR_SAMPLING_FREQUENCY, &odr) < 0) {
		return -EIO;
	}
	return 0;
}

static void capture_window(int window)
{
	struct sensor_value acc[3];

	/* Two blinks: get ready for the gesture. */
	for (int i = 0; i < 2; i++) {
		gpio_pin_set_dt(&led, 1);
		k_msleep(150);
		gpio_pin_set_dt(&led, 0);
		k_msleep(150);
	}

	printk("# window %d\n", window);
	gpio_pin_set_dt(&led, 1);
	k_timer_start(&sampling, K_NO_WAIT, K_MSEC(1000 / SAMPLE_RATE_HZ));

	for (int n = 0; n < SAMPLES; n++) {
		k_timer_status_sync(&sampling);
		if (sensor_sample_fetch(sensor) < 0 ||
		    sensor_channel_get(sensor, SENSOR_CHAN_ACCEL_XYZ, acc) < 0) {
			printk("# read failed at sample %d\n", n);
			continue;
		}
		printk("%d,%d", window, n);
		print_value(&acc[0]);
		print_value(&acc[1]);
		print_value(&acc[2]);
		printk("\n");
	}

	k_timer_stop(&sampling);
	gpio_pin_set_dt(&led, 0);
	printk("# end of window %d\n", window);
}

int main(void)
{
	int window = 0;

	if (!gpio_is_ready_dt(&led) || !gpio_is_ready_dt(&button)) {
		printk("# LED or button not ready\n");
		return 0;
	}
	gpio_pin_configure_dt(&led, GPIO_OUTPUT_INACTIVE);
	gpio_pin_configure_dt(&button, GPIO_INPUT);
	gpio_pin_interrupt_configure_dt(&button, GPIO_INT_EDGE_TO_ACTIVE);
	gpio_init_callback(&button_cb, button_pressed, BIT(button.pin));
	gpio_add_callback(button.port, &button_cb);

	if (!device_is_ready(sensor)) {
		printk("# IIS2DH not found\n");
		scan_i2c();
		return 0;
	}
	if (configure_sensor() < 0) {
		printk("# IIS2DH configuration failed\n");
		return 0;
	}

	printk("# IIS2DH ready: %d Hz, +-%d g, %d samples per window\n",
	       SAMPLE_RATE_HZ, FULL_SCALE_G, SAMPLES);
	printk("# BUTTON1 starts a window; columns: window,sample,ax,ay,az (m/s2)\n");

	while (1) {
		k_sem_take(&start, K_FOREVER);
		capture_window(++window);
		/* Ignore presses that arrived during the capture. */
		k_sem_reset(&start);
	}
	return 0;
}
