import base64
import io
import unittest
import wave

from scripts.fetch_wav import receive_wav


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

    def test_missing_recording(self):
        with self.assertRaisesRegex(ValueError, "NO_RECORDING"):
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
        with self.assertRaises(TimeoutError):
            receive_wav(io.BytesIO(), timeout=0)
