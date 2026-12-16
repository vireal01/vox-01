import base64
import io
import unittest
from unittest.mock import patch
import wave

from scripts.fetch_wav import receive_wav, request_wav, NoWavResponse


def sample_wav():
    stream = io.BytesIO()
    with wave.open(stream, "wb") as wav:
        wav.setparams((1, 2, 16000, 0, "NONE", "not compressed"))
        wav.writeframes(b"\x00\x00\x05\x00")
    return stream.getvalue()


def transfer(data, payload=None):
    if payload is None:
        payload = data
    encoded = base64.b64encode(payload)
    return io.BytesIO(
        b"I boot: VOX-01\r\nVOXWAV BEGIN %d\r\n" % len(data)
        + b"VOXWAV DATA " + encoded + b"\r\nVOXWAV END\r\n"
    )


class WavTransferTest(unittest.TestCase):
    def test_round_trip(self):
        data = sample_wav()
        self.assertEqual(receive_wav(transfer(data)), data)

    def test_header_and_pcm_in_separate_lines(self):
        data = sample_wav()
        response = io.BytesIO(
            b"VOXWAV BEGIN %d\n" % len(data)
            + b"VOXWAV DATA " + base64.b64encode(data[:44]) + b"\n"
            + b"VOXWAV DATA " + base64.b64encode(data[44:]) + b"\n"
            + b"VOXWAV END\n"
        )
        self.assertEqual(receive_wav(response), data)

    def test_missing_recording(self):
        with self.assertRaisesRegex(ValueError, "No WAV on the board"):
            receive_wav(io.BytesIO(b"VOXWAV ERROR NO_RECORDING\r\n"))

    def test_truncated_payload(self):
        data = sample_wav()
        with self.assertRaisesRegex(ValueError, "Incomplete WAV"):
            receive_wav(transfer(data, data[:-1]))

    def test_corrupted_riff_length(self):
        data = sample_wav()
        with self.assertRaisesRegex(ValueError, "Invalid RIFF"):
            receive_wav(transfer(data[:4] + b"\xff\xff\xff\xff" + data[8:]))

    def test_timeout_without_response(self):
        with self.assertRaisesRegex(NoWavResponse, "No reply"):
            receive_wav(io.BytesIO(), response_timeout=0)

    def test_timeout_after_begin(self):
        with self.assertRaisesRegex(TimeoutError, "0/48 bytes"):
            receive_wav(io.BytesIO(b"VOXWAV BEGIN 48\n"), stall_timeout=0)

    def test_wait_keeps_port_open_until_render(self):
        sample = sample_wav()

        class TestPort(io.BytesIO):
            requests = 0

            def write(self, data):
                self.requests += 1
                self.seek(0)
                response = b"VOXWAV ERROR NO_RECORDING\n" if self.requests == 1 else transfer(sample).read()
                super().write(response)
                self.truncate()
                self.seek(0)
                return len(data)

        port = TestPort()
        with patch("scripts.fetch_wav.time.sleep"):
            self.assertEqual(request_wav(port, wait=True), sample)
        self.assertEqual(port.requests, 2)
