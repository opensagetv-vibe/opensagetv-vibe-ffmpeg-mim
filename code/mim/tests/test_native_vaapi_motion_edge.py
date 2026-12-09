"""Offline controls for the external native VAAPI pixel oracle."""
import importlib.util,math
from pathlib import Path
import unittest
s=importlib.util.spec_from_file_location('motion',Path(__file__).with_name('run_native_vaapi_motion_edge.py'))
m=importlib.util.module_from_spec(s);s.loader.exec_module(m)


class MotionEdgeOracle(unittest.TestCase):
    def raw(self,woven=False,frozen=False):
        data=bytearray()
        for n in range(16):
            for y in range(360):
                x=math.ceil(80+(0 if frozen else 2*n)+y/2+(2 if woven and y%2 else 0))
                data.extend(bytes([235])*x+bytes([16])*(640-x))
        return data

    def test_progressive_and_woven_are_distinct(self):
        p=m.measure(self.raw());w=m.measure(self.raw(woven=True))
        self.assertEqual(p['medianAbsoluteParityOffsetPx'],.5)
        self.assertEqual(w['medianAbsoluteParityOffsetPx'],2.5)
        self.assertEqual(p['uniqueEdgePositions'],16)
        self.assertEqual(w['uniqueEdgePositions'],16)

    def test_static_pattern_does_not_prove_cadence(self):
        self.assertEqual(m.measure(self.raw(frozen=True))['uniqueEdgePositions'],1)

    def test_blank_or_truncated_output_refused(self):
        for raw in (b'',bytes(16*640*360)):
            with self.assertRaises(AssertionError):m.measure(raw)


if __name__=='__main__':unittest.main()
