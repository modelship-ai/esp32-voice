"""`realtime:` — one turn at a time with an OpenAI Realtime compatible server: microphone up, reply on the speaker."""

from esphome import automation
import esphome.codegen as cg
from esphome.components import esp32, microphone, speaker
import esphome.config_validation as cv
from esphome.const import CONF_ID, CONF_MICROPHONE, CONF_ON_STATE, CONF_SPEAKER, CONF_URL

DEPENDENCIES = ["network", "microphone", "speaker"]

realtime_ns = cg.esphome_ns.namespace("realtime_voice")
RealtimeVoice = realtime_ns.class_("RealtimeVoice", cg.Component)

CONFIG_SCHEMA = cv.Schema(
    {
        cv.GenerateID(): cv.declare_id(RealtimeVoice),
        cv.Required(CONF_URL): cv.string,
        cv.Required(CONF_MICROPHONE): microphone.microphone_source_schema(
            min_bits_per_sample=16, max_bits_per_sample=16
        ),
        cv.Required(CONF_SPEAKER): cv.use_id(speaker.Speaker),  # takes 24 kHz mono PCM16
        cv.Optional(CONF_ON_STATE): automation.validate_automation(single=True),
    }
).extend(cv.COMPONENT_SCHEMA)


async def to_code(config):
    esp32.add_idf_component(name="espressif/esp_websocket_client", ref="1.7.0")
    # ESPHome leaves these ESP-IDF parts out unless a component asks; the WebSocket client needs them
    esp32.include_builtin_idf_component("tcp_transport")
    esp32.include_builtin_idf_component("esp-tls")

    var = cg.new_Pvariable(config[CONF_ID])
    await cg.register_component(var, config)
    cg.add(var.set_url(config[CONF_URL]))
    cg.add(var.set_microphone_source(await microphone.microphone_source_to_code(config[CONF_MICROPHONE])))
    cg.add(var.set_speaker(await cg.get_variable(config[CONF_SPEAKER])))
    if CONF_ON_STATE in config:
        await automation.build_automation(var.get_state_trigger(), [(cg.std_string, "x")], config[CONF_ON_STATE])
