import subprocess,sys,tempfile
from pathlib import Path
with tempfile.TemporaryDirectory() as directory:
    subprocess.run([sys.executable,Path(__file__).with_name('fixtures.py'),directory],check=True)
    subprocess.run([sys.argv[1],directory,*sys.argv[2:]],check=True)
