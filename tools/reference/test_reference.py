"""Checks that the reference's parts obey what they should. Run: python tools/reference/test_reference.py"""
import unittest

import numpy as np

import glass
import screen
import signals
from sets import Tube

COLOUR = (0.6, 0.35, 0.2)


def middle(drive):
    """The mean colour well inside the picture."""
    return drive[:, 100:180, drive.shape[2] // 4:-drive.shape[2] // 4].mean(axis=(1, 2))


class Signal(unittest.TestCase):
    def through(self, standard, connection, receiver=None):
        picture = np.full((240, 320, 3), COLOUR)
        return middle(signals.received_rgb(picture, standard, connection, receiver or signals.Receiver()))

    def test_a_flat_colour_survives_every_connection(self):
        clean = signals.Receiver(noise=0.0, ghost=0.0, sound_level=0.0)
        for standard in signals.STANDARDS:
            for connection in ("rgb", "svideo", "composite", "rf"):
                with self.subTest(standard=standard, connection=connection):
                    np.testing.assert_allclose(self.through(standard, connection, clean), COLOUR, atol=0.02)


class Screen(unittest.TestCase):
    def test_mask_passes_its_open_area(self):
        for kind, share in (("slot", 0.7 / 3 * 0.85), ("grille", 0.7 / 3), ("dot", 0.3023 * 0.7**2)):
            with self.subTest(mask=kind):
                lit = screen.mask(Tube(mask=kind), 1200, 1600, 1)
                self.assertAlmostEqual(lit.mean(), share, delta=0.003)


class Glass(unittest.TestCase):
    def test_a_trip_through_the_glass_returns_less_than_left(self):
        returned = glass.bounce_kernel(Tube(), 0.5).sum()
        self.assertTrue(0.0 < returned < Tube().reflectance)

    def test_a_flat_plate_seen_head_on_is_not_displaced(self):
        x, y, through = glass.trace(Tube(faceplate="flat"), 0.0, 0.0)
        self.assertAlmostEqual(float(x), 0.0)
        self.assertAlmostEqual(float(through), (1 - glass.reflectance(np.float64(0.0), 1.53)) * 0.6, places=4)


if __name__ == "__main__":
    unittest.main()
