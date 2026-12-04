# Developing

## How it fits together

A board's YAML (`boards/<board>/<board>.yaml`) names it and includes what every board shares from `common/` and its own
hardware from its folder. Two components of this repository do the work:

- **`components/realtime/`** talks to the server. `Conversation` holds the rules: what the wake word, the button, the
  server's events and the timeouts do. `Client` carries them over one WebSocket. `RealtimeVoice` is the ESPHome
  component that joins the two to the microphone and the speaker.
- **`components/admin_page/`** is the settings page, the setup hotspot and the log.

Most of the logic is plain C++, with no ESPHome or ESP-IDF types, so that it runs in tests on a computer.

## Layout

| Path | What it is |
|---|---|
| `common/network.yaml` | Wi-Fi, setup hotspot, log |
| `common/assistant.yaml` | **The settings a device starts with**, and the two components |
| `boards/voice-pe/voice-pe.yaml` | The board's names, and what it includes |
| `boards/voice-pe/hardware.yaml` | Chip, memory, internal bus, the XMOS microphone processor |
| `boards/voice-pe/audio.yaml` | Microphones, DAC, speaker chain, boot |
| `boards/voice-pe/controls.yaml` | Dial, centre button, mute switch, headphone socket |
| `boards/voice-pe/wake_words.yaml` | Wake word models, their names and sensitivities |
| `boards/voice-pe/ring.yaml` | What the LEDs show |

## Adding a board

Make `boards/<board>/` with a `<board>.yaml` like the Voice PE's, a README with its flashing steps, and a line in the
top README's table and in `.github/workflows/check.yml`. The board gives:

| Key | What |
|---|---|
| `realtime: microphone` | A 16-bit mono source |
| `realtime: speaker` | A speaker that takes 24 kHz mono 16-bit |
| `admin_page: title` | What its pages are headed |
| `admin_page: button`, `button_name` | A button that starts a turn, confirms setup and erases; and what to call it |
| `admin_page: wake_words` | Optional: the `micro_wake_word` models, each with a name and three cutoffs |
| `on_wake_word_detected` | With wake words: `id(voice).wake()` |
| `realtime: on_state`, `admin_page: on_ring` | Optional: what its lights show |

It needs an ESP32 with PSRAM: the reply buffer alone is 3 MB, and the Voice PE has 8 MB. A chip that ESPHome's
`micro_wake_word` supports is needed for a wake word. Interrupting a reply by wake word needs echo cancellation. Only
the Voice PE has been tried; a board without a wake word has never run.

In `components/realtime/`:

| Files | What it is | Plain C++ |
|---|---|---|
| `conversation.*` | States, timeouts, follow-up listening, memory, interruption | yes |
| `server_events.*`, `realtime_json.h` | What a server event means | yes |
| `turn_tracker.h`, `spoken_item.h` | Whose response is arriving; what to truncate | yes |
| `session_message.*`, `settings.h` | The address, `session.update` and the other events sent | yes |
| `event.h` | What the client reports | yes |
| `rate_converter.*`, `resampler.*` | Microphone rate to the 24 kHz the Realtime spec takes | yes |
| `realtime_client.*` | The client's interface and its task | ESP-IDF |
| `connection.*` | The WebSocket, and whole messages from its pieces | ESP-IDF |
| `uplink.*`, `downlink.*` | What is sent; what is received | ESP-IDF |
| `marked_ring.*` | Audio buffers that drop what belongs to an earlier turn | ESP-IDF |
| `realtime_voice.*`, `reply_player.*` | The ESPHome component and the reply's playing | ESPHome |

In `components/admin_page/`:

| Files | What it is | Plain C++ |
|---|---|---|
| `site.*`, `hotspot_site.*` | What each request to the two web pages gets | yes |
| `*_page.*`, `*_pages.*`, `html.*`, `page_writer.*`, `styles.h` | One file per screen, sent in pieces | yes |
| `settings_form.*`, `settings_codec.*`, `behaviour.*`, `choice.h`, `form.*`, `networks.*` | Form checks and the stored formats | yes |
| `login.*`, `log_buffer.*`, `log_text.*`, `pending_wifi.h`, `hold_button.h` | Login, kept log, setup's confirmation and button | yes |
| `web_server.*`, `store.*`, `password.*`, `certificate.*`, `dns_server.*` | HTTPS, flash storage, secrets, the hotspot's name server | ESP-IDF |
| `admin_page.*`, `wake_models.*`, `wifi_link.*`, `setup_panel.*`, `log_keeper.*` | The ESPHome components | ESPHome |

## Tests

```bash
sh test/run.sh                        # needs gcc and g++
sh test/run.sh /path/to/modelship     # also checks against modelship; the checkout needs a .venv
```

The first runs the rate converter's tone test, the conversation's rules against a fake device and clock, the reading
of server events and the settings pages. The second also feeds the reader events that modelship generates, and has
modelship's session code accept everything the device sends. CI runs the first and builds the firmware; nothing tests
the ESP-IDF and ESPHome files short of a device.

## The conversation

One WebSocket is one conversation, carrying a turn after another. If set to (it is off at first), the device listens
again unasked after a reply: 8 s if the reply ended with a question, otherwise 4 s. The connection stays up for the
kept time (0, 1, 5 or 15 min) after the last reply. It is dropped, and the conversation with it, on new settings, a
failed turn, a lost connection, a session over 55 minutes old, or 40 s without a word or pong from the server.

A response belongs to the turn whose audio ended before it began, so an interrupted turn's late audio is dropped. An
interruption sends `response.cancel` (unless the response is finished) and `conversation.item.truncate` at what was
heard. The device's events carry `event_id: "device"`, and the server's errors about them are only logged.

The server ends a turn. If speech goes on for 35 s the device does it instead, with `input_audio_buffer.commit` and
`response.create`.

## The pages

A device with no network opens an open hotspot named like itself. Its page at `http://192.168.7.1` only chooses a
network, which the board's button confirms within 60 s. The hotspot also comes back after a minute without the stored
network. The settings page is never served on it. Holding the button 10 s erases everything.

The settings page is HTTPS with the device's own certificate, and behind a password chosen on the first visit. It
uses no scripts, and never shows the API key again. The log is the information, warnings and errors since start (the
newest 100 KB), what was said and answered included; each line's time counts from the start, as there is no clock.
Nothing is logged over USB.

The values in `common/assistant.yaml` are what a device starts with. Once the page has saved, the saved settings
replace all of them.

## Pinned versions

ESPHome (the build command, in the READMEs and `.github/workflows/check.yml`), the `voice_kit` component and XMOS
firmware (`boards/voice-pe/hardware.yaml`), the wake word and voice detector models
(`boards/voice-pe/wake_words.yaml`), and the WebSocket client (`components/realtime/__init__.py`). Alexa's moderate
and very sensitive cutoffs are estimates.
