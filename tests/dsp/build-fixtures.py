#!/usr/bin/env python3
"""Build the DSP guest test program (fixtures/DSP.hex) from guest/.
SPDX-License-Identifier: GPL-2.0-or-later
"""
import argparse,hashlib,json,subprocess
from pathlib import Path
HERE=Path(__file__).resolve().parent

def sha(p):return hashlib.sha256(p.read_bytes()).hexdigest()
def main():
    p=argparse.ArgumentParser(description=__doc__)
    p.add_argument('--out-dir',required=True,type=Path)
    p.add_argument('--cc',default='m68k-atari-mint-gcc')
    a=p.parse_args();out=a.out_dir.resolve();out.mkdir(parents=True,exist_ok=True)
    subprocess.run([a.cc,'-m68040','-c',str(HERE/'guest/dsp.S'),'-o',str(out/'dsp-asm.o')],check=True)
    subprocess.run([a.cc,'-m68000','-msoft-float','-O2','-Wall','-Wextra',str(HERE/'guest/dsp.c'),str(out/'dsp-asm.o'),'-o',str(out/'DSP.PRG')],check=True)
    (out/'DSP.hex').write_text((out/'DSP.PRG').read_bytes().hex()+'\n')
    record={'compiler':subprocess.check_output([a.cc,'--version'],text=True).splitlines()[0],
            'build_recipe':'tests/dsp/build-fixtures.py',
            'guest_sha256':{'DSP.PRG':sha(out/'DSP.PRG')},
            'source_sha256':{'guest/'+n:sha(HERE/'guest'/n) for n in ('dsp.S','dsp.c')}}
    (out/'provenance.json').write_text(json.dumps(record,indent=2)+'\n');print('Built the DSP test guest:',out)
if __name__=='__main__':main()
