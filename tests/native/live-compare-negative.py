"""Negative controls on a passing device capture. No device access required."""
from pathlib import Path
import re
import runpy
import sys

audit = runpy.run_path(str(Path(__file__).with_name('live-compare-audit.py')))['audit']
source = Path(sys.argv[1]).read_text(encoding='utf-8-sig')
audit(source)
cases = [
    ('fixed=false', 'fixed=true', 'not live'),
    (r'sinkFrames=\d+', 'sinkFrames=0', 'output inactive'),
    (r'busyFrames=\d+', 'busyFrames=99999999', 'callback statistics'),
    ('errors=0', 'errors=1', 'audio error'),
    ('writes=0', 'writes=1', 'save access'),
    (r'saves=\w+/\w+', 'saves=12345678/12345679', 'profile changed'),
    ('records=2375', 'records=2374', 'incomplete input'),
    ('06431a80', 'cafebabe', 'wrong test profile'),
    (r'plays=\d+', 'plays=6', 'loading screen only'),
    (r'ticks=21\d{6} ', 'ticks=0 ', 'loading burst'),
    (r'ticks=18\d{7} ', 'ticks=0 ', 'checkpoint transition'),
    ('RD_PACE pass=1', 'RD_PACE pass=0', 'incomplete pbuffer'),
    (r'color_bins=\d+', 'color_bins=0', 'empty readback'),
    ('PASS GLES2', 'FAIL GLES2', 'FAIL GLES2'),
]
for pattern, replacement, reason in cases:
    modified = re.sub(pattern, replacement, source)
    if modified == source:
        raise AssertionError('missing test marker ' + pattern)
    try:
        audit(modified)
    except ValueError as err:
        if reason not in str(err):
            raise
    else:
        raise AssertionError('accepted corruption ' + replacement)
print('PASS rejected', len(cases), 'corruptions')

