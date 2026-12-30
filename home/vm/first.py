# first start: goes through the guide, so that the other scripts find a system that is set up
from vm import *
v=VM(); time.sleep(16); v.shot('w0'); first(v); v.shot('w1'); v.sh('sync'); time.sleep(6); v.mem('after the first start'); v.p.terminate()
