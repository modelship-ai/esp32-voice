# modelship-voice

Firmware that connects a Home Assistant Voice PE straight to a [modelship](https://github.com/modelship-ai/modelship)
`/v1/realtime` pipeline.

**State: trial.** The wake word ("Okay Nabu" at first) or the centre button starts a question. It plays the reply and
listens again for a follow-up, and the log has what the server heard and answered. The wake word or the button
interrupts a reply; it does not listen to speech while it speaks. The connection stays up between questions for as
long as the conversation is kept. The dial sets the volume.

## Build and flash

There is one build, with no network, key or password in it. It is flashed over USB: there is no over-the-air update,
and nothing is logged over the cable.

```bash
uvx --python 3.12 --from esphome==2026.11.0b4 esphome compile voice-pe.yaml
uvx --from esptool esptool --port /dev/ttyACM0 erase-flash   # also clears an earlier firmware and its settings
uvx --from esptool esptool --port /dev/ttyACM0 write-flash 0 .esphome/build/voice-pe/build/firmware.factory.bin
```

[docs/owner-guide.md](docs/owner-guide.md) is the page that goes with a flashed device.

## Setting up

A device with no network opens an open hotspot named like itself (`voice-pe-xxxxxx`). Join it with a phone and open
`http://192.168.7.1` (phones usually offer to), pick the network, and press the centre button within 60 s. The device
restarts and joins it; its settings page is then at `https://voice-pe-xxxxxx.local`. The hotspot also comes back after a
minute without the stored network, and goes once the device is on a network again. The settings page itself is never
served on the hotspot.

**Factory reset:** hold the centre button for 10 s (the ring fills red; let go earlier to cancel). It erases the
network, settings, API key, password and certificate.

Ring during setup: dim orange pulsing is waiting for setup, white pulsing is waiting for the button.

## Settings page

`https://voice-pe-xxxxxx.local` (the name of its setup hotspot; the device's IP address works too). The certificate is the
device's own, so the browser warns once. The first visit chooses the password; after that the page changes the server,
key, model and assistant settings, and the next question uses them.

**Taking turns** chooses `server_vad` or `semantic_vad` and its fields; only the chosen kind's are sent. A device
starts with `semantic_vad` at `medium`.

The wake word is Okay Nabu, Hey Jarvis, Hey Mycroft or Alexa, one at a time, at one of three sensitivities
(`components/admin_page/behaviour.h`; the probability each one needs is in `voice-pe.yaml`'s `on_wake_settings`).

**Wi-Fi** changes the network; the device restarts to join it. **Logs** shows the device's information, warnings and errors since it started (the newest 100 KB), including what was
said and answered, never the key or password. Each line's time counts from the device's start, as it has no clock. The pages use no
scripts; their styles and logo are in `components/admin_page/styles.h`. **Device** changes the password and names the firmware version, which is
`esphome.project.version` in `voice-pe.yaml`.

The values in `voice-pe.yaml` are what a device starts with: OpenAI's server and `gpt-realtime-mini`, with no key.
Once the page has saved, the saved settings replace all of them. A forgotten password needs a factory reset.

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
| `components/admin_page/site.*`, `*_page.*`, `*_pages.*`, `html.*`, `page_writer.*`, `styles.h`, `settings_form.*`, `behaviour.*`, `choice.h`, `login.*`, `form.*`, `settings_codec.*`, `log_buffer.*`, `log_text.*` | The settings page: what each request gets, one file per screen, sent in pieces; checks, login, storage format and the kept log; plain C++ |
| `components/admin_page/hotspot_site.*`, `wifi_pages.*`, `networks.*`, `pending_wifi.h`, `hold_button.h` | Setup: the hotspot's page, the network forms, the confirmation and the button's two meanings; plain C++ |
| `components/admin_page/wifi_link.*`, `setup_panel.*`, `dns_server.*` | The pages' way to ESPHome's Wi-Fi, the button and ring during setup, and the hotspot's name server |
| `components/admin_page/web_server.*`, `store.*`, `password.*`, `certificate.*` | HTTPS and the port 80 redirect, flash storage, password hash and certificate; ESP-IDF |
| `components/admin_page/admin_page.*`, `log_keeper.*` | The ESPHome components that tie the page to the voice and keep the log |
| `server/assistant.yaml` | A modelship config with the pipeline the device uses |
| `test/run.sh` | Tone test of the converter; checks the parsing, address and session settings against a modelship checkout, and the settings page's behaviour |
| `test/fake_device.py` | Does what the device does against a running modelship |

Ring: blue listening (dim: listening again), yellow thinking, green speaking, red an error (the Settings page says which).
