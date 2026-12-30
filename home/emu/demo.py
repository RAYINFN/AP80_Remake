exec(open('/home/claude/emu/lib.py').read())
shot('1_welcome'); first(); shot('2_home'); time.sleep(4); tap(90,140,2); shot('3_songs'); tap(180,215,2.5); tap(120,440,1.5); shot('4_playing'); path([(180,60),(180,430)],w=1); tap(40,67,1.2)
tap(270,330,1.2); shot('5_settings'); tap(180,223,1.2); shot('6_sound'); tap(40,67,1); tap(40,67,1); path([(180,3),(180,330)],w=1); shot('7_centre'); tap(180,430,1)
key(116); time.sleep(2); key(116); time.sleep(1.5); shot('8_lock'); print('crashes:',crashed())
