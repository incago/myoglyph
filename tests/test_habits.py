import json
from pathlib import Path
import subprocess
import sys
import tempfile
import unittest

ROOT=Path(__file__).resolve().parents[1]


class HabitsTest(unittest.TestCase):
    def setUp(self):
        tmp=tempfile.TemporaryDirectory()
        self.addCleanup(tmp.cleanup)
        self.root=Path(tmp.name)
        self.model=self.root/'tie.g5s'
        self.model.write_bytes(b'G5S1'+bytes([0,1,0,2,0,1])+bytes(288+192))
        self.sessions=[]
        for i in range(3):
            path=self.root/str(i)
            self.lab('strokes',path,'--session',str(i),'--mock','--writer','user1',
                     '--seed',str(81000+i),'--labels','ㄱㄴ'*3)
            self.sessions.append(path)

    def lab(self,*args,fail=False):
        r=subprocess.run([sys.executable,ROOT/'tools/lab.py',*args],
                         capture_output=True,text=True,timeout=20)
        if fail:
            self.assertNotEqual(r.returncode,0)
            self.assertEqual(r.stdout,'')
            self.assertNotIn('Traceback',r.stderr)
        else:
            self.assertEqual(r.returncode,0,r.stderr)
        return r.stdout

    def train(self,*extra,fail=False):
        a,b,c=self.sessions
        return self.lab('habits',self.root/'out.g5h','--writer','user1','--confirmed',
                        '--model',self.model,'--train',a,'--validate',b,'--test',c,*extra,fail=fail)

    def test_trainer_files(self):
        sys.path.insert(0,str(ROOT/'tools'))
        self.addCleanup(sys.path.pop,0)
        from trainer.worker import Problem,request
        def call(**fields):
            return request(self.root/'trainer',fields,lambda **event: None)
        user=call(action='library')['profile']
        paths=[p.rename(p.with_suffix('.jsonl')) for p in self.sessions]
        req=dict(action='habits',profile=user,style='files',model=str(self.model),
                 writer='user1',confirmed=True,**dict(zip(('train','validate','test'),map(str,paths))))
        for override in ({'confirmed':False},{'writer':'user2'},{'test':str(paths[0])}):
            with self.assertRaises(Problem):
                call(**dict(req,**override))
        self.assertEqual(call(action='library')['habits'],[])
        result=call(**req)
        habit=result['habits'][0]
        self.assertEqual(set(habit['durations']),set('ㄱㄴ'))
        self.assertEqual(habit['report']['test']['rejected'],6)
        folder=self.root/'trainer'/user/'habits'/habit['id']
        self.assertEqual({p.name for p in folder.iterdir()},{'info.json','profile.g5h'})
        self.assertNotIn('user1',(folder/'info.json').read_text())
        with self.assertRaises(Problem):
            call(**req,previous=habit['id'])
        other=call(action='create',name='other')
        self.assertEqual(other['habits'],[])
        with self.assertRaises(Problem):
            call(**dict(req,profile=other['profile'],previous=habit['id']))
        self.assertEqual(call(action='library',profile=user)['habits'],[habit])

    def test_binding_and_tie(self):
        report=json.loads(self.train())
        self.assertEqual(report['selected'],'base')
        self.assertEqual(report['test']['rejected'],6)
        path=self.root/'out.g5h'
        self.assertFalse(path.stat().st_mode&0o077)
        saved=path.read_bytes()
        self.train(fail=True)
        self.assertEqual(saved,path.read_bytes())
        def recognize(writer,fail):
            return self.lab('recognize','--mock','--model',self.model,'--writer',writer,
                            '--habits',path,'--labels','ㄱ',fail=fail)
        self.assertIsNone(json.loads(recognize('user1',False))['prediction'])
        recognize('user2',True)
        self.model.write_bytes(self.model.read_bytes()+bytes(1))
        recognize('user1',True)

    def test_split_guards(self):
        a,b,c=self.sessions
        self.train('--validate',a,fail=True)
        original=c.read_text()
        row=json.loads(a.read_text().splitlines()[0])
        for field,value in [('source','recorded'),('writer','another'),('features',row['features'])]:
            data=[json.loads(line) for line in original.splitlines()]
            data[0][field]=value
            c.write_text(''.join(json.dumps(x)+'\n' for x in data))
            self.train(fail=True)
        self.assertFalse((self.root/'out.g5h').exists())

    def ambiguous(self):
        # An intentionally ambiguous CNN chooses ㄱ first and ㄴ second.
        weights=bytearray(self.model.read_bytes())
        weights[10+8]=1
        weights[10+288]=10
        weights[10+288+96]=8
        self.model.write_bytes(weights)
        for index,path in enumerate(self.sessions):
            data=[json.loads(line) for line in path.read_text().splitlines()]
            for i,row in enumerate(data):
                level=95 if row['label']=='ㄱ' else 5
                row['features']=[127,index*6+i]+[level]*62
            path.write_text(''.join(json.dumps(x)+'\n' for x in data))
        report=json.loads(self.train())
        self.assertEqual(report['selected'],'candidate')
        self.assertEqual(report['test']['fixed'],3)
        path=self.root/'out.g5h'
        path.rename(self.root/'saved.g5h')

    def test_feedback_promotion(self):
        self.ambiguous()
        sys.path.insert(0,str(ROOT/'tools'))
        self.addCleanup(sys.path.pop,0)
        from emg_recorder.portable_habits import encode
        from emg_recorder.habits import digest
        previous=self.root/'saved.g5h'
        pack=encode(json.loads(previous.read_text()))
        template=json.loads(self.sessions[0].read_text().splitlines()[0])
        def row(session,index,label,level):
            return dict(template,session=session,label=label,start_us=400000*index,
                        end_us=400000*(index+1),features=[127,index]+[level]*62)
        # A previously unseen ㄴ pattern lies just outside the personal radius.
        a,b,c=self.sessions
        edit=dict(row('feedback',30,'ㄴ',23),schema='glass5ide.feedback.1',
                  profile=digest(pack),prediction='ㄱ',confirmed=True)
        second=dict(edit,features=[127,40]+[23]*62,start_us=12400000,end_us=12800000)
        a.write_text(json.dumps(edit)+'\n'+json.dumps(second)+'\n')
        for i,path in enumerate([b,c]):
            pairs=[row('new'+str(i),31+2*i,'ㄱ',95),row('new'+str(i),32+2*i,'ㄴ',23)]
            path.write_text(''.join(json.dumps(x)+'\n' for x in pairs))
        result=json.loads(self.lab('habits',self.root/'corrected.g5h','--confirmed','--model',self.model,
                          '--writer','user1','--previous',previous,'--feedback',a,'--validate',b,'--test',c))
        self.assertEqual(result['selected'],'candidate')
        self.assertEqual(result['test']['prior'],1)
        self.assertEqual(result['test']['personal'],2)
        self.assertEqual(result['feedback_repaired'],2)
        self.assertNotEqual(pack,encode(json.loads((self.root/'corrected.g5h').read_text())))

    def test_regression_blocks_publication(self):
        self.ambiguous()
        path=self.root/'out.g5h'
        validation=self.sessions[1]
        rows=[json.loads(line) for line in validation.read_text().splitlines()]
        rows[1]['label']='ㄱ'
        validation.write_text(''.join(json.dumps(x)+'\n' for x in rows))
        self.train(fail=True)
        self.assertFalse(path.exists())

    def test_history(self):
        self.train()
        old=self.root/'v1.g5h'
        (self.root/'out.g5h').rename(old)
        self.train('--previous',old,fail=True)
        profile=json.loads(old.read_text())
        profile['patterns']['ㄱ']['n']=0
        old.write_text(json.dumps(profile))
        self.lab('recognize','--mock','--model',self.model,'--writer','user1','--habits',old,fail=True)
        self.assertFalse((self.root/'out.g5h').exists())
