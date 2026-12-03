"""`realtime:` — one turn at a time with an OpenAI Realtime compatible server: microphone up, reply on the speaker."""

from esphome import automation
import esphome.codegen as cg
from esphome.components import esp32, microphone, speaker
import esphome.config_validation as cv
from esphome.const import CONF_ID, CONF_MICROPHONE, CONF_MODEL, CONF_ON_STATE, CONF_SPEAKER

CONF_SERVER = "server"
CONF_INSTRUCTIONS = "instructions"
CONF_VOICE = "voice"
CONF_LANGUAGE = "language"
CONF_SPEED = "speed"
CONF_MAX_OUTPUT_TOKENS = "max_output_tokens"
CONF_REASONING_EFFORT = "reasoning_effort"
# the settings that are only sent when given
OPTIONAL_SETTINGS = (CONF_INSTRUCTIONS, CONF_VOICE, CONF_LANGUAGE, CONF_SPEED, CONF_MAX_OUTPUT_TOKENS, CONF_REASONING_EFFORT)

DEPENDENCIES = ["network", "microphone", "speaker"]

realtime_ns = cg.esphome_ns.namespace("realtime_voice")
RealtimeVoice = realtime_ns.class_("RealtimeVoice", cg.Component)



def _websocket_address(value):
    value = cv.string_strict(value)
    if not value.startswith(("ws://", "wss://")):
        raise cv.Invalid("The server address starts with ws:// or wss://")
    return value


CONFIG_SCHEMA = cv.Schema(
    {
        cv.GenerateID(): cv.declare_id(RealtimeVoice),
        # the API's base address, such as ws://host:8000/modelship/v1
        cv.Required(CONF_SERVER): _websocket_address,
        cv.Required(CONF_MODEL): cv.string_strict,
        # the system prompt; the limit is what the device's settings storage takes
        cv.Optional(CONF_INSTRUCTIONS): cv.All(cv.string, cv.Length(max=3999)),
        cv.Optional(CONF_VOICE): cv.string_strict,
        cv.Optional(CONF_LANGUAGE): cv.string_strict,
        cv.Optional(CONF_SPEED): cv.float_range(min=0.25, max=1.5),
        cv.Optional(CONF_MAX_OUTPUT_TOKENS): cv.int_range(min=1, max=4096),
        cv.Optional(CONF_REASONING_EFFORT): cv.one_of("minimal", "low", "medium", "high", "xhigh", lower=True),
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
    settings = var.settings()
    for key in (CONF_SERVER, CONF_MODEL, *OPTIONAL_SETTINGS):
        if key in config:
            cg.add(cg.RawStatement(f"{settings}.{key} = {cg.safe_exp(config[key])};"))
    cg.add(var.set_microphone_source(await microphone.microphone_source_to_code(config[CONF_MICROPHONE])))
    cg.add(var.set_speaker(await cg.get_variable(config[CONF_SPEAKER])))
    if CONF_ON_STATE in config:
        await automation.build_automation(var.get_state_trigger(), [(cg.std_string, "x")], config[CONF_ON_STATE])
