"""Additional WSL rate proof cannot retarget the original225/load matrix."""
import unittest
from pathlib import Path
class Scope(unittest.TestCase):
 def test_wsl_is_explicit_growing_only_and_gpu_pinned(self):
  source=Path(__file__).with_name('nvenc_extended_worker.py').read_text()
  for value in ("BASE = ['docker', 'exec', '-i', 'sagetvopen-sagetv-server-java11-gpu']","if a.run_nv172_wsl:","a.case == 'growing'","os.environ.get('WSL_DISTRO_NAME') == 'SageTV-GPU'","BASE = ['docker', 'exec', '-i', 'sagetv226-wsl']","r['gpuUuid'] == 'GPU-4aa88507-59d0-deeb-28f8-c4553f692ae1'"):
   self.assertIn(value,source)
 def test_identity_and_output_measurement_not_acks_only(self):
  source=Path(__file__).with_name('nvenc_extended_worker.py').read_text()
  for value in ("'startTicks'","assert owner == self.owner","((8, 18), (28, 38), (48, 58))","assert decoded.returncode == 0 and not decoded.stderr.strip()","'identity': job.owner"):
   self.assertIn(value,source)
if __name__=='__main__':unittest.main()
