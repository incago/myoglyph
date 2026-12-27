"""StickS3 health protocol. Keep only allowlisted numeric fields."""
import re

KEYS = 'ms diag power heap min psram stack ble host secure hid failed band armed errors checks emg cnn tcn labels slot damage io'.split()
FLAGS = 'diag ble host secure failed armed io'.split()
TESTS = ('DataX', 'EMG', 'G5P', '연속 필기', 'CNN', 'TCN', '착용 보정')
BAND = ('미시험', '탐색 중', '발견 안 됨', '여러 장치 발견', '선택 대기', '연결 중', 'GATT 조회',
        'PSM 조회', 'CoC 개설 중', '종료 중', 'CoC 개설 확인', '시간 초과', '서비스 없음',
        'PSM 없음', 'CoC 실패', '오류')


def parse(line):
    text = re.sub(r'\x1b\[[0-9;]*m', '', line).strip()
    if 'health: ' in text:
        text = text.split('health: ', 1)[1]
    if not text.startswith('G5D'):
        return None
    parts = text.split()
    if parts[0] != 'G5D1' or len(parts) != len(KEYS)+1:
        raise ValueError('unsupported snapshot')
    data = {}
    for key, token in zip(KEYS, parts[1:]):
        if not re.fullmatch(key+r'=-?[0-9]{1,10}', token):
            raise ValueError('bad field')
        value = int(token.split('=')[1])
        if not (-1 if key in ('slot','power') else 0) <= value <= 0xffffffff:
            raise ValueError('out of range')
        data[key] = value
    limits = dict.fromkeys(FLAGS, 1)
    limits.update(hid=7, band=len(BAND)-1, checks=127, labels=24, slot=1, damage=3, power=100)
    if any(data[k] > limit for k,limit in limits.items()):
        raise ValueError('bad status')
    if (data['secure'] > data['host'] or data['host'] > data['ble'] or
        (data['hid'] and (not data['secure'] or data['failed'])) or
        (not data['diag'] and (data['slot']!=-1 or any(data[k] for k in KEYS[15:] if k!='slot')))):
        raise ValueError('inconsistent snapshot')
    return data


def board(rows, add):
    last = rows[-1]
    if any(r['diag'] != last['diag'] for r in rows):
        raise ValueError('mixed images')
    for a,b in zip(rows,rows[1:]):
        if not 0 < (b['ms']-a['ms']) % 2**32 < 2**31:
            raise ValueError('restart or duplicate')
    gaps=sum((b['ms']-a['ms']) % 2**32 > 3500 for a,b in zip(rows,rows[1:]))
    if gaps:
        add('상태 수신 간격','warn',f'3.5초 초과 {gaps}회 · USB 케이블 및 메인 루프 지연 확인')
    add('보드', 'ok' if len(rows)>1 else 'warn',
        f"StickS3 · {'합성 진단' if last['diag'] else '일반'} 펌웨어 · 상태 {len(rows)}회 · 가동 {last['ms']/1000:g}초")
    battery = last['power']
    add('배터리', 'warn' if battery<0 else 'ok', '값 확인 필요' if battery<0 else f'{battery}%')
    heap = min(r['min'] for r in rows)
    stack = min(r['stack'] for r in rows)
    mem = min(r['psram'] for r in rows)
    add('메모리', 'warn' if heap<16384 or stack<1024 or not mem else 'ok',
        f"내부 힙 현재 {last['heap']:,} B · 최소 {heap:,} B · 메인 스택 여유 {stack:,} B · 관측 최소 PSRAM {mem:,} B")
    add('BLE 스택', 'ok' if last['ble'] else 'fail', '준비됨' if last['ble'] else '준비 실패 · 전원과 부팅 기록 확인')
    state = '보안 연결' if last['secure'] else '연결됨 · 보안 미확인' if last['host'] else '미연결'
    reports = [name for i,name in enumerate(('키보드','마우스','미디어')) if last['hid'] & (1<<i)]
    add('휴대폰 HID', 'ok' if last['hid']&1 else 'wait',
        state+' · 구독 '+(', '.join(reports) or '없음')+' · 실제 입력은 메모 앱에서 확인')
    bad = any(r['failed'] or r['errors'] or r['armed'] for r in rows)
    add('입력 안전', 'fail' if bad else 'ok',
        '입력 활성 또는 전송 오류 감지 · 입력을 끄고 연결 상태 확인' if bad else '입력 잠금 · 보고된 전송 오류 없음')
    band = last['band']
    add('밴드 채널', 'fail' if band>=11 else 'ok' if band==10 else 'wait', BAND[band])
    add('실물 밴드 데이터', 'wait', '보드에서 인증·구독·실제 EMG 수신은 별도 확인 필요')
    if not last['diag']:
        add('합성 자가 검사', 'wait', '진단 이미지에서만 제공')
        return
    failed = [name for i,name in enumerate(TESTS) if not last['checks'] & (1<<i)]
    if last['labels']<2 and 'G5P' not in failed:
        failed.append('G5P')
    add('합성 자가 검사', 'fail' if failed else 'ok',
        '실패 · '+', '.join(failed) if failed else f"7개 통과 · G5P {last['labels']}개 자모")
    add('합성 처리 시간', 'fail' if last['emg']*128>1000000 else 'ok',
        f"EMG 최대 {last['emg']} µs / 7,812.5 µs · CNN {last['cnn']} µs · TCN {last['tcn']} µs")
    if last['io'] or (last['damage'] and last['slot']==-1):
        add('합성 모델 저장소', 'fail', '정상본 또는 NVS 읽기 상태 확인')
    elif last['slot']==-1:
        add('합성 모델 저장소', 'wait', '저장된 모델 없음')
    else:
        add('합성 모델 저장소', 'warn' if last['damage'] else 'ok',
            'AB'[last['slot']]+' 사용 중'+(' · 다른 저장 공간 손상' if last['damage'] else ''))
