"""Cross-check the isolated 1x1-mip experiment on the two untextured body controls."""
from pathlib import Path
from array import array
import sys

def differences(a,b):
    if len(a)!=3840*2160 or len(a)!=len(b):
        raise ValueError("wrong dimensions")
    return {i for i,(x,y) in enumerate(zip(a,b)) if x!=y}

def read(folder,mode):
    return array('I',(folder/('rifle-'+mode+'.bin')).read_bytes())

before,after=map(Path,sys.argv[1:3])
a,b=read(before,'sharp2'),read(before,'panel2')
c,d=read(after,'sharp2'),read(after,'panel2')
def outside(points):
    return {i for i in points if not (2245<=i%3840<=2650 and 1094<=i//3840<=1652)}
original=outside(differences(a,b))
if not (len(original)==8 and all((a[i]&255)-(b[i]&255)==1 and a[i]>>8==b[i]>>8 for i in original)):
    raise ValueError('old control does not reproduce the blue discrepancy')
if not (differences(a,c)==differences(b,d)==original and not outside(differences(c,d))):
    raise ValueError('mip substitution did not isolate the same pixels')
print('PASS only the same eight pixels changed in each control and they now agree')
