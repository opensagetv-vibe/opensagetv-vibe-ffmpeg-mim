import unittest
from motion_edge_quality import WIDTH,HEIGHT,FRAMES,fixture_source,measure,qualifies

def fixture(*,woven=False,frozen=False):
    data=bytearray()
    for frame in range(FRAMES):
        for y in range(HEIGHT):
            edge=int(80+4*(0 if frozen else frame)+.5*y+2*(y%2 if woven else 0)+.999)
            data.extend(bytes([235])*edge+bytes([16])*(WIDTH-edge))
    return bytes(data)

class MotionQuality(unittest.TestCase):
    def test_progressive_and_known_woven_controls_are_distinct(self):
        good=measure(fixture());bad=measure(fixture(woven=True))
        self.assertEqual(good['medianAbsoluteParityOffsetPx'],.5)
        self.assertEqual(bad['medianAbsoluteParityOffsetPx'],2.5)
        self.assertTrue(qualifies(good));self.assertFalse(qualifies(bad))
        self.assertTrue(qualifies(bad,woven_control=True))
        self.assertFalse(qualifies(good,woven_control=True))
    def test_wrong_blank_truncated_and_frozen_cannot_pass(self):
        for raw in (b'',bytes(WIDTH*HEIGHT*FRAMES)):
            with self.assertRaises(ValueError):measure(raw)
        self.assertFalse(qualifies(measure(fixture(frozen=True))))
    def test_authored_motion_is_before_weaving(self):
        self.assertIn('80+2*N+Y/2',fixture_source())
        self.assertIn('rate=60',fixture_source())

if __name__=='__main__':unittest.main()
