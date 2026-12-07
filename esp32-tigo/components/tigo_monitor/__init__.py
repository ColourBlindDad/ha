import zlib

import esphome.codegen as cg
import esphome.config_validation as cv
from esphome.components import uart
from esphome.const import CONF_ID

CODEOWNERS = ["@ColourBlindDad"]
DEPENDENCIES = ["uart"]
AUTO_LOAD = ["sensor", "text_sensor"]

CONF_TIGO_MONITOR_ID = "tigo_monitor_id"
CONF_STALE_TIMEOUT = "stale_timeout"

tigo_ns = cg.esphome_ns.namespace("tigo_monitor")
TigoMonitor = tigo_ns.class_("TigoMonitor", cg.PollingComponent, uart.UARTDevice)
PanelSensor = tigo_ns.enum("PanelSensor", is_class=True)
HubSensor = tigo_ns.enum("HubSensor", is_class=True)
HubText = tigo_ns.enum("HubText", is_class=True)

CONFIG_SCHEMA = (
    cv.Schema(
        {
            cv.GenerateID(): cv.declare_id(TigoMonitor),
            cv.Optional(CONF_STALE_TIMEOUT, default="120s"): cv.positive_time_period_milliseconds,
        }
    )
    .extend(uart.UART_DEVICE_SCHEMA)
    .extend(cv.polling_component_schema("60s"))
)

FINAL_VALIDATE_SCHEMA = uart.final_validate_device_schema(
    "tigo_monitor", baud_rate=38400, require_rx=True
)


async def to_code(config):
    hub = cg.new_Pvariable(config[CONF_ID])
    await cg.register_component(hub, config)
    await uart.register_uart_device(hub, config)
    cg.add(hub.set_stale_timeout(config[CONF_STALE_TIMEOUT].total_milliseconds))
    cg.add(hub.set_preference_key(zlib.crc32(str(config[CONF_ID]).encode("utf-8"))))
