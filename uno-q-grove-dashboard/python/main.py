# Grove dashboard: Linux stores the samples sent by the sketch and serves a live web page.
import math
import time

from arduino.app_bricks.dbstorage_tsstore import TimeSeriesStore
from arduino.app_bricks.web_ui import WebUI
from arduino.app_utils import App, Bridge

MEASURES = ("temperature", "humidity", "pressure", "light", "sound")

db = TimeSeriesStore()
ui = WebUI()


def on_samples(temperature, humidity, pressure, light, sound) -> None:
    """Called by the sketch with Bridge.notify every two seconds."""
    ts = int(time.time() * 1000)
    readings = zip(MEASURES, (temperature, humidity, pressure, light, sound))
    # NaN means the sensor is missing or the read failed: skip it.
    values = {name: float(value) for name, value in readings if not math.isnan(float(value))}
    for name, value in values.items():
        db.write_sample(name, value, ts)
    ui.send_message("samples", {"ts": ts, **values})


def history(measure: str, minutes: int):
    """Last N minutes of one measure, averaged over 10 s windows."""
    if measure not in MEASURES:
        return []
    rows = db.read_samples(measure, start_from=f"-{int(minutes)}m", aggr_window="10s", aggr_func="mean")
    return [{"ts": ts, "value": value} for _, ts, value in rows]


def on_led(sid, data) -> dict:
    """The page asks for the LED: Linux calls the sketch and waits for it."""
    on = bool(data.get("on"))
    start = time.perf_counter()
    Bridge.call("set_led", on)
    call_ms = (time.perf_counter() - start) * 1000
    return {"on": on, "call_ms": round(call_ms, 1)}


Bridge.provide("samples", on_samples)
ui.expose_api("GET", "/history/{measure}/{minutes}", history)
ui.on_message("led", on_led)

App.run()
