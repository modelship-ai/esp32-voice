"""`admin_page:` — the device's own HTTPS page, where its owner changes the `realtime:` settings, and its setup: a
hotspot page for choosing the Wi-Fi, and the button that confirms it or erases everything."""

from esphome import automation
from esphome.components import binary_sensor, esp32
from esphome.components.logger import request_log_listener
import esphome.codegen as cg
from esphome.components.realtime import RealtimeVoice
from esphome.components.wifi import request_wifi_scan_results
import esphome.config_validation as cv
from esphome.const import CONF_ID

CONF_VOICE_ID = "voice_id"
CONF_LOG_KEEPER_ID = "log_keeper_id"
CONF_WIFI_LINK_ID = "wifi_link_id"
CONF_PANEL_ID = "panel_id"
CONF_BUTTON = "button"
CONF_ON_SHORT_PRESS = "on_short_press"
CONF_ON_RING = "on_ring"
CONF_ON_WAKE_SETTINGS = "on_wake_settings"

DEPENDENCIES = ["binary_sensor", "logger", "realtime", "wifi"]

admin_ns = cg.esphome_ns.namespace("admin_page")
AdminPage = admin_ns.class_("AdminPage", cg.Component)
LogKeeper = admin_ns.class_("LogKeeper", cg.Component)
WifiLink = admin_ns.class_("WifiLink", cg.Component)
SetupPanel = admin_ns.class_("SetupPanel", cg.Component)

CONFIG_SCHEMA = cv.Schema(
    {
        cv.GenerateID(): cv.declare_id(AdminPage),
        cv.GenerateID(CONF_VOICE_ID): cv.use_id(RealtimeVoice),
        cv.GenerateID(CONF_LOG_KEEPER_ID): cv.declare_id(LogKeeper),
        cv.GenerateID(CONF_WIFI_LINK_ID): cv.declare_id(WifiLink),
        cv.GenerateID(CONF_PANEL_ID): cv.declare_id(SetupPanel),
        cv.Required(CONF_BUTTON): cv.use_id(binary_sensor.BinarySensor),
        cv.Optional(CONF_ON_SHORT_PRESS): automation.validate_automation(single=True),
        cv.Optional(CONF_ON_RING): automation.validate_automation(single=True),
        cv.Optional(CONF_ON_WAKE_SETTINGS): automation.validate_automation(single=True),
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


async def to_code(config):
    for name in ("esp_https_server", "esp_http_server", "esp-tls", "nvs_flash"):
        esp32.include_builtin_idf_component(name)
    for name, value in SDKCONFIG.items():
        esp32.add_idf_sdkconfig_option(name, value)
    request_wifi_scan_results()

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
    if CONF_ON_WAKE_SETTINGS in config:
        arguments = [(cg.std_string, "word"), (cg.std_string, "sensitivity")]
        await automation.build_automation(var.get_wake_trigger(), arguments, config[CONF_ON_WAKE_SETTINGS])
