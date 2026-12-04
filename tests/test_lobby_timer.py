import socket,struct,subprocess,time,os
import sys
P=19341
server_bin=sys.argv[1] if len(sys.argv)>1 else './build/mala_server'
p=subprocess.Popen([server_bin,str(P)],stdout=subprocess.DEVNULL,stderr=subprocess.PIPE,env={**os.environ,'MALA_TEST_GAME':'CHINESE'})
def send(s,typ,payload='',rnd=0,gid=0):
 b=payload.encode(); s.sendall(struct.pack('!7I',24+len(b),0x4D414C41,2,typ,rnd,gid,len(b))+b)
def recv(s):
 def exact(n):
  a=b''
  while len(a)<n:
   b=s.recv(n-len(a)); assert b,'closed'; a+=b
  return a
 ln,=struct.unpack('!I',exact(4)); v=exact(ln)
 magic,ver,typ,rnd,gid,length=struct.unpack('!6I',v[:24]); assert magic==0x4D414C41 and len(v[24:])==length
 return typ,rnd,gid,v[24:].decode()
def take(s,types):
 return [recv(s) for _ in types]
s1=s2=None
try:
 time.sleep(.15)
 s1=socket.create_connection(('127.0.0.1',P));s1.settimeout(3);send(s1,1)
 assert take(s1,[2,20])==[(2,0,0,'PLAYER_ID=1'),(20,0,0,'LOBBY|COUNT=1|PLAYERS=1:0')]
 s2=socket.create_connection(('127.0.0.1',P));s2.settimeout(3);send(s2,1)
 assert recv(s2)==(2,0,0,'PLAYER_ID=2')
 assert recv(s1)==(20,0,0,'LOBBY|COUNT=2|PLAYERS=1:0,2:0')
 assert recv(s2)==(20,0,0,'LOBBY|COUNT=2|PLAYERS=1:0,2:0')
 send(s1,15,'READY')
 assert recv(s1)==(15,0,0,'READY_OK')
 assert recv(s1)==(20,0,0,'LOBBY|COUNT=2|PLAYERS=1:1,2:0')
 assert recv(s2)==(20,0,0,'LOBBY|COUNT=2|PLAYERS=1:1,2:0')
 s2.close();s2=None
 assert recv(s1)==(20,0,0,'LOBBY|COUNT=1|PLAYERS=1:1')
 s2=socket.create_connection(('127.0.0.1',P)); s2.settimeout(3);send(s2,1)
 assert recv(s2)==(2,0,0,'PLAYER_ID=2')
 assert recv(s1)==(20,0,0,'LOBBY|COUNT=2|PLAYERS=1:1,2:0')
 assert recv(s2)==(20,0,0,'LOBBY|COUNT=2|PLAYERS=1:1,2:0')
 send(s2,15,'READY')
 assert recv(s2)==(15,0,0,'READY_OK')
 assert recv(s1)[0]==20
 assert recv(s2)[0]==20
 for s in [s1,s2]:
  msgs=take(s,[16,21,3,4,21]); print(msgs)
  assert [x[0] for x in msgs]==[16,21,3,4,21]
  assert msgs[1][3].startswith('PHASE=SHIFT|REMAINING_MS=')
  assert msgs[4][3].startswith('PHASE=MINIGAME|REMAINING_MS=')
 print('PASS lobby JOIN/READY/DISCONNECT & timer messages')
finally:
 if s1:s1.close()
 if s2:s2.close()
 p.terminate();p.wait(timeout=3)
