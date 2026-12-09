import unittest
from verify_persistent_caption_payload import h264_caption,mpeg2_caption

class CaptionPayloadTests(unittest.TestCase):
    def nal(self,caption):
        body=b'\xb5\x00\x31GA94\x03'+caption
        raw=bytes((4,len(body)))+body+b'\x80'
        escaped=bytearray();zeros=0
        for value in raw:
            if zeros>=2 and value<=3:escaped.append(3);zeros=0
            escaped.append(value);zeros=zeros+1 if value==0 else 0
        return b'\x00\x00\x00\x01\x06'+bytes(escaped)
    def test_exact_and_escaped_tuples(self):
        for value in (b'\xfc\x94\x2c',b'\x00\x00\x01'):
            caption=b'\xc1\xff'+value+b'\xff'
            self.assertEqual(value,mpeg2_caption(b'\x00\x00\x01\xb2GA94\x03'+caption))
            self.assertEqual(value,h264_caption(self.nal(caption)))
    def test_missing_duplicate_and_malformed_refused(self):
        valid=self.nal(b'\xc1\xff\xfc\x94\x2c\xff')
        for data in (b'no SEI',valid+valid,self.nal(b'\xc1\xff\xfc\x94\x2c\x00')):
            with self.assertRaises(AssertionError):h264_caption(data)

if __name__=='__main__':unittest.main()
