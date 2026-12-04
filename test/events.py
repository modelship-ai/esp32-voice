"""Server events as modelship writes them, one to a line, for parse_test."""

import json

from modelship.openai.protocol.realtime import RealtimeError, error_event, server_event

usage = {"input_tokens": 0, "output_tokens": 0, "total_tokens": 0}
at = {"response_id": "r", "item_id": "item_1", "output_index": 0, "content_index": 0}


def response(kind, status, details=None):
    body = {"object": "realtime.response", "id": "r", "status": status, "status_details": details, "output": [],
            "usage": usage}
    return server_event(kind, response=body)


events = [
    server_event("input_audio_buffer.speech_started", audio_start_ms=1, item_id="type"),
    server_event("input_audio_buffer.speech_stopped", audio_end_ms=2, item_id="i"),
    server_event("conversation.item.input_audio_transcription.completed", item_id="i", content_index=0,
                 transcript='turn on the "kitchen" light\nplease'),
    response("response.created", "in_progress"),
    server_event("response.output_audio.delta", **at, delta="AAAA"),
    server_event("response.output_audio_transcript.done", **at, transcript="On it?"),
    response("response.done", "completed"),
    response("response.done", "failed",
             {"type": "failed", "error": {"type": "server_error", "code": "rate_limit_exceeded"}}),
    error_event(RealtimeError(message="model isn't ready", type="server_error")),
    error_event(RealtimeError(message="No response to cancel is in progress.", event_id="device")),
]
for event in events:
    print(json.dumps(event))
