#!/usr/bin/env python3
"""CHIPTRACK .ctpreset JSON / .ctb binary / USB MIDI tool. Python 3.9+.
Only MIDI needs optional mido + python-rtmidi. File operations use stdlib only.
"""
import argparse, copy, ctypes as C, json, math, struct, time, wave, zlib
from pathlib import Path
U=C.c_uint8; I=C.c_int8
class Step(C.Structure): _fields_=[(n,U) for n in ('note','instrument','fx','value','gate')]
class Link(C.Structure): _fields_=[('phrase',U),('transpose',I)]
class Table(C.Structure): _fields_=[('pitch',I)]+[(n,U) for n in ('volume','shape','noise_op','noise_value')]
class Motif(C.Structure): _fields_=[('offset',I)]+[(n,U) for n in ('gate','fx','value')]
FIELDS='type duty volume attack decay sustain release pan noise7 table_length table_speed table_loop wave_index category noise_nr43 noise_nr42 noise_length noise_filter sample_slot motif_enabled motif_length motif_ticks'.split()
class Instrument(C.Structure):
    _fields_=[(n,U) for n in FIELDS]+[('name',C.c_char*12),('table',Table*16),('wave',(U*32)*4),('motif',Motif*16)]
class Sample(C.Structure):
    _fields_=[(n,U) for n in ('frames_lo','frames_hi','rate_lo','rate_hi','root','loop')]+[('data',U*1024)]
class LsdjInstrument(C.Structure):
    _fields_=[('profile',U),('env',U*6)]+[(n,U) for n in 'duty output length sweep pitch vibrato transpose pu2_tsp finetune cmd_rate table_mode synth play repeat speed volume'.split()]+[(n,U*2) for n in ('kit','offset','kit_length','loop')]+[('clip',U)]
class LsdjTableRow(C.Structure): _fields_=[('vol',U),('tsp',U),('command',U*2),('value',U*2)]
class LsdjTable(C.Structure): _fields_=[('enabled',U),('row',LsdjTableRow*16)]
class LsdjSynth(C.Structure):
    _fields_=[(n,U) for n in ('enabled','signal','filter','dist','phase_mode')]+[(n,U*2) for n in ('volume','cutoff','q','vshift','limit','phase')]
def native_dict(obj):
    if isinstance(obj,C.Array):return [native_dict(v) for v in obj]
    if isinstance(obj,C.Structure):return {k:native_dict(getattr(obj,k)) for k,_ in obj._fields_}
    return obj
def native_fill(obj,values):
    if isinstance(obj,C.Array):
        if len(values)!=len(obj):raise ValueError('Native array size')
        for n,v in enumerate(values):
            if isinstance(obj[n],(C.Array,C.Structure)):native_fill(obj[n],v)
            else:obj[n]=integer(v,0,255)
    else:
        if set(values)!={k for k,_ in obj._fields_}:raise ValueError('Native fields')
        for k,v in values.items():
            if isinstance(getattr(obj,k),(C.Array,C.Structure)):native_fill(getattr(obj,k),v)
            else:setattr(obj,k,integer(v,0,255))
class Preset(C.Structure):
    _fields_=[(n,U) for n in ('components','root','instrument_count','phrase_count','chain_length','sample_count','source_phrase','source_chain')]+[('name',C.c_char*12),('instrument',Instrument*8),('phrase',(Step*16)*16),('chain',Link*16),('sample',Sample*4),('table_ref',U*8),('lsdj_instrument',LsdjInstrument*8),('lsdj_table',LsdjTable*8),('lsdj_synth',LsdjSynth*8),('table_count',U),('name_tail',C.c_char*20),('event_format',U)]
assert (C.sizeof(Instrument),C.sizeof(Sample),C.sizeof(Preset))==(306,1030,9098)
TYPES=['pulse','wave','noise','sample']; GROUPS=['Lead','Pluck','Arp','Bass','Drums','FX']
MAXIMUM=dict(zip(FIELDS,[3,3,15,100,100,15,100,15,1,16,24,1,3,5,255,255,64,2,3,1,16,24]))
MINIMUM={'table_length':1,'table_speed':1,'motif_length':1,'motif_ticks':1}
def integer(n,lo,hi):
    if type(n) is not int or not lo<=n<=hi: raise ValueError(f'Expected integer {lo}..{hi}, got {n!r}')
    return n
def name(n,limit=12):
    b=n.encode('ascii')
    if len(b)>limit or any(c<32 or c>126 for c in b): raise ValueError(f'Name must contain at most {limit} printable ASCII characters')
    return b
COMMANDS='ABCDE FHKLMOPRSTVWZ'.replace(' ','')
def command(row):
    if 'cmd' not in row:return integer(row.get('fx',0),0,5),integer(row.get('value',0),0,255)
    if 'fx' in row or 'value' in row:raise ValueError('Use cmd or legacy fx/value, not both')
    c=row['cmd']
    if not isinstance(c,str) or len(c)!=3 or c[0] not in COMMANDS+'-' or any(x not in '0123456789ABCDEF' for x in c[1:]):raise ValueError('CMD must be a letter and two uppercase hex digits')
    return (0 if c[0]=='-' else ord(c[0])),int(c[1:],16)
def command_json(fx,value):return {'cmd':f'{chr(fx)}{value:02X}'} if fx>=65 else {'fx':fx,'value':value}
def has_commands(d):
    if isinstance(d,dict):return 'cmd' in d or any(has_commands(v) for v in d.values())
    if isinstance(d,list):return any(has_commands(v) for v in d)
    return False
def default_instrument(label='INIT PULSE'):
    return dict(name=label,type='pulse',category='Lead',duty=2,volume=11,attack=1,decay=14,sustain=9,release=8,pan=7,
                table_length=1,table_speed=3,table_loop=1,noise_nr43=0x32,noise_nr42=0xf2,motif_length=16,motif_ticks=6)
def encode_instrument(d):
    d={**default_instrument(),**d}; i=Instrument()
    d['type']=TYPES.index(d['type']) if isinstance(d['type'],str) else d['type']
    d['category']=GROUPS.index(d['category']) if isinstance(d['category'],str) else d['category']
    for f in FIELDS: setattr(i,f,integer(d.get(f,0),MINIMUM.get(f,0),MAXIMUM[f]))
    i.name=name(d['name'])
    rows=d.get('table',[])
    if len(rows)>16: raise ValueError('At most 16 table rows')
    for n in range(16):
        r=rows[n] if n<len(rows) else {};i.table[n]=Table(integer(r.get('pitch',0),-48,48),integer(r.get('volume',15),0,15),integer(r.get('shape',0),0,3),integer(r.get('noise_op',0),0,3),integer(r.get('noise_value',0),0,255))
    waves=d.get('wave',[[n if n<16 else 31-n for n in range(32)] for _ in range(4)])
    if len(waves)!=4 or any(len(w)!=32 for w in waves): raise ValueError('wave must have four 32-point arrays')
    for w in range(4):
        for n in range(32):i.wave[w][n]=integer(waves[w][n],0,15)
    rows=d.get('motif',[])
    if len(rows)>16:raise ValueError('At most 16 motif rows')
    for n in range(16):
        r=rows[n] if n<len(rows) else {};offset=r.get('offset')
        offset=-128 if offset is None else -127 if offset=='off' else integer(offset,-48,48)
        fx,value=command(r);i.motif[n]=Motif(offset,integer(r.get('gate',0 if 'cmd' in r else 12),0,16),fx,value)
    return i
def decode_instrument(i):
    d={f:getattr(i,f) for f in FIELDS};d.update(name=bytes(i.name).decode('ascii'),type=TYPES[i.type],category=GROUPS[i.category])
    d['table']=[{f:getattr(r,f) for f,_ in Table._fields_} for r in i.table]
    d['wave']=[list(w) for w in i.wave]
    d['motif']=[dict(offset=None if r.offset==-128 else 'off' if r.offset==-127 else r.offset,gate=r.gate,**command_json(r.fx,r.value)) for r in i.motif]
    return d
def encode_sample(d):
    s=Sample();values=d.get('values',[]);size=integer(len(values),0,2048);rate=integer(d.get('rate',8000),4000,22050)
    s.frames_lo=size&255;s.frames_hi=size>>8;s.rate_lo=rate&255;s.rate_hi=rate>>8;s.root=integer(d.get('root',60),0,127);s.loop=integer(d.get('loop',0),0,1)
    for n,v in enumerate(values):s.data[n//2]|=integer(v,0,15)<<(0 if n&1 else 4)
    return s
def decode_sample(s):
    return dict(rate=s.rate_lo+(s.rate_hi<<8),root=s.root,loop=s.loop,values=[(s.data[n//2]>>(0 if n&1 else 4))&15 for n in range(s.frames_lo+(s.frames_hi<<8))])
def encode(d):
    if d.get('format')!='chiptrack-preset' or d.get('version') not in (1,2,3,4,5,6):raise ValueError('Expected chiptrack-preset version 1, 2, 3, 4, 5 or 6')
    if d['version']==1 and has_commands(d):raise ValueError('CMD needs preset version 2')
    refs=d.get('table_refs',list(range(len(d['instruments']))))
    if 'table_refs' in d and d['version']<3:raise ValueError('Shared tables need version 3')
    if len(refs)!=len(d['instruments']):raise ValueError('One table reference per instrument required')
    source_data=d
    b=Preset();b.event_format=1;b.table_count=integer(d.get('table_count',0),0,8);label=name(d['name'],32);b.name=label[:12];b.name_tail=label[12:];b.root=integer(d.get('root',60),0,127)
    instruments=d['instruments'];phrases=d.get('phrases',[]);chain=d.get('chain',[{'phrase':0,'transpose':0}] if phrases else []);samples=d.get('samples',[])
    b.instrument_count=integer(len(instruments),1,8);b.phrase_count=integer(len(phrases),0,16);b.chain_length=integer(len(chain),0,16);b.sample_count=integer(len(samples),0,4)
    b.components=integer(d.get('components',7|(8 if phrases else 0)|(16 if len(chain)>1 else 0)),1,31)
    b.source_phrase=integer(d.get('source_phrase',0),0,63);b.source_chain=integer(d.get('source_chain',0),0,127)
    if bool(b.components&8)!=bool(phrases) or (b.components&16 and (not phrases or not chain)):raise ValueError('Component flags do not match phrases/chain')
    if phrases and not chain:raise ValueError('A phrase preset needs at least one chain entry')
    for n,i in enumerate(instruments):
        b.instrument[n]=encode_instrument(i);b.table_ref[n]=255 if refs[n]==255 else integer(refs[n],0,(b.table_count or len(instruments))-1)
    for n,s in enumerate(samples):b.sample[n]=encode_sample(s)
    for f,rows in enumerate(phrases):
        if len(rows)>16:raise ValueError('At most 16 rows per phrase')
        for r in range(16):
            d=rows[r] if r<len(rows) else {};offset=d.get('offset')
            note=255 if offset is None else 254 if offset=='off' else integer(b.root+integer(offset,-127,127),0,253 if source_data.get('lsdj') else 127)
            fx,value=command(d);b.phrase[f][r]=Step(note,255 if d.get('instrument') in (255,'inherit') or (note>=254 and (source_data['version']<6 or 'instrument' not in d)) else integer(d.get('instrument',0),0,len(instruments)-1),fx,value,integer(d.get('gate',0 if 'cmd' in d else 12),0,16))
    for n,c in enumerate(chain):b.chain[n]=Link(integer(c['phrase'],0,len(phrases)-1),integer(c.get('transpose',0),-48,48))
    if 'lsdj' in source_data:
        if source_data['version']<4:raise ValueError('LSDJ workspaces need version 4')
        for k in ('instrument','table','synth'):native_fill(getattr(b,'lsdj_'+k),source_data['lsdj'][k])
        for n in range(8):
            i,t,y=b.lsdj_instrument[n],b.lsdj_table[n],b.lsdj_synth[n]
            if (i.profile & 31)>2 or (i.profile and not i.profile & 31) or (i.profile & 64 and not i.profile & 128) or t.enabled>1 or y.enabled>1:raise ValueError('Native profile')
            if any(v>15 and v!=255 for v in i.env):raise ValueError('Envelope nibble')
            if i.profile and (i.output>3 or i.pitch>3 or i.transpose>1 or i.cmd_rate>15 or i.table_mode>2 or i.synth>15 or i.play>3 or i.volume>3):raise ValueError('Native instrument range')
            if t.enabled and any(c and chr(c) not in COMMANDS for r in t.row for c in r.command):raise ValueError('Native command')
            if t.enabled and any(c==ord('A') and v>=(b.table_count or b.instrument_count) for r in t.row for c,v in zip(r.command,r.value)):raise ValueError('Missing table dependency')
            if y.enabled and (y.signal>2 or y.filter>3 or y.dist>2 or y.phase_mode>4):raise ValueError('Native synth range')
    for n in range(b.instrument_count):
        if b.instrument[n].type==3:
            source=b.lsdj_instrument[n].kit[0]
            slot=(source&3) if (source&252)==64 else b.instrument[n].sample_slot
            if (source&252)!=128 and slot>=len(samples):raise ValueError('Missing sample dependency')
    for f in range(b.phrase_count):
        for row in b.phrase[f]:
            if 127<row.note<254 and (row.instrument==255 or not b.lsdj_instrument[row.instrument].profile):raise ValueError('Extended pitch needs a native instrument')
            if row.fx==ord('A') and row.value>=(b.table_count or b.instrument_count):raise ValueError('Missing table dependency')
    return bytes(b)
def decode(raw):
    if len(raw)==7900:raw+=bytes(range(8)) # Legacy embedded tables remain independent.
    if len(raw) in (7908,9077,9097):raw+=bytes(C.sizeof(Preset)-len(raw))
    if len(raw)!=C.sizeof(Preset):raise ValueError('Wrong bundle byte length')
    b=Preset.from_buffer_copy(raw)
    if b.event_format>1:raise ValueError("Unknown event format")
    if not b.event_format:
        for phrase in b.phrase:
            for row in phrase:
                if row.note>=254:row.instrument=255
        b.event_format=1
    if not 1<=b.instrument_count<=8 or b.phrase_count>16 or b.chain_length>16 or b.sample_count>4:raise ValueError('Invalid bundle counts')
    d=dict(format='chiptrack-preset',version=6,name=(bytes(b.name)+bytes(b.name_tail)).decode('ascii'),root=b.root,components=b.components,source_phrase=b.source_phrase,source_chain=b.source_chain,
        instruments=[decode_instrument(b.instrument[n]) for n in range(b.instrument_count)],
        phrases=[[dict(offset=None if r.note==255 else 'off' if r.note==254 else r.note-b.root,instrument=r.instrument,gate=r.gate,**command_json(r.fx,r.value)) for r in b.phrase[f]] for f in range(b.phrase_count)],
        chain=[dict(phrase=b.chain[n].phrase,transpose=b.chain[n].transpose) for n in range(b.chain_length)],samples=[decode_sample(b.sample[n]) for n in range(b.sample_count)])
    d['table_refs']=[b.table_ref[n] for n in range(b.instrument_count)]
    d['table_count']=b.table_count
    d['lsdj']={k:native_dict(getattr(b,'lsdj_'+k)) for k in ('instrument','table','synth')}
    encode(d) # Full semantic validation; unused padding is not trusted or exposed.
    return d
def binary(raw):
    raw=encode(decode(raw));return b'CTP6'+struct.pack('<II',len(raw),zlib.crc32(raw))+raw
def load(path):
    data=Path(path).read_bytes()
    if data[:4] in (b'CTP1',b'CTP2',b'CTP3',b'CTP4',b'CTP5',b'CTP6'):
        if len(data)<12:raise ValueError('Truncated CTP1 header')
        size,crc=struct.unpack('<II',data[4:12]);raw=data[12:]
        if len(raw)!=size or zlib.crc32(raw)!=crc:raise ValueError('Length/CRC mismatch')
        return decode(raw)
    d=json.loads(data);encode(d);return d
def write(path,data):
    path=Path(path)
    if path.exists():raise ValueError(f'Refusing to overwrite {path}; choose a new filename/version')
    path.parent.mkdir(parents=True,exist_ok=True)
    with path.open('xb') as f:f.write(data)
def json_bytes(d):return (json.dumps(d,indent=2,ensure_ascii=False)+'\n').encode('utf-8')
def pack(command,token,slot,offset,data=b''):
    if len(data)>64:raise ValueError('MIDI chunk exceeds 64 bytes')
    body=bytearray([0x7d,0x43,0x54,1,command,token,slot,offset&127,offset>>7,len(data)])
    for pos in range(0,len(data),7):
        chunk=data[pos:pos+7];body.append(sum((v>>7)<<i for i,v in enumerate(chunk)));body.extend(v&127 for v in chunk)
    body.append((-sum(body))&127);return bytes(body)
def unpack(body):
    if len(body)<11 or body[:4]!=b'\x7dCT\x01' or any(v>127 for v in body) or sum(body)%128:raise ValueError('Bad MIDI frame')
    count=body[9]
    if count>64 or len(body)!=11+count+(count+6)//7:raise ValueError('Bad MIDI payload length')
    data=bytearray();pos=10
    while len(data)<count:
        mask=body[pos];pos+=1
        for bit in range(min(7,count-len(data))):data.append(body[pos]|(((mask>>bit)&1)<<7));pos+=1
    return body[4],body[5],body[6],body[7]+(body[8]<<7),bytes(data)
class Midi:
    def __init__(self,mido,inp,out):self.mido=mido;self.inp=inp;self.out=out;self.token=int(time.time_ns())&127
    def request(self,cmd,offset=0,data=b''):
        self.token=(self.token+1)&127;packet=pack(cmd,self.token,0,offset,data)
        for retry in range(3):
            self.out.send(self.mido.Message('sysex',data=packet));deadline=time.monotonic()+2
            while time.monotonic()<deadline:
                msg=self.inp.poll()
                if msg is None:time.sleep(.002);continue
                if msg.type!='sysex':continue
                try:c,t,s,o,p=unpack(bytes(msg.data))
                except ValueError:continue
                if (c,t,s,o)==(cmd|64,self.token,0,offset):
                    if len(p)==1:
                        if p[0]:raise RuntimeError(f'Device status {p[0]}: 1 invalid, 2 busy (stop/close dialogs), 3 incomplete')
                    return p
        raise TimeoutError('No CHIPTRACK reply; check firmware, input/output ports and stop playback')
    def read(self):
        raw=bytearray()
        while len(raw)<C.sizeof(Preset):
            p=self.request(7,len(raw))
            if len(p)!=min(64,C.sizeof(Preset)-len(raw)):raise ValueError('Unexpected read length')
            raw.extend(p)
        decode(raw);return bytes(raw)
    def send(self,raw):
        for pos in range(0,len(raw),64):self.request(8,pos,raw[pos:pos+64])
        self.request(9)
        if self.read()!=raw:raise RuntimeError('Device readback differs from sent preset')
def wav_sample(path,rate,root,start,trim):
    with wave.open(str(path),'rb') as f:
        width=f.getsampwidth();channels=f.getnchannels();source_rate=f.getframerate()
        if width not in (1,2,3,4,5) or f.getcomptype()!='NONE':raise ValueError('Use uncompressed PCM WAV, 8/16/24/32 bit')
        f.setpos(min(f.getnframes(),int(start*source_rate)));available=f.getnframes()-f.tell()
        count=int(available*rate/source_rate)
        if count>2048 and not trim:raise ValueError('More than 2048 frames: choose --start and --trim explicitly')
        count=min(count,2048);raw=f.readframes(min(available,math.ceil((count+1)*source_rate/rate)))
    decoded=[];stride=width*channels
    for at in range(0,len(raw),stride):
        values=[]
        for ch in range(channels):
            b=raw[at+ch*width:at+(ch+1)*width]
            value=b[0]-128 if width==1 else int.from_bytes(b,'little',signed=True)
            values.append(value/(128 if width==1 else 2**(width*8-1)))
        decoded.append(sum(values)/channels)
    # Area averaging when reducing rate reduces aliasing; this is intentionally 4-bit PCM.
    result=[]
    for n in range(count):
        lo=int(n*source_rate/rate);hi=max(lo+1,int((n+1)*source_rate/rate));segment=decoded[lo:min(hi,len(decoded))]
        value=sum(segment)/len(segment) if segment else 0
        result.append(max(0,min(15,round((value+1)*7.5))))
    return dict(rate=rate,root=root,loop=0,values=result)
def main():
    p=argparse.ArgumentParser(description=__doc__);sub=p.add_subparsers(dest='cmd',required=True)
    for cmd in ('encode','decode'):
        q=sub.add_parser(cmd);q.add_argument('input');q.add_argument('output')
    q=sub.add_parser('template');q.add_argument('output')
    q=sub.add_parser('wav');q.add_argument('input');q.add_argument('output');q.add_argument('--rate',type=int,default=8000);q.add_argument('--root',type=int,default=60);q.add_argument('--start',type=float,default=0);q.add_argument('--trim',action='store_true')
    sub.add_parser('ports')
    for cmd in ('send','receive'):
        q=sub.add_parser(cmd);q.add_argument('file');q.add_argument('--input-port',required=True);q.add_argument('--output-port',required=True)
    q=sub.add_parser('check-bank');q.add_argument('input')
    args=p.parse_args()
    if args.cmd in ('encode','decode'):
        d=load(args.input);write(args.output,binary(encode(d)) if args.cmd=='encode' else json_bytes(d));return
    if args.cmd=='template':write(args.output,json_bytes(dict(format='chiptrack-preset',version=1,name='MY PRESET',root=60,instruments=[default_instrument()],phrases=[],chain=[],samples=[])));return
    if args.cmd=='wav':
        integer(args.rate,4000,22050);integer(args.root,0,127)
        if args.start<0:raise ValueError('--start must be nonnegative')
        sample=wav_sample(args.input,args.rate,args.root,args.start,args.trim)
        i=default_instrument('PCM 4BIT');i.update(type='sample',sample_slot=0)
        write(args.output,json_bytes(dict(format='chiptrack-preset',version=1,name='PCM 4BIT',root=args.root,instruments=[i],samples=[sample])));return
    if args.cmd=='check-bank':
        d=json.loads(Path(args.input).read_text())
        if d.get('format')!='chiptrack-bank' or d.get('version')!=1:raise ValueError('Expected chiptrack-bank version 1')
        for item in d['presets']:encode(item)
        print(f"Valid bank: {len(d['presets'])} presets");return
    import mido
    if args.cmd=='ports':print('INPUT:',mido.get_input_names());print('OUTPUT:',mido.get_output_names());return
    with mido.open_input(args.input_port) as inp,mido.open_output(args.output_port) as out:
        device=Midi(mido,inp,out)
        if args.cmd=='send':device.send(encode(load(args.file)));print('Verified RAM preview. Use SAVE on FM-1 to choose overwrite/new version/cancel.')
        else:write(args.file,json_bytes(decode(device.read())))
if __name__=='__main__':
    try:main()
    except (ValueError,KeyError,IndexError,RuntimeError,TimeoutError,ImportError,OSError) as e:raise SystemExit(str(e))
