# modelship-voice

Firmware that connects a Home Assistant Voice PE straight to a [modelship](https://github.com/modelship-ai/modelship)
`/v1/realtime` pipeline.

**State: trial.** It listens for one turn after "Okay Nabu" and logs what the server heard and answered. It does not
play replies yet. The speaker works: the centre button plays a test tone and the dial sets the volume.

## Build and flash

```bash
cp secrets.example.yaml secrets.yaml   # then fill it in
uvx --python 3.12 --from esphome==2026.11.0b4 esphome run voice-pe.yaml --device /dev/ttyACM0
```

Leave out `--device` to update over Wi-Fi.

## Layout

| Path | What it is |
|---|---|
| `voice-pe.yaml` | Voice PE hardware, wake word, lights, speaker and dial |
| `components/realtime/realtime_json.h` | Reads server events; plain C++ |
| `components/realtime/realtime_client.*` | WebSocket connection and audio sending, on its own task; plain ESP-IDF |
| `components/realtime/rate_converter.*` | Converts the microphone's rate to the 24 kHz the Realtime spec takes; plain C++ |
| `components/realtime/resampler.*` | David Bryant's [audio-resampler](https://github.com/dbry/audio-resampler) at `004f8dc`, BSD (`RESAMPLER_LICENSE.txt`); changes are commented in the files |
| `components/realtime/realtime_voice.*` | The ESPHome component: states and timeouts |
| `server/assistant.yaml` | A modelship config with the pipeline the device uses |
| `test/run.sh` | Tone test of the converter; checks the parsing and session settings against a modelship checkout |
| `test/fake_device.py` | Does what the device does against a running modelship |

Ring: blue listening, yellow thinking, red an error (see `esphome logs`).
