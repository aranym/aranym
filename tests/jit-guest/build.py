#!/usr/bin/env python3
"""Assemble the JIT regression guests (jitchk.S) into TOS programs,
stored as hex text in fixtures/ like the tests/arm64-guest ones.
SPDX-License-Identifier: GPL-2.0-or-later

Needs GNU binutils for m68k (Debian/Ubuntu: binutils-m68k-linux-gnu).
"""
import argparse,struct,subprocess,tempfile
from pathlib import Path
HERE=Path(__file__).resolve().parent
TESTS={1:'CACHEST',2:'RTETRACE',3:'STOP',4:'JITFPU'}

def main():
    p=argparse.ArgumentParser(description=__doc__)
    p.add_argument('--out-dir',type=Path,default=HERE/'fixtures')
    p.add_argument('--prefix',default='m68k-linux-gnu-')
    a=p.parse_args();out=a.out_dir.resolve();out.mkdir(parents=True,exist_ok=True)
    for number,name in TESTS.items():
        with tempfile.TemporaryDirectory() as t:
            obj=Path(t)/'jitchk.o';raw=Path(t)/'jitchk.bin'
            subprocess.run([a.prefix+'as','-m68040','--defsym','TEST=%d'%number,
                            str(HERE/'jitchk.S'),'-o',str(obj)],check=True)
            relocs=subprocess.run([a.prefix+'readelf','-r',str(obj)],check=True,capture_output=True,text=True).stdout
            if 'R_68K' in relocs: raise SystemExit('jitchk.S must be position independent:\n'+relocs)
            subprocess.run([a.prefix+'objcopy','-O','binary','-j','.text',str(obj),str(raw)],check=True)
            text=raw.read_bytes()
        if len(text)&1: text+=b'\0'
        # PRG header: magic, text, data, bss, symbols, reserved, flags, absflag
        header=struct.pack('>HIIIIIIH',0x601a,len(text),0,0,0,0,0,0)
        prg=header+text+struct.pack('>I',0)	# empty relocation table
        (out/(name+'.hex')).write_text(prg.hex()+'\n')
        print('built',out/(name+'.hex'),len(prg),'bytes')

if __name__=='__main__':main()
