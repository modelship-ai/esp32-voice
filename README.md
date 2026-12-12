# esp32-voice

Voice assistant firmware for ESP32 boards that talks straight to a Realtime API server:
[modelship](https://github.com/modelship-ai/modelship) on your own hardware, OpenAI, or anything else that speaks the
same `/v1/realtime`. No Home Assistant is involved. It is built on [ESPHome](https://esphome.io).

**State: trial.** It listens for a wake word, answers out loud and remembers the conversation for a few minutes; it can
also listen for a follow-up without the wake word. It is set up from a phone. It has no tools of its own, but when the
server runs tools for it, as modelship does with MCP servers, the device waits for them and the model goes on with what
they returned, so it can control things through the server.

## Boards

| Board | Flashing | For its owner |
|---|---|---|
| Home Assistant Voice PE | [boards/voice-pe/](boards/voice-pe/README.md) | [owner's guide](boards/voice-pe/owner-guide.md) |

One board so far. It runs on the ESP32 family only; [docs/development.md](docs/development.md#adding-a-board) says what
another board needs.

## Build

You need a computer with [uv](https://docs.astral.sh/uv/getting-started/installation/), which fetches Python, ESPHome
and esptool.

```bash
git clone https://github.com/modelship-ai/esp32-voice.git
cd esp32-voice
uvx --python 3.12 --from esphome==2026.11.0b4 esphome compile boards/voice-pe/voice-pe.yaml
```

An image has no network, key or password in it, so one build serves any device of that board. Flashing steps differ by
board: follow the board's page.

## Server

On the device's **Settings** page, `server` is the API's base address and the device adds `/realtime?model=…`.

| | server | model |
|---|---|---|
| OpenAI (what a device starts with) | `wss://api.openai.com/v1` | `gpt-realtime-mini` |
| modelship | `ws://<host>:8000/modelship/v1` | `assistant` |

modelship has an [example config with the
pipeline](https://github.com/modelship-ai/modelship/blob/main/config/examples/realtime.yaml). `wss://` needs a
certificate of a public authority, so a self-signed one isn't accepted. An API key is sent as a Bearer token, which
`ws://` carries unencrypted.

`voice`, `transcription_model` and `language` are names the server knows. OpenAI takes a `language` only with a
`transcription_model`, and both shape only the written transcript: its model hears the audio itself.

## Developing

[docs/development.md](docs/development.md) has how the code is laid out, the tests and the choices behind it.

## Licence

[GPL-3.0](LICENSE), as ESPHome's C++ code is. `components/realtime/resampler.*` is David Bryant's
[audio-resampler](https://github.com/dbry/audio-resampler) under the BSD licence in
[RESAMPLER_LICENSE.txt](components/realtime/RESAMPLER_LICENSE.txt).
