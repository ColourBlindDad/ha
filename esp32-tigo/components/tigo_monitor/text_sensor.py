import esphome.codegen as cg
import esphome.config_validation as cv
from esphome.components import text_sensor

from . import CONF_TIGO_MONITOR_ID, HubText, TigoMonitor

TEXTS = ("status", "panels_not_heard", "unmatched_optimisers", "barcodes_heard")

CONFIG_SCHEMA = cv.Schema(
    {
        cv.GenerateID(CONF_TIGO_MONITOR_ID): cv.use_id(TigoMonitor),
        cv.Optional("status"): text_sensor.text_sensor_schema(icon="mdi:information-outline"),
        **{
            cv.Optional(key): text_sensor.text_sensor_schema(
                icon="mdi:barcode", entity_category="diagnostic"
            )
            for key in TEXTS
            if key != "status"
        },
    }
)


async def to_code(config):
    hub = await cg.get_variable(config[CONF_TIGO_MONITOR_ID])
    for key in TEXTS:
        if key in config:
            entity = await text_sensor.new_text_sensor(config[key])
            cg.add(hub.set_hub_text(getattr(HubText, key.upper()), entity))
