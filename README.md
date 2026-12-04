# modelship-voice

Firmware that connects a Home Assistant Voice PE straight to a [modelship](https://github.com/modelship-ai/modelship)
`/v1/realtime` pipeline.

**State: trial.** One question per "Okay Nabu" (or centre button): it plays the reply and logs what the server heard
and answered. The button also stops a reply, and the dial sets the volume. It does not listen while it speaks, so
you can't talk over it.

## Build and flash

```bash
cp secrets.example.yaml secrets.yaml   # then fill it in
uvx --python 3.12 --from esphome==2026.11.0b4 esphome run voice-pe.yaml --device /dev/ttyACM0
```

Leave out `--device` to update over Wi-Fi.

## Server

`server` is the API's base address, `ws://…` or `wss://…`, and the device adds `/realtime?model=…`. `wss://` needs a
certificate of a public authority, so a self-signed one isn't accepted. An `api_key` is sent as a Bearer token, which
`ws://` carries unencrypted.

`voice`, `transcription_model` and `language` are names the server knows. OpenAI takes a `language` only with a
`transcription_model`, and both shape only the written transcript: its model hears the audio itself.

## Layout

| Path | What it is |
|---|---|
| `voice-pe.yaml` | Voice PE hardware, wake word, lights, speaker and dial |
| `components/realtime/realtime_json.h` | Reads server events; plain C++ |
| `components/realtime/realtime_client.*` | WebSocket connection and audio sending, on its own task; plain ESP-IDF |
| `components/realtime/settings.h`, `session_message.*` | What the owner chooses, and the address and `session.update` made from it; plain C++ |
| `components/realtime/rate_converter.*` | Converts the microphone's rate to the 24 kHz the Realtime spec takes; plain C++ |
| `components/realtime/resampler.*` | David Bryant's [audio-resampler](https://github.com/dbry/audio-resampler) at `004f8dc`, BSD (`RESAMPLER_LICENSE.txt`); changes are commented in the files |
| `components/realtime/realtime_voice.*` | The ESPHome component: states and timeouts |
| `components/realtime/reply_player.*` | Plays a reply through an ESPHome speaker |
| `components/realtime/marked_ring.*` | The audio buffers, which drop what belongs to an earlier turn |
| `server/assistant.yaml` | A modelship config with the pipeline the device uses |
| `test/run.sh` | Tone test of the converter; checks the parsing, address and session settings against a modelship checkout |
| `test/fake_device.py` | Does what the device does against a running modelship |

Ring: blue listening, yellow thinking, green speaking, red an error (see `esphome logs`).
