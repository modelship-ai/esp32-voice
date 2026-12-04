"""`admin_page:` — the device's own HTTPS page, where its owner changes the `realtime:` settings."""

from esphome.components import esp32
import esphome.codegen as cg
from esphome.components.realtime import RealtimeVoice
import esphome.config_validation as cv
from esphome.const import CONF_ID

CONF_VOICE_ID = "voice_id"

DEPENDENCIES = ["network", "realtime"]

admin_ns = cg.esphome_ns.namespace("admin_page")
AdminPage = admin_ns.class_("AdminPage", cg.Component)

CONFIG_SCHEMA = cv.Schema(
    {
        cv.GenerateID(): cv.declare_id(AdminPage),
        cv.GenerateID(CONF_VOICE_ID): cv.use_id(RealtimeVoice),
    }
).extend(cv.COMPONENT_SCHEMA)

# what the HTTPS server needs of ESP-IDF
SDKCONFIG = {
    "CONFIG_ESP_HTTPS_SERVER_ENABLE": True,
    # ESPHome builds TLS for clients only
    "CONFIG_MBEDTLS_TLS_SERVER_AND_CLIENT": True,
    "CONFIG_MBEDTLS_TLS_CLIENT_ONLY": False,
    # the page's browsers beside the voice connection and ESPHome's own sockets
    "CONFIG_LWIP_MAX_SOCKETS": 16,
    # phone browsers send long headers
    "CONFIG_HTTPD_MAX_REQ_HDR_LEN": 2048,
}


async def to_code(config):
    for name in ("esp_https_server", "esp_http_server", "esp-tls", "nvs_flash"):
        esp32.include_builtin_idf_component(name)
    for name, value in SDKCONFIG.items():
        esp32.add_idf_sdkconfig_option(name, value)

    var = cg.new_Pvariable(config[CONF_ID])
    await cg.register_component(var, config)
    cg.add(var.set_voice(await cg.get_variable(config[CONF_VOICE_ID])))
