#!/usr/bin/env python3
"""Compile captured user recipes, preserving native fields. No demo instruments.
Source MIDI/RAW noise and glyph data remain lossless in USER-LSDJ.ctrecipes.
Original captures remain unchanged; explicit playback corrections are below.
"""
from pathlib import Path
import json,sys,re,ctypes as C
ROOT=Path(__file__).resolve().parents[3];sys.path.insert(0,str(ROOT/'tools/chip'))
import presets as p
bank=json.loads((ROOT/'user-library/USER-LSDJ.ctrecipes').read_text())
groups={'LEAD':0,'PLUCK':1,'ARP':2,'BASS':3,'DRUMS':4,'NOISE FX':5}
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
def cmd(s,tablemap):
 if not s:return 0,0
 if s[0]=='O':return ord('O'),{'LR':3,'L ':1,' R':2,'--':0}.get(s[1:],0)
 value=int(s[1:],16)
 if s[0]=='A':value=tablemap.get(value,value)
 return ord(s[0]),value
def build(e):
 e=dict(e)
 # Multiple captures of one object are versions, not separate live objects.
 # Use the last timestamped capture while retaining every version in source JSON.
 for kind in ('tables','phrases','chains','instruments','synths'):
  versions={}
  for obj in sorted(e[kind],key=lambda obj:obj.get('source','').rsplit('/',1)[-1]):versions[obj['id']]=obj
  e[kind]=list(versions.values())
 if e['missing_dependencies']:return None
 b=p.Preset();b.name=e['name'].upper()[:12].encode('ascii');b.components=15;b.instrument_count=len(e['instruments']);b.phrase_count=len(e['phrases']);b.chain_length=len(e['phrases']);b.table_count=max(1,len(e['tables']))
 if not b.phrase_count:b.components=7;b.chain_length=0
 imap={i['id']:n for n,i in enumerate(e['instruments'])};tmap={t['id']:n for n,t in enumerate(e['tables'])};pmap={i['id']:n for n,i in enumerate(e['phrases'])}
 roots=[s['note'] for phrase in e['phrases'] for s in phrase['steps'] if type(s['note']) is int and s['note']<=127];b.root=roots[0] if roots else 60
 for n,src in enumerate(e['instruments']):
  fields={f['key']:f['value'] for f in src['fields']};typ=fields['TYPE'];i=p.encode_instrument(dict(name=fields.get('NAME',e['name'].upper())[:12],category=groups[e['group']],type={'PULSE':0,'WAVE':1,'NOISE':2}[typ]));native=b.lsdj_instrument[n]
  native.profile=1 if src['profile']=='legacy' else 2;native.env[:]=[255]*6;native.output=3;native.length=255;native.transpose=1;native.volume=3;native.speed=4;native.sweep=255
  env=fields.get('ENV.',fields.get('ENVELOPE','00')).replace('/','')
  for k,c in enumerate(env):native.env[k]=255 if c=='-' else int(c,16)
  native.duty=next((f['pulse_duty'] for f in src['fields'] if f['key']=='WAVE' and 'pulse_duty' in f),None) or 0
  if typ!='PULSE':native.duty=int(fields.get('SHAPE',fields.get('WAVE','00')),16)
  i.duty=native.duty&3;i.volume=native.env[0] if native.env[0]<16 else 0
  if typ=='NOISE':i.noise_nr43=(~native.duty)&255;i.noise_nr42=(native.env[0]<<4)|(native.env[1] if native.env[1]<16 else 0)
  for label,key in [('SWEEP','sweep'),('PU2 TSP.','pu2_tsp'),('PU2 TUNE','pu2_tsp'),('FINETUNE','finetune'),('PU FINE','finetune'),('CMD/RATE','cmd_rate'),('SYNTH','synth'),('REPEAT','repeat')]:
   if label in fields:setattr(native,key,int(fields[label],16))
  if re.fullmatch('[0-9A-F]+',fields.get('LENGTH','')):native.length=int(fields['LENGTH'],16)
  if re.fullmatch('[0-9A-F]+',fields.get('SPEED','')):native.speed=int(fields['SPEED'],16)
  native.pitch=1 if fields.get('PITCH','').startswith(('FAST','SAFE')) else 0
  native.vibrato=1 if fields.get('VIB.TYPE','').startswith('HF') else 0
  native.play={'ONCE':0,'LOOP':1,'PINGPONG':2,'MANUAL':3}.get(fields.get('PLAY'),0)
  native.volume=int(fields.get('VOLUME','3').split('/')[0],16)
  output=fields.get('OUTPUT',fields.get('VOLUME','3/LR').partition('/')[2]);native.output=(1 if 'L' in output else 0)|(2 if 'R' in output else 0)
  table=fields.get('TABLE','OFF');native.table_mode=2 if not table.startswith('OFF') and fields.get('AUTOMATE')=='ON' else 1
  b.table_ref[n]=tmap[int(table.split()[-1],16)] if not table.startswith('OFF') else 255
  i.table_speed=1 # Native TABLE period is explicit; G is folded below.
  b.instrument[n]=i
  synth=next((y for y in e['synths'] if y['id']==native.synth),None)
  if synth:
   y=b.lsdj_synth[n];y.enabled=1;y.signal=1 if e['name']=='KICK wav HARDSTYLE' else 2;y.cutoff[:]=[255,255];y.limit[:]=[15,15]
   seen={}
   for f in synth['fields']:
    key,val=f['key'],f['value']
    if key=='FILTER':y.filter={'LOWP':0,'HIGHP':1,'BANDP':2,'ALLP':3}[val]
    elif key=='DIST':y.dist={'CLIP':0,'WRAP':1,'FOLD':2}[val]
    elif key=='PHASE' and not re.fullmatch('[0-9A-F ]+',val):y.phase_mode={'NORMAL':0,'RESYNC':1,'RESYN2':2,'PINCH':3,'WARP':4}[val]
    elif key in ('VOLUME','CUTOFF','Q','VSHIFT','LIMIT','PHASE'):
     values=[int(x,16) for x in val.split()];dest=getattr(y,key.lower())
     if len(values)==2:dest[:]=values
     else:pos=seen.get(key,0);dest[min(pos,1)]=values[0];seen[key]=pos+1
 for n,src in enumerate(e['tables']):
  t=b.lsdj_table[n];t.enabled=1
  for r,step in enumerate(src['rows']):
   t.row[r].vol=step['vol'];t.row[r].tsp=step['tsp']
   for c in range(2):
    command=step[f'cmd{c+1}']
    # Owner correction 2026-11-21: include row 0 on every chord-table cycle.
    # Preserve the photographed recipe; this is an explicit playback override.
    if e['name'] in ('ARP 13 CHRD minor','ARP 14 CHRD major') and command=='H01':command='H00'
    t.row[r].command[c],t.row[r].value[c]=cmd(command,tmap)
 for f,src in enumerate(e['phrases']):
  for r,step in enumerate(src['steps']):
   note=step['note'];note=255 if note is None else 254 if note=='off' else int(note['noise_raw'],16) if isinstance(note,dict) else note
   instrument=imap.get(step['effective_instrument'],0)
   if type(step['note']) is int and b.instrument[instrument].type==2 and b.lsdj_instrument[instrument].profile==2:
    # Modern NOISE uses its own 120-position pitch scale, not MIDI.
    # Named 7-bit pitches advance D/F/G#/C in four steps per octave.
    label=step['note_text'].strip();pc=label[:-1].strip();octave=int(label[-1],16)
    special={'C 5':115,'F 5':116,'C 6':117,'C 7':118,'C 8':119}
    note=special.get(label,60+4*(octave+9)+{'D':0,'F':1,'G#':2,'C':-1}[pc])
    if not 60<=note<120:raise ValueError('Unsupported modern noise pitch '+label)
   fx,val=cmd(step['cmd'],tmap);b.phrase[f][r]=p.Step(note,imap.get(step['effective_instrument'],0),fx,val,0)
  b.chain[f]=p.Link(f,0)
 if e['chains']:
  links=[s for s in e['chains'][0]['steps'] if s['phrase'] is not None];b.chain_length=len(links);b.components|=16
  for n,l in enumerate(links):b.chain[n]=p.Link(pmap[l['phrase']],l['transpose'] if l['transpose']<128 else l['transpose']-256)
 # Fold the only used fixed groove into a table period, never emit G.
 for t in range(b.table_count):
  for row in b.lsdj_table[t].row:
   for col in range(2):
    if row.command[col]==ord('G'):
     if row.value[col]!=0:raise ValueError('Nonuniform groove needs explicit conversion')
     b.instrument[t].table_speed=6;row.command[col]=row.value[col]=0
 # NOISE target is 3.8.7. Preserve the modern recipe's initial period at its
 # recorded root, then allow the old octave/SHAPE/S rules when played elsewhere.
 periods=[int(x,16) for x in re.findall(r'0x[0-9a-f]+',(ROOT/'app/chip/noise_notes.inc').read_text())]
 for n in range(b.instrument_count):
  native=b.lsdj_instrument[n]
  if b.instrument[n].type!=2 or native.profile!=2:continue
  notes=[step.note for f in range(b.phrase_count) for step in b.phrase[f] if step.instrument==n and step.note<254]
  original=notes[0] if notes else 60
  shape=(periods[original%60]|(8 if original>=60 else 0))^255
  if len(set(notes))>1 or shape>>4<2:raise ValueError('NOISE recipe requires explicit pitch conversion: '+e['name'])
  native.duty=(((shape>>4)-2)&15)<<4 | (shape&15)
  native.profile=1
  level=native.env[0] if native.env[0]<16 else 15
  # Native modern speed converted to the closest 64 Hz hardware pace.
  speed=native.env[1] if native.env[1]<16 else 0
  curve=[0,1,2,3,4,6,8,11,15,20,27,36,48,64,86,115]
  pace=min(7,max(1,round(curve[speed]*64/360))) if speed else 0
  rising=native.env[2]<16 and native.env[2]>level
  native.env[:]=[level,pace|(8 if rising else 0),255,255,255,255]
  b.instrument[n].noise_nr43=shape^255;b.instrument[n].noise_nr42=(level<<4)|native.env[1]
  for f in range(b.phrase_count):
   for step in b.phrase[f]:
    if step.instrument==n and step.note<254:step.note=60
  b.root=60
 # Drum one-shots are a one-note wrapper. Native instrument/TABLE retains the sound.
 if e['group']=='DRUMS' and b.phrase_count:
  hit=next((p.Step.from_buffer_copy(bytes(step)) for f in range(b.phrase_count) for step in b.phrase[f] if step.note<254),None)
  if hit is not None:
   b.phrase_count=b.chain_length=1;b.chain[0]=p.Link(0,0)
   for r in range(16):b.phrase[0][r]=p.Step(255,0,0,0,0)
   b.phrase[0][1]=hit
 if e['group']=='BASS':
  b.phrase_count=b.chain_length=1;b.chain[0]=p.Link(0,0);b.root=48
  for f in range(16):
   for r in range(16):b.phrase[f][r]=p.Step(48 if f==0 and r==0 else 255,0 if f==0 and r==0 else 255,0,0,0)
  for n in range(b.instrument_count):b.instrument[n].motif_enabled=0
 # Owner r39: LEAD 2 is one sustained note. Keep its visible duty table.
 if e['name']=='LEAD 2':
  b.phrase_count=b.chain_length=1;b.chain[0]=p.Link(0,0)
  for r in range(16):b.phrase[0][r]=p.Step(60 if r==0 else 255,0 if r==0 else 255,0,0,0)
 # LEAD 1 decays once. Remove actual R retriggers, including the second column.
 if e['name']=='LEAD 1 Vibrato':
  for row in b.lsdj_table[0].row:
   for col in range(2):
    if row.command[col]==ord('R'):row.command[col]=row.value[col]=0
  b.lsdj_instrument[0].profile|=0xc0
  b.instrument[0].attack=0;b.instrument[0].decay=32;b.instrument[0].sustain=0;b.instrument[0].release=24
 # Both held leads repeat through visible TABLE commands only. PULSE LR's
 # envelope stages join its pan sequence; H00 returns after the final stage.
 if e['name']=='LEAD 6 PULSE LR':
  for row,value in ((0,0x98),(3,0x96),(7,0x2f),(12,0x90)):
   b.lsdj_table[0].row[row].command[0]=ord('E');b.lsdj_table[0].row[row].value[0]=value
  for col in range(2):b.lsdj_table[0].row[13].command[col]=ord('H');b.lsdj_table[0].row[13].value[col]=0
  b.phrase_count=b.chain_length=1;b.chain[0]=p.Link(0,0)
  for r in range(16):b.phrase[0][r]=p.Step(60 if r==0 else 255,0 if r==0 else 255,0,0,0)
 first=next((step.note for f in range(b.phrase_count) for step in b.phrase[f] if step.note<128),None)
 if first is not None:b.root=first
 p.decode(bytes(b)) # Validate the same schema used by host transfers.
 return pack(bytes(b))
blob=bytearray();entries=[];report=[]
for e in bank['presets']:
 retired=e['group']=='PLUCK' or 'KLYA TREMOLO' in e['name'].upper() or 'NA GAMEBOY' in e['name'].upper()
 raw=None if retired else build(e);entries.append((len(blob),len(raw or b''),groups[e['group']],'' if retired else e['name'].upper()+(' (LOW REG)' if e['name'].upper()=='KICK 1 BASE' else '')));blob+=raw or b''
 report.append({'id':e['id'],'name':e['name'],'compiled':raw is not None,'bytes':len(raw or b''),'missing':e['missing_dependencies'],'audio':'native_partial_reference_unverified'})
lines=['/* Generated from user screenshots by tools/chip/recipes/compile_bank.py. */','static const uint8_t user_bytes[]={']
lines+=[' '+','.join(str(x) for x in blob[n:n+24])+',' for n in range(0,len(blob),24)];lines+=['};','static const struct {unsigned offset,size;uint8_t category;const char *name;} user_entries[]={']
lines += [' {%u,%u,%u,%s},'%(off,size,cat,json.dumps(name)) for off,size,cat,name in entries];lines+=['};']
(ROOT/'app/chip/user_bank.inc').write_text('\n'.join(lines)+'\n');(ROOT/'user-library/transcribed/import-report.json').write_text(json.dumps(report,ensure_ascii=False,indent=2)+'\n');print(len(entries),'entries',len(blob),'compressed bytes')
