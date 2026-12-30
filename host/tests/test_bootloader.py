import unittest

from conq import bootloader


class FakeUno:
    """Answers as Optiboot does, after ignoring the first calls."""

    def __init__(self, deaf_calls: int = 0) -> None:
        self.flash = bytes(i % 251 for i in range(0x8000))
        self.deaf_calls = deaf_calls
        self.address = 0
        self.out = b""
        self.left = False

    def write(self, data: bytes) -> None:
        assert data[-1] == 0x20
        body = b""
        if data[0] == 0x30 and self.deaf_calls:
            self.deaf_calls -= 1
            return
        if data[0] == 0x55:
            self.address = 2 * int.from_bytes(data[1:3], "little")
        elif data[0] == 0x74:
            body = self.flash[self.address:self.address + int.from_bytes(data[1:3], "big")]
        elif data[0] == 0x75:
            body = bytes([0x1E, 0x95, 0x0F])
        elif data[0] == 0x51:
            self.left = True
        self.out += bytes([0x14]) + body + bytes([0x10])

    def read(self, size: int) -> bytes:
        data, self.out = self.out[:size], self.out[size:]
        return data

    def reset_input_buffer(self) -> None:
        self.out = b""


class BootloaderTest(unittest.TestCase):
    """D2: the computer's side of talking to the UNO's bootloader."""

    def test_calls_until_the_bootloader_answers(self) -> None:
        self.assertTrue(bootloader.Bootloader(FakeUno(deaf_calls=2)).sync(quiet=0))

    def test_gives_up_when_nothing_answers(self) -> None:
        self.assertFalse(bootloader.Bootloader(FakeUno(deaf_calls=1000)).sync(quiet=0, timeout=0.2))

    def test_reads_the_signature_and_flash_by_byte_address(self) -> None:
        uno = FakeUno()
        loader = bootloader.Bootloader(uno)
        self.assertEqual(loader.signature(), bootloader.ATMEGA328P)
        self.assertEqual(loader.read(0x7E00, 10), uno.flash[0x7E00:0x7E0A])
        loader.leave()
        self.assertTrue(uno.left)

    def test_a_short_answer_is_an_error(self) -> None:
        uno = FakeUno()
        uno.flash = b""
        with self.assertRaises(bootloader.BootloaderError):
            bootloader.Bootloader(uno).read(0, 16)

    def test_refuses_odd_addresses_and_long_reads(self) -> None:
        loader = bootloader.Bootloader(FakeUno())
        for address, length in ((1, 2), (0, 129), (0, 0)):
            with self.assertRaises(ValueError):
                loader.read(address, length)


if __name__ == "__main__":
    unittest.main()
