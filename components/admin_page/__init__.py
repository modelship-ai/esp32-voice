"""`admin_page:` — the device's own HTTPS page, where its owner changes the `realtime:` settings, and its setup: a
hotspot page for choosing the Wi-Fi, and the button that confirms it or erases everything."""

from esphome import automation
from esphome.components import binary_sensor, esp32
from esphome.components.logger import request_log_listener
from esphome.components.micro_wake_word import WakeWordModel
import esphome.codegen as cg
from esphome.components.realtime import RealtimeVoice
from esphome.components.wifi import request_wifi_scan_results, request_wifi_scan_results_listener
import esphome.config_validation as cv
from esphome.const import CONF_ID, CONF_MODEL, CONF_NAME
from esphome.core import CORE
import esphome.final_validate as fv

CONF_VOICE_ID = "voice_id"
CONF_LOG_KEEPER_ID = "log_keeper_id"
CONF_WIFI_LINK_ID = "wifi_link_id"
CONF_PANEL_ID = "panel_id"
CONF_BUTTON = "button"
CONF_ON_SHORT_PRESS = "on_short_press"
CONF_ON_RING = "on_ring"
CONF_TITLE = "title"
CONF_BUTTON_NAME = "button_name"
CONF_WAKE_WORDS = "wake_words"
CONF_CUTOFFS = "cutoffs"

DEPENDENCIES = ["binary_sensor", "logger", "realtime", "wifi"]

admin_ns = cg.esphome_ns.namespace("admin_page")
AdminPage = admin_ns.class_("AdminPage", cg.Component)
LogKeeper = admin_ns.class_("LogKeeper", cg.Component)
WifiLink = admin_ns.class_("WifiLink", cg.Component)
SetupPanel = admin_ns.class_("SetupPanel", cg.Component)

# an on-device wake word: its micro_wake_word model, what the page calls it, and the probability it must reach, out of
# 255, for slightly, moderately and very sensitive
WAKE_WORD_SCHEMA = cv.Schema(
    {
        cv.Required(CONF_MODEL): cv.use_id(WakeWordModel),
        cv.Required(CONF_NAME): cv.string_strict,
        cv.Required(CONF_CUTOFFS): cv.All([cv.int_range(min=1, max=255)], cv.Length(min=3, max=3)),
    }
)

CONFIG_SCHEMA = cv.Schema(
    {
        cv.GenerateID(): cv.declare_id(AdminPage),
        cv.GenerateID(CONF_VOICE_ID): cv.use_id(RealtimeVoice),
        cv.GenerateID(CONF_LOG_KEEPER_ID): cv.declare_id(LogKeeper),
        cv.GenerateID(CONF_WIFI_LINK_ID): cv.declare_id(WifiLink),
        cv.GenerateID(CONF_PANEL_ID): cv.declare_id(SetupPanel),
        # the board's: what its pages are headed, its button and what to call it, and its wake words
        cv.Required(CONF_TITLE): cv.string_strict,
        cv.Required(CONF_BUTTON): cv.use_id(binary_sensor.BinarySensor),
        cv.Optional(CONF_BUTTON_NAME, default="button"): cv.string_strict,
        cv.Optional(CONF_WAKE_WORDS): cv.All(cv.ensure_list(WAKE_WORD_SCHEMA), cv.Length(min=1)),
        cv.Optional(CONF_ON_SHORT_PRESS): automation.validate_automation(single=True),
        cv.Optional(CONF_ON_RING): automation.validate_automation(single=True),
    }
).extend(cv.COMPONENT_SCHEMA)

# what the HTTPS server needs of ESP-IDF
SDKCONFIG = {
    "CONFIG_ESP_HTTPS_SERVER_ENABLE": True,
    # ESPHome builds TLS for clients only
    "CONFIG_MBEDTLS_TLS_SERVER_AND_CLIENT": True,
    "CONFIG_MBEDTLS_TLS_CLIENT_ONLY": False,
    # the page's browsers beside the voice connection and ESPHome's own sockets
    "CONFIG_LWIP_MAX_SOCKETS": 20,
    # phone browsers send long headers
    "CONFIG_HTTPD_MAX_REQ_HDR_LEN": 2048,
}


def _needs_hotspot(config):
    if "ap" not in fv.full_config.get()["wifi"]:
        raise cv.Invalid("admin_page sets the device up from its hotspot: give wifi: an ap:")
    return config


FINAL_VALIDATE_SCHEMA = _needs_hotspot


def _hotspot_address():
    ap = CORE.config["wifi"]["ap"]
    # ESPHome's address for a hotspot that names none
    return [int(part) for part in str(ap.get("manual_ip", {}).get("static_ip", "192.168.4.1")).split(".")]


async def to_code(config):
    for name in ("esp_https_server", "esp_http_server", "esp-tls", "nvs_flash"):
        esp32.include_builtin_idf_component(name)
    for name, value in SDKCONFIG.items():
        esp32.add_idf_sdkconfig_option(name, value)
    request_wifi_scan_results()
    request_wifi_scan_results_listener()

    wifi = cg.new_Pvariable(config[CONF_WIFI_LINK_ID])
    await cg.register_component(wifi, {})
    panel = cg.new_Pvariable(config[CONF_PANEL_ID])
    await cg.register_component(panel, {})
    cg.add(panel.set_wifi_link(wifi))
    cg.add(panel.set_button(await cg.get_variable(config[CONF_BUTTON])))
    if CONF_ON_SHORT_PRESS in config:
        await automation.build_automation(panel.get_short_press_trigger(), [], config[CONF_ON_SHORT_PRESS])
    if CONF_ON_RING in config:
        arguments = [(cg.std_string, "x"), (cg.int_, "percent")]
        await automation.build_automation(panel.get_ring_trigger(), arguments, config[CONF_ON_RING])

    request_log_listener()
    logs = cg.new_Pvariable(config[CONF_LOG_KEEPER_ID])
    await cg.register_component(logs, {})

    var = cg.new_Pvariable(config[CONF_ID])
    await cg.register_component(var, config)
    cg.add(var.set_voice(await cg.get_variable(config[CONF_VOICE_ID])))
    cg.add(var.set_log_keeper(logs))
    cg.add(var.set_wifi_link(wifi))
    cg.add(var.set_title(config[CONF_TITLE]))
    cg.add(var.set_button_name(config[CONF_BUTTON_NAME]))
    cg.add(var.set_hotspot_address(*_hotspot_address()))
    for word in config.get(CONF_WAKE_WORDS, []):
        model = await cg.get_variable(word[CONF_MODEL])
        cg.add(var.wake_models().add(str(word[CONF_MODEL]), word[CONF_NAME], model, *word[CONF_CUTOFFS]))
