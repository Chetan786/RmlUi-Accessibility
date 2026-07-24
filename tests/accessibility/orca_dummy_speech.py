"""No-audio speech backend for the isolated Orca test."""

from orca import speechserver


class SpeechServer(speechserver.SpeechServer):
    @staticmethod
    def get_factory_name() -> str:
        return "RmlUi accessibility test (no audio)"

    def __init__(self, server_id: str = speechserver.SpeechServer.DEFAULT_SERVER_ID):
        super().__init__(server_id)
        speechserver.SpeechServer._active_servers[server_id] = self

    def say_all(self, utterance_iterator, progress_callback) -> None:
        for _context, _voice in utterance_iterator:
            pass
