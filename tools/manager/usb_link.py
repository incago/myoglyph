"""G5U1 stop-and-wait client. Never forward raw console output to the UI."""
import contextlib
from pathlib import Path
import secrets
import select
import struct
import subprocess
import tempfile
import time
import zlib

from benchmark import health
from emg_recorder import session, strokes

ROOT = Path(__file__).resolve().parents[2]
INFO, SET, BEGIN, DATA, COMMIT, EVALUATE = range(1, 7)
ERRORS = {
    1: '쓰기 잠금 상태입니다. StickS3 Debug에서 A를 길게 누르고 다시 조회하세요.',
    2: '설정 범위, 모델 형식 또는 출처가 맞지 않습니다.',
    3: '전송이 만료되었거나 순서가 맞지 않습니다. 처음부터 다시 전송하세요.',
    4: '저장소 읽기 또는 쓰기 실패 · 여유 공간과 슬롯을 다시 조회하세요.',
    5: '모델 파일 검사값이 다릅니다. 다시 전송하세요.',
}


class LinkError(Exception):
    pass


def frame(body):
    return (body + struct.pack('<I', zlib.crc32(body))).hex().encode()


class Client:
    def __init__(self, stream, emit):
        self.stream, self.emit = stream, emit
        self.seq = secrets.randbits(32)
        self.pending = bytearray()

    def receive(self, deadline, seq=None):
        while time.monotonic() < deadline:
            chunk = self.stream.read_until(b'\n', size=512)
            self.pending.extend(chunk)
            if len(self.pending) > 1024:
                self.pending.clear()
            if not chunk.endswith(b'\n'):
                continue
            line = bytes(self.pending).strip()
            self.pending.clear()
            try:
                row = health.parse(line.decode('ascii'))
                if row:
                    self.emit(readings=row)
                    if seq is None:
                        return row
                if not line.startswith(b'G5R1 '):
                    continue
                data = bytes.fromhex(line[5:].decode('ascii'))
            except ValueError:
                continue
            if len(data) < 9 or frame(data[:-4]) != line[5:]:
                continue
            if struct.unpack_from('<I', data)[0] != seq:
                continue
            if data[4]:
                raise LinkError(ERRORS.get(data[4], '장치 명령이 거부되었습니다.'))
            return data[5:-4]

    def request(self, op, payload=b''):
        self.seq = (self.seq + 1) & 0xffffffff
        packet = b'G5U1 ' + frame(struct.pack('<IB', self.seq, op) + payload) + b'\n'
        for attempt in range(3):
            if self.stream.write(packet) != len(packet):
                break
            response = self.receive(time.monotonic()+1, self.seq)
            if response is not None:
                if len(response) != {INFO: 21, DATA: 4, EVALUATE: 4}.get(op, 0):
                    raise LinkError('응답 크기가 맞지 않습니다.')
                return response
            if attempt < 2:
                self.emit(message='응답 대기 시간 초과 · 재시도 '+str(attempt+1))
        raise LinkError('응답을 확인하지 못했습니다. 케이블과 펌웨어를 확인한 뒤 저장 상태를 다시 조회하세요.')

    def info(self, mode):
        fields = 'level seconds unlocked slot damage generation length crc entries'
        values = struct.unpack('<5B4I', self.request(INFO, bytes([mode])))
        if not (25 <= values[0] <= 120 and 15 <= values[1] <= 120 and
                values[2] <= 1 and values[3] <= 2 and values[4] <= 3 and values[6] <= 4162):
            raise LinkError('장치 응답 범위가 잘못되었습니다.')
        return dict(zip(fields.split(), values))

    def upload(self, mode, data):
        self.request(BEGIN, struct.pack('<BII', mode, len(data), zlib.crc32(data)))
        token = self.seq
        for pos in range(0, len(data), 64):
            chunk = data[pos:pos+64]
            ack = self.request(DATA, struct.pack('<II', token, pos)+chunk)
            if struct.unpack('<I', ack)[0] != pos+len(chunk):
                raise LinkError('수신 바이트 수가 다릅니다. 다시 전송하세요.')
            self.emit(progress=95*(pos+len(chunk))//len(data))
        self.request(COMMIT, struct.pack('<I', token))


class Pipe:
    def __init__(self, proc):
        self.proc = proc

    def write(self, packet):
        n = self.proc.stdin.write(packet)
        self.proc.stdin.flush()
        return n

    def read_until(self, sep, size):
        if not select.select([self.proc.stdout], [], [], .2)[0]:
            return b''
        line = self.proc.stdout.readline(size)
        if not line:
            raise LinkError('가상 장치 연결이 종료되었습니다.')
        return line


@contextlib.contextmanager
def simulator(folder, *args):
    folder.mkdir(parents=True, exist_ok=True)
    with subprocess.Popen([ROOT/'.build/manager-usb', *args], cwd=folder,
                          stdin=subprocess.PIPE, stdout=subprocess.PIPE) as proc:
        try:
            yield Pipe(proc)
        finally:
            proc.stdin.close()
            proc.wait(timeout=2)


@contextlib.contextmanager
def connection(req, smoke, selected, emit):
    if req['virtual'] is True:
        with contextlib.ExitStack() as stack:
            folder = ROOT/'.local/usb-demo'
            if smoke:
                folder = Path(stack.enter_context(tempfile.TemporaryDirectory(dir=ROOT/'.build')))
            with simulator(folder) as stream:
                yield Client(stream, emit)
        return
    if smoke or req['virtual'] is not False:
        raise LinkError('실물 연결이 허용되지 않습니다.')
    import serial
    stream = serial.Serial(port=None, baudrate=115200, timeout=.2, write_timeout=1, exclusive=True)
    stream.dtr = stream.rts = False
    stream.port = selected(req['port'])
    with stream:
        client = Client(stream, emit)
        if not client.receive(time.monotonic()+5):
            raise LinkError('G5D1 상태를 수신하지 못해 명령을 보내지 않았습니다.')
        yield client


def samples(path, mode):
    reader = strokes.read_strokes if mode >= 2 else session.read
    batch = []
    identity = None
    try:
        records = reader(path,strokes.ENGLISH_SCHEMA) if mode>=4 else reader(path)
        for row, features in records:
            key = (row['session'], row.get('writer'))
            if identity is None:
                identity = key
            if (key != identity or row['source'] != ('mock' if mode%2 else 'recorded')
                    or len(batch) == 64):
                raise ValueError()
            if mode>=4:
                tag=bytes.fromhex(row['writer'])
                if len(tag)!=32:
                    raise ValueError()
                batch.append((strokes.ENGLISH.index(row['label']),bytes(features)+tag[:8]))
            else:
                batch.append((session.ALPHABET.index(row['label']),bytes(features)))
        if not batch:
            raise ValueError()
    except (KeyError, TypeError, ValueError, AttributeError):
        raise LinkError('모델과 출처가 같은 한 세션의 정답 기록 1~64개를 선택하세요.') from None
    return batch


def evaluate(client, mode, batch, emit):
    correct = 0
    for index, (truth, features) in enumerate(batch):
        result, strikes, recovered, slot = client.request(EVALUATE,bytes([mode,index,truth])+features)
        if result>(46 if mode>=4 else 24) or strikes>2 or recovered>1 or slot not in (1,2):
            raise LinkError('인식 결과를 확인할 수 없습니다.')
        if recovered:
            state = client.info(mode)
            if state['slot'] != slot:
                raise LinkError(ERRORS[4])
            emit(board=state, message=f'{index+1}번째 검사에서 연속 오류 감지 · 이전 슬롯 {"AB"[slot-1]} 복구 후 중지')
            return
        correct += result == truth+1
        emit(progress=(index+1)*100//len(batch),
             message=f'{index+1}/{len(batch)} 검사 · 정답 {correct}건 · 연속 오류 {strikes}건')
    emit(board=client.info(mode),message=f'인식 검사 완료 · {len(batch)}건 중 {correct}건 일치')


def run(req, smoke, selected, emit):
    op, mode = req['op'], req['mode']
    if op not in ('info','set','upload','evaluate') or type(mode) is not int or mode not in range(6):
        raise LinkError('USB 작업을 확인하세요.')
    if op != 'info' and req.get('confirmed') is not True:
        raise LinkError('쓰기 확인이 필요합니다.')
    if op == 'evaluate':
        if req['virtual'] and mode%2 == 0:
            raise LinkError('가상 장치에는 합성 자료만 사용하세요.')
        batch = samples(req['file'],mode)
    if op == 'upload':
        if req['virtual'] and mode%2 == 0:
            raise LinkError('가상 장치에는 합성 모델만 저장할 수 있습니다.')
        with Path(req['file']).open('rb') as f:
            data = f.read(4163)
        magic = (b'G5M',b'G5S',b'G5E')[mode//2]
        if not ((44 if mode>=4 else 8) <= len(data) <= 4162 and data[:3]==magic and data[8 if mode>=4 else 5]==mode%2):
            raise LinkError('모델 종류, 출처 또는 크기를 확인하세요.')
    with connection(req, smoke, selected, emit) as client:
        status = client.info(mode)
        if op != 'info' and not status['unlocked']:
            raise LinkError(ERRORS[1])
        if op == 'evaluate':
            if not status['slot']:
                raise LinkError('먼저 모델을 전송하세요.')
            return evaluate(client,mode,batch,emit)
        if op == 'set':
            level, seconds = req['level'], req['seconds']
            if not (25 <= level <= 120 and 15 <= seconds <= 120):
                raise LinkError(ERRORS[2])
            client.request(SET, bytes([level, seconds]))
            status = client.info(mode)
            if (status['level'],status['seconds']) != (level,seconds):
                raise LinkError(ERRORS[4])
        if op == 'upload':
            client.upload(mode, data)
            status = client.info(mode)
            if (status['length'],status['crc']) != (len(data),zlib.crc32(data)):
                raise LinkError(ERRORS[4])
            emit(progress=100)
        emit(board=status, message={'info':'장치 상태 조회 완료','set':'화면 설정 저장 및 확인 완료',
                                    'upload':'모델 저장 및 검사값 확인 완료'}[op])
