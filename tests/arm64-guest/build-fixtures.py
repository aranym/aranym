#!/usr/bin/env python3
"""Build the ARM64 JIT guest test programs (fixtures/*.hex) from guest/.
SPDX-License-Identifier: GPL-2.0-or-later
"""
import argparse,hashlib,json
from pathlib import Path
import subprocess
HERE=Path(__file__).resolve().parent
ROOT=HERE.parents[1]

def sha(p):return hashlib.sha256(p.read_bytes()).hexdigest()
def main():
    p=argparse.ArgumentParser(description=__doc__)
    p.add_argument('--out-dir',required=True,type=Path)
    p.add_argument('--cc',default='m68k-atari-mint-gcc')
    a=p.parse_args();out=a.out_dir.resolve();out.mkdir(parents=True,exist_ok=True)
    commands=[]
    def run(command):commands.append([str(x) for x in command]);subprocess.run(commands[-1],check=True)
    cases=[('EMUON','emulop-jit',['-DEMULOP_EXPECT_JIT=1']),('EMUOFF','emulop-jit',['-DEMULOP_EXPECT_JIT=0']),
           ('EMUNEG','emulop-jit',['-DEMULOP_EXPECT_JIT=1','-DEMULOP_EXPECT_PC_DELTA=2']),
           ('INVALID','invalidation',[]),('TRACE','trace',[]),
           ('MASTER','master-bridge',[]),('ARMFPU','arm64-fpu',[])]
    for family in ('emulop-jit','invalidation','trace','master-bridge','arm64-fpu'):
        run([a.cc,'-m68040','-c',HERE/'guest'/(family+'.S'),'-o',out/(family+'.o')])
    for name,family,defines in cases:
        run([a.cc,'-m68000','-msoft-float','-O2','-Wall','-Wextra',*defines,'-c',HERE/'guest'/(family+'.c'),'-o',out/(name+'.o')])
        run([a.cc,'-m68000','-msoft-float',out/(name+'.o'),out/(family+'.o'),'-o',out/(name+'.PRG')])
    run([a.cc,'-m68040','-DIARB_MASTER=1','-c',HERE/'guest/irq-arbitration.S','-o',out/'master-irq.o'])
    for name,sources in (('MVBL',1),('MMFP',2)):
        run([a.cc,'-m68000','-msoft-float','-O2','-Wall','-Wextra','-DIARB_MASTER=1',
             '-DIARB_SOURCES='+str(sources),HERE/'guest/irq-arbitration.c',out/'master-irq.o','-o',out/(name+'.PRG')])
        cases.append((name,'irq-arbitration',[]))
    for name,_,_ in cases:
        (out/(name+'.hex')).write_text((out/(name+'.PRG')).read_bytes().hex()+'\n')
    record={'compiler':subprocess.check_output([a.cc,'--version'],text=True).splitlines()[0],
            'build_recipe':'tests/arm64-guest/build-fixtures.py','commands':commands,
            'guest_sha256':{name+'.PRG':sha(out/(name+'.PRG')) for name,_,_ in cases},
            'source_sha256':{str(x.relative_to(ROOT)):sha(x) for x in sorted((HERE/'guest').iterdir()) if x.is_file()}}
    (out/'provenance.json').write_text(json.dumps(record,indent=2)+'\n');print('Built ARM64 JIT test guests:',out)
if __name__=='__main__':main()
