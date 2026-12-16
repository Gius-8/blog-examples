#include <zephyr/bluetooth/gatt.h>
#include <zephyr/bluetooth/uuid.h>
#include <zephyr/sys/atomic.h>
#include <zephyr/sys/byteorder.h>

#include "service.h"

/* Standard Environmental Sensing service (0x181A), Temperature characteristic (0x2A6E):
 * signed 16-bit integer, in hundredths of a degree, little endian.
 */
static int16_t temperature;

static ssize_t read_temperature(struct bt_conn *conn, const struct bt_gatt_attr *attr,
				void *buf, uint16_t len, uint16_t offset)
{
	int16_t value = sys_cpu_to_le16(temperature);

	return bt_gatt_attr_read(conn, attr, buf, len, offset, &value, sizeof(value));
}

BT_GATT_SERVICE_DEFINE(ess_svc,
	BT_GATT_PRIMARY_SERVICE(BT_UUID_ESS),
	BT_GATT_CHARACTERISTIC(BT_UUID_TEMPERATURE,
			       BT_GATT_CHRC_READ | BT_GATT_CHRC_NOTIFY,
			       BT_GATT_PERM_READ, read_temperature, NULL, NULL),
	BT_GATT_CCC(NULL, BT_GATT_PERM_READ | BT_GATT_PERM_WRITE),
);

void service_update_temperature(int16_t centi)
{
	int16_t value = sys_cpu_to_le16(centi);

	temperature = centi;
	/* conn = NULL: notify every connection that enabled notifications.
	 * attrs[0] is the service, attrs[1] the declaration, attrs[2] the value.
	 */
	(void)bt_gatt_notify(NULL, &ess_svc.attrs[2], &value, sizeof(value));
}

/* Custom service with 128-bit UUIDs: measurement period in seconds (uint16). */
#define UUID_SENSOR_SVC_VAL BT_UUID_128_ENCODE(0x5e7a0001, 0x6c2b, 0x4f3e, 0x9a51, 0x2d8c4b7e1f60)
#define UUID_PERIOD_VAL     BT_UUID_128_ENCODE(0x5e7a0002, 0x6c2b, 0x4f3e, 0x9a51, 0x2d8c4b7e1f60)

static atomic_t period_s = ATOMIC_INIT(CONFIG_BLE_SENSOR_PERIOD_S);
static void (*period_changed)(uint16_t period_s);

static ssize_t read_period(struct bt_conn *conn, const struct bt_gatt_attr *attr,
			   void *buf, uint16_t len, uint16_t offset)
{
	uint16_t value = sys_cpu_to_le16((uint16_t)atomic_get(&period_s));

	return bt_gatt_attr_read(conn, attr, buf, len, offset, &value, sizeof(value));
}

static ssize_t write_period(struct bt_conn *conn, const struct bt_gatt_attr *attr,
			    const void *buf, uint16_t len, uint16_t offset, uint8_t flags)
{
	if (offset != 0) {
		return BT_GATT_ERR(BT_ATT_ERR_INVALID_OFFSET);
	}
	if (len != sizeof(uint16_t)) {
		return BT_GATT_ERR(BT_ATT_ERR_INVALID_ATTRIBUTE_LEN);
	}

	uint16_t value = sys_get_le16(buf);

	if (value < 1 || value > 3600) {
		return BT_GATT_ERR(BT_ATT_ERR_VALUE_NOT_ALLOWED);
	}

	atomic_set(&period_s, value);
	if (period_changed != NULL) {
		period_changed(value);
	}
	return len;
}

BT_GATT_SERVICE_DEFINE(sensor_svc,
	BT_GATT_PRIMARY_SERVICE(BT_UUID_DECLARE_128(UUID_SENSOR_SVC_VAL)),
	BT_GATT_CHARACTERISTIC(BT_UUID_DECLARE_128(UUID_PERIOD_VAL),
			       BT_GATT_CHRC_READ | BT_GATT_CHRC_WRITE,
			       BT_GATT_PERM_READ | BT_GATT_PERM_WRITE,
			       read_period, write_period, NULL),
	BT_GATT_CUD("Measurement period (s)", BT_GATT_PERM_READ),
);

uint16_t service_period_s(void)
{
	return (uint16_t)atomic_get(&period_s);
}

void service_set_period_cb(void (*cb)(uint16_t period_s))
{
	period_changed = cb;
}
