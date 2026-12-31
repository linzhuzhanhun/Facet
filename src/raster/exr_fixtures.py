import sys
from pathlib import Path
if sys.argv[1]:
    sys.path.insert(0, sys.argv[1])
import OpenEXR as e
import numpy as np

win = (np.array([-2,5],dtype='i'), np.array([5,12],dtype='i'))
header = {'dataWindow':win, 'displayWindow':win}
channels = {k:np.full((8,8),v,dtype=t) for k,t,v in zip('RGBA','efef',[4,-1,.5,.25])}
channels['R'][0,1:4] = [np.nan,np.inf,-np.inf]
channels['B'][-1,-1] = 8
e.File(header,channels).write('偏移 40.exr')
e.File({'compression':e.ZIPS_COMPRESSION},{'Y':channels['G']}).write('gray.exr')
e.File({'compression':e.RLE_COMPRESSION},{k:a for k,a in channels.items() if k!='A'}).write('rgb.exr')
e.File({'compression':e.NO_COMPRESSION},{'Y':np.full((8,8),np.nan,dtype='e')}).write('nan.exr')
e.File({}, {'Z':channels['R']}).write('depth.exr')
e.File({}, {'Y':np.ones((8,8),dtype='uint32')}).write('uint.exr')
e.File({'displayWindow':win},channels).write('other.exr')
Path('short.exr').write_bytes(Path('偏移 40.exr').read_bytes()[:-12])
window = (np.array([0,0],dtype='i'),np.array([7,7],dtype='i'))
e.File({'dataWindow':window,'displayWindow':window},
       {'Y':e.Channel(np.ones((4,4),dtype='e'),2,2)}).write('sub.exr')
e.File({'compression':e.PIZ_COMPRESSION}, channels).write('piz.exr')
