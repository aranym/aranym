#!/usr/bin/env python3
"""Run the DSP guest test (fixtures/DSP.hex) with the JIT off and, if the
emulator has one, on.
SPDX-License-Identifier: GPL-2.0-or-later
"""
import argparse,hashlib,json,os,subprocess,sys,tempfile,time
from pathlib import Path
HERE=Path(__file__).resolve().parent

def digest(path):return hashlib.sha256(path.read_bytes()).hexdigest()

def run(binary,rom,body,jit,log):
    """Returns (exit status, lines, host seconds between the two DSP-TICK lines)."""
    with tempfile.TemporaryDirectory(prefix='aranym-dsp-') as temporary:
        work=Path(temporary);program=work/'DSP.PRG';program.write_bytes(body)
        config=work/'config'
        config.write_text(f'[GLOBAL]\nFastRAM = 64\nEmuTOS = {rom}\nBootstrap = {program}\nTOS =\nFloppy =\n'
            f'[JIT]\nJIT = {"Yes" if jit else "No"}\nJITFPU = No\nJITCacheSize = 8192\nJITInline = No\n'
            '[ETH0]\nType = none\n[STARTUP]\nGrabMouse = No\n[AUDIO]\nEnabled = No\n')
        env={k:v for k,v in os.environ.items() if not k.startswith(('ARANYM_','SDL_'))}
        env.update(SDL_VIDEODRIVER='dummy',SDL_AUDIODRIVER='dummy',HOME=str(work))
        process=subprocess.Popen([str(binary),'-c',str(config)],cwd=work,env=env,
                                 stdout=subprocess.PIPE,stderr=subprocess.STDOUT)
        lines=[];begin=end=None;deadline=time.monotonic()+90
        os.set_blocking(process.stdout.fileno(),False)
        pending=b''
        while True:
            chunk=process.stdout.read()
            now=time.monotonic()
            if chunk:
                pending+=chunk
                while b'\n' in pending:
                    raw,pending=pending.split(b'\n',1)
                    line=raw.decode(errors='replace').rstrip('\r')
                    lines.append(line)
                    if line=='DSP-TICK BEGIN':begin=now
                    if line=='DSP-TICK END':end=now
            elif process.poll() is not None:break
            elif now>deadline:
                process.kill();lines.append('*** timed out');break
            else:time.sleep(0.002)
        status=process.wait()
        log.write_text('\n'.join(lines)+'\n')
        return status,lines,(end-begin if begin and end else None)

def main():
    p=argparse.ArgumentParser(description=__doc__)
    p.add_argument('--emulator',required=True,type=Path)
    p.add_argument('--firmware',required=True,type=Path)
    p.add_argument('--output',required=True,type=Path)
    p.add_argument('--no-jit',action='store_true',help='the emulator was built without a JIT compiler')
    a=p.parse_args()
    binary=a.emulator.resolve(strict=True);rom=a.firmware.resolve(strict=True)
    out=a.output.resolve();out.mkdir(parents=True,exist_ok=True)
    pins=json.loads((HERE/'fixtures/provenance.json').read_text())
    for name,expected in pins['source_sha256'].items():
        if digest(HERE/name)!=expected:raise RuntimeError('guest source changed: '+name)
    body=bytes.fromhex((HERE/'fixtures/DSP.hex').read_text())
    if hashlib.sha256(body).hexdigest()!=pins['guest_sha256']['DSP.PRG']:raise RuntimeError('guest binary changed')
    report={'binary_sha256':digest(binary),'firmware_sha256':digest(rom),'profiles':[],'passed':False}
    failed=False
    try:
        for jit in ((False,) if a.no_jit else (False,True)):
            name='jit' if jit else 'interpreter'
            status,lines,seconds=run(binary,rom,body,jit,out/(name+'.txt'))
            values={}
            for line in lines:
                key,_,value=line.rpartition(' ')
                if key.startswith('DSP-') and len(value)==8:values.setdefault(key,[]).append(int(value,16))
            record={'name':name,'exit':status,'values':values,'tick_seconds':seconds}
            # 400 ticks of the 200 Hz timer are 2 s; the host may be busy
            record['passed']=(status==0 and 'DSP GUEST PASS' in lines and
                              values.get('DSP-RESULT')==[0] and seconds is not None and 1.8<=seconds<=2.4)
            report['profiles'].append(record)
            print(name,'PASS' if record['passed'] else 'FAIL',
                  'timer-a=%s tick=%s' % (values.get('DSP-TIMERA'),None if seconds is None else round(seconds,3)),flush=True)
            if not record['passed']:
                failed=True;print('\n'.join(lines[-30:]),flush=True)
        report['passed']=not failed
    finally:(out/'dsp-guest.json').write_text(json.dumps(report,indent=2)+'\n')
    return 1 if failed else 0
if __name__=='__main__':sys.exit(main())
