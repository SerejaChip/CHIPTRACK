#!/usr/bin/env python3
"""Reproduce the three owner-supplied factory sounds; no hardware or Flash I/O."""
from pathlib import Path
import sys
sys.path.insert(0,str(Path(__file__).resolve().parent))
import presets
root=Path(__file__).resolve().parents[2]
def pack(data):
 out=bytearray();at=0
 while at<len(data):
  run=1
  while at+run<len(data) and run<130 and data[at+run]==data[at]:run+=1
  if run>=3:out.extend((128+run-3,data[at]));at+=run
  else:
   start=at;at+=run
   while at<len(data) and at-start<128:
    if data[at:at+3]==data[at:at+1]*3:break
    at+=1
   out.append(at-start-1);out.extend(data[start:at])
 return out
names=['LEAD 9 ARPO','LEAD 10 GALAXY','LEAD 11 PWM'];data=bytearray();entries=[]
for n,name in enumerate(names):
 raw=presets.encode(presets.load(root/f'user-library/device-leads-20261125/lead-{n+9}.ctp'))
 b=pack(raw);entries.append((81+n,name,len(data),len(b)));data.extend(b)
text='/* Owner-created presets, extracted losslessly from verified FM1 backup. */\nstatic const uint8_t device_lead_bytes[] CT_DATA={\n'
text+=''.join(','.join(map(str,data[i:i+24]))+',\n' for i in range(0,len(data),24))
text+='};\nstatic const struct {uint8_t source;const char *name;unsigned offset,size;} device_leads[] CT_DATA={\n'
text+=''.join('{%u,"%s",%u,%u},\n'%e for e in entries)+'};\n'
path=root/'app/chip/device_leads.inc'
if '--check' in sys.argv:
 assert path.read_text()==text,'Generated factory sounds differ'
 print('PASS: exact reproducible factory sound bytes')
else:path.write_text(text)
