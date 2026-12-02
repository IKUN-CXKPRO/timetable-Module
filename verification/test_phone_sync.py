#!/usr/bin/env python3
"""Chaos-derived production file/codec regression with real temporary VFS.
Policies, state and revision use production sync.c. No real radio/UI claim.
"""
from pathlib import Path
import ctypes as C
import os, random, struct, subprocess, tempfile, unittest, zlib
ROOT=Path(__file__).resolve().parents[1]
CHUNK=2048

def frame(op,req=1,payload=b'',flags=0,status=0):
    h=b'CCN1'+bytes((1,flags,op,status))+struct.pack('<HH',req,len(payload))
    return h+struct.pack('<I',zlib.crc32(h+payload))+payload

def path(s):
    s=s.encode();return struct.pack('<H',len(s))+s

class ConnectTests(unittest.TestCase):
    @classmethod
    def setUpClass(cls):
        cls.work=tempfile.TemporaryDirectory(prefix='timetable-connect-')
        cls.root=Path(cls.work.name);lib=cls.root/'connect.so'
        sources=['verification/phone_sync/host.c','features/phone_sync/protocol/chaos_connect.c',
                 'features/phone_sync/protocol/chaos_files.c','features/phone_sync/sync.c']
        includes=['features/notification','features/phone_sync','features/phone_sync/protocol','platform/abi','services/storage']
        subprocess.run(['clang','-std=c11','-D_DEFAULT_SOURCE','-DTT_SYNC_AVAILABLE=1',
            '-shared','-fPIC','-O2','-Wall','-Wextra','-Werror',
            '-include',str(ROOT/'verification/phone_sync/host_firmware.h'),
            *['-I'+str(ROOT/p) for p in includes],*[str(ROOT/p) for p in sources],'-o',str(lib)],check=True)
        cls.c=C.CDLL(str(lib))
        cls.c.cc_crc32.argtypes=[C.c_uint32,C.c_void_p,C.c_uint32];cls.c.cc_crc32.restype=C.c_uint32
        os.environ['CHAOS_CONNECT_TEST_ROOT']=str(cls.root)
        (cls.root/'data/timetable').mkdir(parents=True);(cls.root/'resource').mkdir()
        if cls.c.tt_sync_status()!=6 or cls.c.tt_sync_receiving()!=0:
            raise AssertionError('Sync must be idle before user starts receiving')
    @classmethod
    def tearDownClass(cls):cls.c.cc_files_reset();cls.work.cleanup()
    def setUp(self):
        self.c.cc_files_reset();self.c.cc_files_set_chunk(CHUNK)
        self.c.cc_test_fault(0,0);self.c.cc_test_sync_error(0);self.c.cc_test_time(100)
        self.c.tt_sync_cancel();self.c.tt_sync_start()
        self.request(1)
    def request(self,op,payload=b'',req=1):
        wire=frame(op,req,payload);self.assertEqual(self.c.cc_test_dispatch(wire,len(wire)),0)
        replies=[];buf=C.create_string_buffer(4096)
        for i in range(32):
            n=self.c.cc_test_reply(i,buf)
            if not n:break
            p=buf.raw[:n];self.assertEqual(p,frame(p[6],struct.unpack_from('<H',p,8)[0],p[16:],p[5],p[7]));replies.append(p)
        direct=[p for p in replies if p[5]==1];self.assertEqual(len(direct),1)
        self.assertEqual(direct[0][6],op);self.assertEqual(struct.unpack_from('<H',direct[0],8)[0],req)
        return direct[0][7],direct[0][16:]
    def open_write(self,target,size,overwrite=1):return self.request(0x20,path(target)+struct.pack('<IB',size,overwrite))
    def test_crc_and_invalid_private_frames(self):
        self.assertEqual(self.c.cc_crc32(0xffffffff,b'123456789',9)^0xffffffff,0xcbf43926)
        good=frame(1,payload=b'example')
        for n in range(len(good)):self.assertNotEqual(self.c.cc_test_dispatch(good,n),0)
        for at in range(len(good)):
            bad=bytearray(good);bad[at]^=1;self.assertNotEqual(self.c.cc_test_dispatch(bytes(bad),len(bad)),0)
        for old in (b'CPC2'+bytes(32),b'\x01\x01\x00'):self.assertNotEqual(self.c.cc_test_dispatch(old,len(old)),0)
    def test_upload_short_writes_crc_commit_and_windowed_download(self):
        data=random.Random(7141).randbytes(256*1024+19)
        self.assertEqual(self.request(1)[0],0);self.assertEqual(self.open_write('/data/roundtrip.bin',len(data))[0],0)
        self.c.cc_test_fault(31,0)
        for offset in range(0,len(data),CHUNK):
            part=data[offset:offset+CHUNK];status,ack=self.request(0x21,struct.pack('<I',offset)+part,offset//CHUNK+2)
            self.assertEqual(status,0);self.assertEqual(struct.unpack('<II',ack),(offset+len(part),zlib.crc32(data[:offset+len(part)])))
        self.assertEqual(self.request(0x22,struct.pack('<I',zlib.crc32(data)))[0],0)
        self.assertEqual((self.root/'data/roundtrip.bin').read_bytes(),data)
        self.assertEqual(self.request(0x10,path('/data/roundtrip.bin')),(0,struct.pack('<I',len(data))))
        result=bytearray(len(data))
        for offset in reversed(range(0,len(data),CHUNK)):
            n=min(CHUNK,len(data)-offset);status,part=self.request(0x11,struct.pack('<IH',offset,n));self.assertEqual(status,0);self.assertEqual(len(part),n);result[offset:offset+n]=part
        self.assertEqual(bytes(result),data);self.assertEqual(self.request(0x12)[0],0)
    def test_failed_crc_rename_and_disconnect_preserve_existing_target(self):
        target=self.root/'data/original';target.write_bytes(b'original')
        self.assertEqual(self.open_write('/data/original',3)[0],0);self.request(0x21,struct.pack('<I',0)+b'new')
        self.assertEqual(self.request(0x22,struct.pack('<I',0))[0],10);self.assertEqual(target.read_bytes(),b'original')
        self.open_write('/data/original',3);self.request(0x21,struct.pack('<I',0)+b'new');self.c.cc_test_fault(0,17)
        self.assertNotEqual(self.request(0x22,struct.pack('<I',zlib.crc32(b'new')))[0],0);self.assertEqual(target.read_bytes(),b'original')
        self.c.cc_test_fault(0,0);self.open_write('/data/original',10);self.c.cc_files_reset()
        self.assertEqual(target.read_bytes(),b'original');self.assertFalse(list((self.root/'data').glob('*.part')))
    def test_partial_io_failure_discards_transaction(self):
        target=self.root/'data/partial';target.write_bytes(b'keep')
        self.assertEqual(self.open_write('/data/partial',100)[0],0);self.c.cc_test_fault(-17,0)
        self.assertEqual(self.request(0x21,struct.pack('<I',0)+bytes(100))[0],9)
        self.assertEqual(self.request(0x22,struct.pack('<I',zlib.crc32(bytes(100))))[0],1)
        self.assertEqual(target.read_bytes(),b'keep');self.assertFalse(list((self.root/'data').glob('*.part')))
    def test_pb_namespace_and_frame_roundtrip(self):
        out=C.create_string_buffer(4096);f=frame(0x11,7,bytes(range(256))*8)
        n=self.c.cc_pb_wrap(out,len(out),f,len(f),0x12340007);self.assertGreater(n,0)
        packet=out.raw[:n];ptr=C.c_void_p();size=C.c_uint32();pid=C.c_uint32()
        self.assertEqual(self.c.cc_pb_unwrap(packet,n,C.byref(ptr),C.byref(size),C.byref(pid)),1)
        self.assertEqual((C.string_at(ptr,size.value),pid.value),(f,0x12340007))
        self.assertEqual(self.c.cc_pb_unwrap(b'\x08\x02\x10\x00',4,C.byref(ptr),C.byref(size),C.byref(pid)),0)
        for n in range(len(packet)):self.assertNotEqual(self.c.cc_pb_unwrap(packet,n,C.byref(ptr),C.byref(size),C.byref(pid)),1)
    def test_copy_rename_stat_and_negotiated_chunk(self):
        source=self.root/'data/source';source.write_bytes(b'copy contents')
        self.assertEqual(self.request(8,path('/data/source')+path('/data/copy')+b'\x00')[0],0)
        self.assertEqual((self.root/'data/copy').read_bytes(),source.read_bytes())
        self.assertEqual(self.request(7,path('/data/copy')+path('/data/moved'))[0],0)
        status,payload=self.request(3,path('/data/moved'));self.assertEqual(status,0);self.assertEqual(struct.unpack_from('<I',payload,1)[0],len(source.read_bytes()))
        self.c.cc_files_set_chunk(128);status,hello=self.request(1);self.assertEqual((status,struct.unpack_from('<H',hello,1)[0]),(0,128))
        self.assertEqual(self.open_write('/data/small',129)[0],0)
        self.assertEqual(self.request(0x21,struct.pack('<I',0)+bytes(129))[0],13)
        self.assertEqual(self.request(0x23)[0],0)
        status,echo=self.request(0x31,bytes(range(128)));self.assertEqual((status,echo),(0,bytes(range(128))))
        self.c.cc_files_set_chunk(CHUNK)
    def test_production_permissions_and_connection_lifecycle(self):
        self.assertEqual(self.c.tt_sync_status(),3) # connected
        status,access=self.request(0x42)
        self.assertEqual((status,access[:4],access[12]),(0,bytes([1,0,0,2]),1))
        self.assertEqual(struct.unpack_from('<I',access,4)[0],31)
        self.assertEqual(self.request(0x30),(0,bytes([1,1,0,0,0,0,0,0])))
        # Developer permission is already active, without a confirmation step.
        self.assertEqual(self.open_write('/resource/plugin-file',3)[0],0)
        self.request(0x23)
        self.assertEqual(self.request(1)[1][3],7) # no Android/package/terminal capability
        self.assertEqual(self.request(1,b'CCA1')[0],1)
        self.assertEqual(self.c.tt_sync_status(),2)
        self.request(1);self.request(0x43)
        self.assertEqual(self.c.tt_sync_status(),2)
        self.assertEqual(self.request(0x30)[0],3) # fresh HELLO required
        self.request(1)
        self.assertEqual(self.c.cc_files_tick(15099),0)
        self.assertEqual(self.c.cc_files_tick(15100),1)
        self.assertEqual(self.c.tt_sync_status(),2)
        self.c.cc_test_time(0xfffffff0);self.request(1)
        self.assertEqual(self.c.cc_files_tick(14983),0)
        self.assertEqual(self.c.cc_files_tick(14984),1)

    def test_heartbeat_keeps_session_and_timeout_discards_upload(self):
        target=self.root/'data/timetable/courses.json';target.write_bytes(b'old')
        self.open_write('/data/timetable/courses.json',3)
        self.request(0x21,struct.pack('<I',0)+b'new')
        self.c.cc_test_time(10000);self.request(0x30)
        self.assertEqual(self.c.cc_files_tick(20000),0)
        self.assertEqual(self.c.cc_files_tick(25000),1)
        self.assertEqual(target.read_bytes(),b'old')
        self.assertFalse(list(target.parent.glob('*.part')))

    def test_course_publication_and_failed_fsync_preserve_previous(self):
        data='{"name":"新课表","courses":[]}'.encode()
        target=self.root/'data/timetable/courses.json';target.write_bytes(b'old')
        generation=self.c.tt_sync_revision()
        notices=self.c.cc_test_sync_notices()
        def send():
            self.assertEqual(self.open_write('/data/timetable/courses.json',len(data))[0],0)
            self.assertEqual(self.request(0x21,struct.pack('<I',0)+data)[0],0)
        send();self.c.cc_test_sync_error(1)
        self.assertEqual(self.request(0x22,struct.pack('<I',zlib.crc32(data)))[0],9)
        self.assertEqual(target.read_bytes(),b'old')
        self.assertEqual(self.c.tt_sync_revision(),generation)
        self.assertEqual(self.c.cc_test_sync_notices(),notices)
        self.c.cc_test_sync_error(0);send()
        self.assertEqual(self.request(0x22,struct.pack('<I',zlib.crc32(data)))[0],0)
        self.assertEqual(target.read_bytes(),data)
        self.assertEqual(self.c.tt_sync_revision(),generation+1)
        self.assertEqual(self.c.cc_test_sync_notices(),notices+1)
        self.assertNotEqual(self.request(0x22,struct.pack('<I',zlib.crc32(data)))[0],0)
        self.assertEqual(self.c.cc_test_sync_notices(),notices+1)
        self.assertEqual(self.open_write('/data/unrelated.json',3)[0],0)
        self.request(0x21,struct.pack('<I',0)+b'new')
        self.assertEqual(self.request(0x22,struct.pack('<I',zlib.crc32(b'new')))[0],0)
        self.assertEqual(self.c.cc_test_sync_notices(),notices+1)
        self.assertEqual(self.open_write('/data/timetable/courses.json',8192)[0],0)
        self.assertEqual(self.request(0x23)[0],0)
        self.assertEqual(self.open_write('/data/timetable/courses.json',0)[0],13)

    def test_transfer_failure_cancel_and_timeout_notices(self):
        def upload():
            self.assertEqual(self.open_write('/data/timetable/courses.json',3)[0],0)
            self.assertEqual(self.request(0x21,struct.pack('<I',0)+b'new')[0],0)
        failures=self.c.cc_test_sync_failures()
        cancellations=self.c.cc_test_sync_cancellations()
        upload();self.assertEqual(self.request(0x22,struct.pack('<I',0))[0],10)
        self.assertEqual(self.c.cc_test_sync_failures(),failures+1)
        self.request(0x22,struct.pack('<I',0))
        self.assertEqual(self.c.cc_test_sync_failures(),failures+1)
        upload();self.assertEqual(self.request(0x23)[0],0)
        self.assertEqual(self.c.cc_test_sync_cancellations(),cancellations+1)
        self.assertEqual(self.c.cc_test_sync_failures(),failures+1)
        upload();self.c.tt_sync_cancel()
        self.assertEqual(self.c.cc_test_sync_cancellations(),cancellations+2)
        self.assertEqual(self.c.cc_test_sync_failures(),failures+1)
        self.c.tt_sync_cancel()
        self.assertEqual(self.c.cc_test_sync_cancellations(),cancellations+2)
        self.c.tt_sync_start();self.request(1);upload()
        self.assertEqual(self.c.cc_files_tick(15100),1)
        self.assertEqual(self.c.cc_test_sync_failures(),failures+2)
        self.request(1)
        self.assertEqual(self.open_write('/data/timetable/courses.json',8192)[0],0)
        self.assertEqual(self.request(0x23)[0],0)
        self.assertEqual(self.c.cc_test_sync_failures(),failures+2)
        self.assertEqual(self.open_write('/data/other.json',3)[0],0)
        self.request(0x23)
        self.assertEqual(self.c.cc_test_sync_cancellations(),cancellations+3)

    def test_documented_hello_vector(self):
        expected_frame,expected_packet=[bytes.fromhex(line) for line in
            (ROOT/'documentation/sync/timetable-connect-v1.hex').read_text().splitlines()]
        self.assertEqual(expected_frame,frame(1,0x1234))
        out=C.create_string_buffer(4096)
        n=self.c.cc_pb_wrap(out,len(out),expected_frame,len(expected_frame),0x12341234)
        self.assertEqual(out.raw[:n],expected_packet)

    def test_receive_action_and_cancel_discard_uncommitted_file(self):
        target=self.root/'data/timetable/courses.json';target.write_bytes(b'previous')
        self.assertEqual(self.c.tt_sync_receiving(),1)
        self.assertEqual(self.open_write('/data/timetable/courses.json',3)[0],0)
        self.assertEqual(self.request(0x21,struct.pack('<I',0)+b'new')[0],0)
        revision=self.c.tt_sync_revision()
        self.c.tt_sync_cancel()
        self.assertEqual(self.c.tt_sync_receiving(),0)
        self.assertEqual(self.c.tt_sync_status(),6)
        self.assertEqual(target.read_bytes(),b'previous')
        self.assertFalse(list(target.parent.glob('*.part')))
        buf=C.create_string_buffer(4096)
        # Disabled transport never answers HELLO or publishes a late COMMIT.
        for wire in (frame(1),frame(0x22,payload=struct.pack('<I',zlib.crc32(b'new')))):
            self.assertEqual(self.c.cc_test_dispatch(wire,len(wire)),0)
            self.assertEqual(self.c.cc_test_reply(0,buf),0)
        self.assertEqual(self.c.tt_sync_revision(),revision)
        self.c.tt_sync_start()
        self.assertEqual(self.c.tt_sync_receiving(),1)
        self.assertEqual(self.request(0x30)[0],3) # cancelled session cannot resume
        self.assertEqual(self.request(1)[0],0)
        self.assertEqual(self.c.tt_sync_status(),3)

    def test_namespace_isolation(self):
        out=C.create_string_buffer(4096);f=frame(1)
        n=self.c.cc_pb_wrap(out,len(out),f,len(f),0x45670001)
        packet=out.raw[:n]
        self.assertIn(b'TimetableConnect',packet)
        def varint(n):
            out=bytearray()
            while n>127:out.append((n&127)|128);n>>=7
            out.append(n);return bytes(out)
        def blob(tag,p):return varint(tag*8+2)+varint(len(p))+p
        def wrap(namespace):
            basic=blob(1,namespace)+blob(2,b'')
            return b'\x08\x00\x10'+varint(0x45670001)+blob(22,blob(9,blob(1,basic)+blob(2,f)))
        self.assertEqual(packet,wrap(b'TimetableConnect'))
        ptr=C.c_void_p();size=C.c_uint32();pid=C.c_uint32()
        other=wrap(b'ChaosConnect')
        self.assertNotEqual(self.c.cc_pb_unwrap(other,len(other),C.byref(ptr),C.byref(size),C.byref(pid)),1)
        for op in (0x50,0x60,0x70):self.assertEqual(self.request(op)[0],12)

if __name__=='__main__':unittest.main()
