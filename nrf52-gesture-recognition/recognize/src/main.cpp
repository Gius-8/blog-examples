/*
 * Gesture recognition with the IIS2DH and TensorFlow Lite Micro.
 * BUTTON1 starts a 2 s window at 100 Hz; the int8 model classifies the
 * gesture and turns on the matching LED.
 */
#include <zephyr/kernel.h>
#include <zephyr/device.h>
#include <zephyr/drivers/gpio.h>
#include <zephyr/drivers/sensor.h>
#include <zephyr/sys/printk.h>
#include <zephyr/timing/timing.h>

#include <tensorflow/lite/micro/micro_interpreter.h>
#include <tensorflow/lite/micro/micro_mutable_op_resolver.h>
#include <tensorflow/lite/schema/schema_generated.h>

#include <math.h>

#include "gesture_features.h"
#include "model_data.h"
#include "normalization.h"

#define SAMPLE_RATE_HZ	100
#define SAMPLES		200
#define FULL_SCALE_G	4
#define NUM_CLASSES	4

/* Same order as CLASSES in training/features.py */
static const char *const classes[NUM_CLASSES] = { "still", "shake", "circle", "up_down" };

static const struct device *const sensor = DEVICE_DT_GET(DT_NODELABEL(accelerometer));
static const struct gpio_dt_spec button = GPIO_DT_SPEC_GET(DT_ALIAS(sw0), gpios);
static const struct gpio_dt_spec leds[NUM_CLASSES] = {
	GPIO_DT_SPEC_GET(DT_ALIAS(led0), gpios),
	GPIO_DT_SPEC_GET(DT_ALIAS(led1), gpios),
	GPIO_DT_SPEC_GET(DT_ALIAS(led2), gpios),
	GPIO_DT_SPEC_GET(DT_ALIAS(led3), gpios),
};

static struct gpio_callback button_cb;
static K_SEM_DEFINE(start, 0, 1);
static K_TIMER_DEFINE(sampling, NULL, NULL);

static float samples[SAMPLES][3];

constexpr int arena_size = 2048;
alignas(16) static uint8_t arena[arena_size];

static void button_pressed(const struct device *dev, struct gpio_callback *cb,
			   uint32_t pins)
{
	k_sem_give(&start);
}

/* Turn on only the LED at index; -1 turns them all off. */
static void show(int index)
{
	for (int i = 0; i < NUM_CLASSES; i++) {
		gpio_pin_set_dt(&leds[i], i == index);
	}
}

static int configure_sensor(void)
{
	struct sensor_value fs, odr = { .val1 = SAMPLE_RATE_HZ };

	sensor_g_to_ms2(FULL_SCALE_G, &fs);
	if (sensor_attr_set(sensor, SENSOR_CHAN_ACCEL_XYZ,
			    SENSOR_ATTR_FULL_SCALE, &fs) < 0 ||
	    sensor_attr_set(sensor, SENSOR_CHAN_ACCEL_XYZ,
			    SENSOR_ATTR_SAMPLING_FREQUENCY, &odr) < 0) {
		return -EIO;
	}
	return 0;
}

static int capture_window(void)
{
	struct sensor_value acc[3];

	/* Two blinks of LED1: get ready for the gesture. */
	for (int i = 0; i < 2; i++) {
		show(0);
		k_msleep(150);
		show(-1);
		k_msleep(150);
	}

	show(0);
	k_timer_start(&sampling, K_NO_WAIT, K_MSEC(1000 / SAMPLE_RATE_HZ));
	for (int n = 0; n < SAMPLES; n++) {
		k_timer_status_sync(&sampling);
		if (sensor_sample_fetch(sensor) < 0 ||
		    sensor_channel_get(sensor, SENSOR_CHAN_ACCEL_XYZ, acc) < 0) {
			k_timer_stop(&sampling);
			return -EIO;
		}
		for (int k = 0; k < 3; k++) {
			samples[n][k] = sensor_value_to_float(&acc[k]);
		}
	}
	k_timer_stop(&sampling);
	show(-1);
	return 0;
}

int main(void)
{
	for (int i = 0; i < NUM_CLASSES; i++) {
		gpio_pin_configure_dt(&leds[i], GPIO_OUTPUT_INACTIVE);
	}
	gpio_pin_configure_dt(&button, GPIO_INPUT);
	gpio_pin_interrupt_configure_dt(&button, GPIO_INT_EDGE_TO_ACTIVE);
	gpio_init_callback(&button_cb, button_pressed, BIT(button.pin));
	gpio_add_callback(button.port, &button_cb);

	if (!device_is_ready(sensor) || configure_sensor() < 0) {
		printk("IIS2DH not ready: check the wiring\n");
		return 0;
	}

	const tflite::Model *model = tflite::GetModel(gesture_model);

	if (model->version() != TFLITE_SCHEMA_VERSION) {
		printk("unsupported model schema version\n");
		return 0;
	}

	/* Only the operators used by the model: smaller firmware */
	static tflite::MicroMutableOpResolver<2> resolver;
	resolver.AddFullyConnected();
	resolver.AddSoftmax();

	static tflite::MicroInterpreter interpreter(model, resolver, arena, arena_size);
	if (interpreter.AllocateTensors() != kTfLiteOk) {
		printk("tensor arena too small\n");
		return 0;
	}

	TfLiteTensor *input = interpreter.input(0);
	TfLiteTensor *output = interpreter.output(0);

	printk("model: %u bytes, arena used: %u of %d bytes\n",
	       gesture_model_len, (unsigned int)interpreter.arena_used_bytes(),
	       arena_size);
	printk("BUTTON1 starts the recognition (2 s)\n");

	timing_init();
	timing_start();

	while (1) {
		k_sem_take(&start, K_FOREVER);

		if (capture_window() < 0) {
			printk("IIS2DH read failed\n");
			show(-1);
			k_sem_reset(&start);
			continue;
		}

		timing_t t0 = timing_counter_get();
		float f[NUM_FEATURES];

		compute_features(samples, SAMPLES, f);

		/* Standardize, then quantize to the int8 input of the model */
		for (int i = 0; i < NUM_FEATURES; i++) {
			float z = (f[i] - feature_mean[i]) / feature_std[i];
			int32_t q = lroundf(z / input->params.scale) +
				    input->params.zero_point;

			input->data.int8[i] = (int8_t)CLAMP(q, -128, 127);
		}

		timing_t t1 = timing_counter_get();

		if (interpreter.Invoke() != kTfLiteOk) {
			printk("inference failed\n");
			continue;
		}

		timing_t t2 = timing_counter_get();
		int best = 0;
		int percent[NUM_CLASSES];

		for (int i = 0; i < NUM_CLASSES; i++) {
			float p = (output->data.int8[i] - output->params.zero_point) *
				  output->params.scale;

			percent[i] = (int)lroundf(p * 100.0f);
			if (output->data.int8[i] > output->data.int8[best]) {
				best = i;
			}
		}

		show(best);
		printk("gesture: %s (%d%%)  [still %d, shake %d, circle %d, up_down %d]\n",
		       classes[best], percent[best], percent[0], percent[1],
		       percent[2], percent[3]);
		printk("  features %llu us, inference %llu us\n",
		       timing_cycles_to_ns(timing_cycles_get(&t0, &t1)) / 1000,
		       timing_cycles_to_ns(timing_cycles_get(&t1, &t2)) / 1000);

		k_sem_reset(&start);
	}
	return 0;
}
