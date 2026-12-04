"""The device's addresses and session.update, as message_test prints them, against modelship's session code."""

import json
import sys

import yaml
from modelship.infer.pipelines.assistant import session_config as sc
from modelship.infer.pipelines.assistant.client_events import parse_event
from modelship.openai.protocol.realtime import SessionUpdate
from modelship.utils.config_schema import parse_pipeline

lines = open(sys.argv[1], encoding="utf-8").read().split("\n")
bare_url, bare, full_url, full, no_key, with_key, broken_key, *events, pause = lines[:11]
assert bare_url == "ws://host:8000/modelship/v1/realtime?model=assistant", bare_url
assert full_url == "wss://api.openai.com/v1/realtime?model=a%20model%2F2", full_url

assert (no_key, with_key, broken_key) == ("", "Authorization: Bearer sk-test_1.2|", ""), (no_key, with_key, broken_key)
assert "sk-test" not in full + full_url, "the key goes in its header only"

# what was not chosen is not sent
session = json.loads(bare)["session"]
assert set(session) == {"type", "audio"}, session
assert set(session["audio"]["input"]) == {"format"} and set(session["audio"]["output"]) == {"format"}, session

pipeline = parse_pipeline(yaml.safe_load(open("config/examples/realtime.yaml"))["pipelines"][0])
for message in (bare, full, pause):
    state = sc.new_session(pipeline, 3600)
    update = SessionUpdate.model_validate_json(message).session
    assert sc.check_update(state, update, pipeline, False) is None
    sc.apply_update(state, update)
    assert state.audio.input.format.rate == 24000
    turns = state.audio.input.turn_detection
    if message is bare:
        assert turns.type == "server_vad", turns
    elif message is full:
        assert (turns.type, turns.eagerness) == ("semantic_vad", "low"), turns
        assert "silence_duration_ms" not in message
    else:
        assert (turns.type, turns.threshold, turns.silence_duration_ms, turns.prefix_padding_ms) == (
            "server_vad", 0.6, 900, 200), turns
        assert "eagerness" not in message
assert state.instructions == 'Say "hi".\nThen C:\\ and\ta tab, café.', repr(state.instructions)
assert state.audio.output.voice == "af_heart" and state.audio.output.speed == 1.25
assert state.audio.input.transcription.model == "a-transcriber"
assert state.audio.input.transcription.language == "en"
assert state.max_output_tokens == 500 and state.reasoning.effort == "low"
# the events of a running session, as modelship reads them
read = [parse_event(event, [kind]) for event, kind in zip(
    events, ["input_audio_buffer.clear", "response.cancel", "conversation.item.truncate"], strict=True)]
assert [event.type for event in read] == ["input_audio_buffer.clear", "response.cancel", "conversation.item.truncate"]
assert [event.event_id for event in read] == ["device"] * 3, read
assert (read[2].item_id, read[2].content_index, read[2].audio_end_ms) == ("item_1", 0, 1500), read[2]
print("session settings: ok")
