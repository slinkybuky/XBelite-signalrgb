import unittest
from unittest.mock import patch
import bridge


class BridgeTests(unittest.TestCase):
    def test_packet_write(self):
        with patch('bridge.os.write', return_value=len(bridge.INIT)) as write:
            bridge.write_packet(5, bridge.INIT)
            write.assert_called_once_with(5, bridge.INIT)

    def test_short_write(self):
        with patch('bridge.os.write', return_value=1):
            with self.assertRaises(OSError):
                bridge.write_packet(5, bridge.INIT)

    def test_loopback_only(self):
        self.assertEqual(bridge.HOST, '127.0.0.1')


if __name__ == '__main__':
    unittest.main()
