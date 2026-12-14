#!/usr/bin/env python3
"""Run the JIT regression guests with JIT = No and JIT = Yes and compare.
SPDX-License-Identifier: GPL-2.0-or-later

A test passes when both runs report PASS and print the same values.
"""
import argparse,os,re,subprocess,sys,tempfile
from pathlib import Path
HERE=Path(__file__).resolve().parent
TESTS=[('cachestate','CACHEST'),('rtetrace','RTETRACE'),('stop','STOP')]

def run(binary,rom,prg,jit,timeout):
    with tempfile.TemporaryDirectory() as t:
        work=Path(t);program=work/'CHECK.PRG';program.write_bytes(bytes.fromhex(prg.read_text()))
        config=work/'config'
        config.write_text(f'[GLOBAL]\nFastRAM = 64\nEmuTOS = {rom}\nBootstrap = {program}\nTOS =\nFloppy =\n'
            f'[JIT]\nJIT = {"Yes" if jit else "No"}\nJITFPU = No\nJITCacheSize = 8192\nJITInline = No\n'
            '[ETH0]\nType = none\n[STARTUP]\nGrabMouse = No\n[AUDIO]\nEnabled = No\n')
        env={k:v for k,v in os.environ.items() if not k.startswith(('ARANYM_','SDL_'))}
        env.update(SDL_VIDEODRIVER='dummy',SDL_AUDIODRIVER='dummy',HOME=str(work))
        try:
            p=subprocess.run([str(binary),'-c',str(config)],cwd=work,env=env,timeout=timeout,
                             stdout=subprocess.PIPE,stderr=subprocess.STDOUT)
            text,code=p.stdout.decode(errors='replace'),p.returncode
        except subprocess.TimeoutExpired as e:
            text,code=(e.stdout or b'').decode(errors='replace'),'timeout'
    lines=[l.strip() for l in text.splitlines() if l.startswith('JITCHK')]
    values=[l for l in lines if '=' in l]
    verdict=next((l.split()[-1] for l in lines if l.endswith(('PASS','FAIL'))),'no result')
    return {'exit':code,'verdict':verdict,'values':values,'log':text}

def main():
    p=argparse.ArgumentParser(description=__doc__)
    p.add_argument('--emulator',required=True,type=Path)
    p.add_argument('--firmware',required=True,type=Path)
    p.add_argument('--fixtures',type=Path,default=HERE/'fixtures')
    p.add_argument('--timeout',type=int,default=60)
    a=p.parse_args()
    binary=a.emulator.resolve(strict=True);rom=a.firmware.resolve(strict=True)
    failed=0
    for name,prg in TESTS:
        r={jit:run(binary,rom,a.fixtures/(prg+'.hex'),jit,a.timeout) for jit in (False,True)}
        for jit in (False,True):
            x=r[jit]
            print(f"{name:10} {'jit' if jit else 'interpreter':11} {x['verdict']:9} exit={x['exit']}  "+
                  '  '.join(v.split(None,2)[2] for v in x['values']),flush=True)
        same=r[False]['values']==r[True]['values']
        ok=same and all(r[j]['verdict']=='PASS' and r[j]['exit']==0 for j in r)
        print(f"{name:10} {'RESULT':11} {'PASS' if ok else 'FAIL'}"+('' if same else ' (interpreter and JIT differ)'),flush=True)
        if not ok:
            failed+=1
            for jit in r:
                if r[jit]['verdict']!='PASS': print('\n'.join(r[jit]['log'].splitlines()[-15:]))
    sys.exit(1 if failed else 0)

if __name__=='__main__':main()
