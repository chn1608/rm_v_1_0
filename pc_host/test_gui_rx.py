"""V1.5.3M1 PC display and receive/UI regression tests.

This file starts with the display contract: the wire/API/CSV field stays in
millidegrees while the GUI renders degrees.  Receive/UI tests are added below
in the same maintenance series.
"""
import unittest

import gui


class AngleDisplayTests(unittest.TestCase):
    def test_positive_angle(self):
        self.assertEqual(gui.format_angle_deg(23400), "+23.4°")

    def test_negative_angle(self):
        self.assertEqual(gui.format_angle_deg(-17100), "-17.1°")
        self.assertEqual(gui.format_angle_deg(-4500), "-4.5°")

    def test_zero_angle(self):
        self.assertEqual(gui.format_angle_deg(0), "0.0°")
        self.assertEqual(gui.format_angle_deg(-40), "0.0°")

    def test_missing_angle(self):
        self.assertEqual(gui.format_angle_deg(None), "--")

    def test_field_titles_make_units_and_nature_explicit(self):
        fields = {key: label for key, label, _unit in gui.App.FIELDS}
        self.assertEqual(fields["servo_mdeg"], "舵机指令角度 (°)")
        self.assertEqual(fields["servo_us"], "舵机输出脉宽 (µs，软件计算)")


if __name__ == "__main__":
    unittest.main()
