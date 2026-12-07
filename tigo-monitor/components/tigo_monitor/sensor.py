import esphome.codegen as cg
import esphome.config_validation as cv
import esphome.final_validate as fv
from esphome.components import sensor

from . import CONF_TIGO_MONITOR_ID, HubSensor, PanelSensor, TigoMonitor
from .barcode import normalize_barcode, parse_barcode

CONF_BARCODE = "barcode"
CONF_LABEL = "label"


def reading(unit=None, decimals=0, device_class=None, icon=None, diagnostic=False):
    options = {"accuracy_decimals": decimals, "state_class": "measurement"}
    if unit is not None:
        options["unit_of_measurement"] = unit
    if device_class is not None:
        options["device_class"] = device_class
    if icon is not None:
        options["icon"] = icon
    if diagnostic:
        options["entity_category"] = "diagnostic"
    return sensor.sensor_schema(**options)


PANEL = {
    "power": reading("W", 1, "power"),
    "voltage_in": reading("V", 2, "voltage"),
    "voltage_out": reading("V", 1, "voltage"),
    "current_in": reading("A", 3, "current"),
    "temperature": reading("\u00B0C", 1, "temperature"),
    "rssi": reading("dBm", 1, "signal_strength"),
    "duty_cycle": reading("%", 1, icon="mdi:sine-wave"),
}

HUB = {
    "total_power": reading("W", 1, "power"),
    "optimisers_reporting": reading(icon="mdi:solar-panel"),
    "unmatched_count": reading(icon="mdi:solar-panel", diagnostic=True),
    "barcodes_known": reading(icon="mdi:barcode", diagnostic=True),
    "bytes_per_minute": reading("B/min", icon="mdi:swap-horizontal", diagnostic=True),
    "frames_per_minute": reading("frames/min", icon="mdi:counter", diagnostic=True),
    "power_reports_per_minute": reading("reports/min", icon="mdi:counter", diagnostic=True),
    "crc_errors_per_minute": reading("errors/min", icon="mdi:alert-circle-outline", diagnostic=True),
    "crc_error_rate": reading("%", 1, icon="mdi:percent", diagnostic=True),
}


def validate_barcode(value):
    try:
        return normalize_barcode(cv.string_strict(value))
    except ValueError as error:
        raise cv.Invalid(str(error)) from error


def validate_keys(config):
    if CONF_BARCODE in config:
        forbidden = HUB.keys() & config.keys()
        if forbidden:
            raise cv.Invalid(f"{sorted(forbidden)[0]} is only available without a barcode")
    else:
        forbidden = (PANEL.keys() | {CONF_LABEL}) & config.keys()
        if forbidden:
            raise cv.Invalid(f"{sorted(forbidden)[0]} requires a barcode")
    return config


CONFIG_SCHEMA = cv.All(
    cv.Schema(
        {
            cv.GenerateID(CONF_TIGO_MONITOR_ID): cv.use_id(TigoMonitor),
            cv.Optional(CONF_BARCODE): validate_barcode,
            cv.Optional(CONF_LABEL): cv.string_strict,
            **{cv.Optional(key): schema for key, schema in (PANEL | HUB).items()},
        }
    ),
    validate_keys,
)


def FINAL_VALIDATE_SCHEMA(config):
    if CONF_BARCODE in config:
        barcode = config[CONF_BARCODE]
        matches = sum(
            entry.get("platform") == "tigo_monitor" and entry.get(CONF_BARCODE) == barcode
            for entry in fv.full_config.get().get("sensor", [])
        )
        if matches > 1:
            raise cv.Invalid(f"Barcode {barcode} is configured more than once")
    return config


async def to_code(config):
    hub = await cg.get_variable(config[CONF_TIGO_MONITOR_ID])
    if CONF_BARCODE in config:
        barcode = config[CONF_BARCODE]
        address = ", ".join(f"0x{byte:02X}" for byte in parse_barcode(barcode))
        label = config.get(CONF_LABEL, barcode)
        # Keep the panel and its sensor setters together in the generated setup.
        sensors = []
        for key in PANEL:
            if key in config:
                sensors.append((getattr(PanelSensor, key.upper()), await sensor.new_sensor(config[key])))
        cg.add(hub.add_panel(cg.RawExpression(f"std::array<uint8_t, 8>{{{address}}}"), label))
        for kind, entity in sensors:
            cg.add(hub.set_panel_sensor(kind, entity))
    else:
        for key in HUB:
            if key in config:
                entity = await sensor.new_sensor(config[key])
                cg.add(hub.set_hub_sensor(getattr(HubSensor, key.upper()), entity))
