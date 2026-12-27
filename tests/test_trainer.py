"""Exercise the same local protocol the native Mac app uses, with no devices."""
import json
from pathlib import Path
import random
import sys
import tempfile
import unittest
from unittest.mock import patch

sys.path.insert(0,str(Path(__file__).resolve().parents[1]/'tools'))
from trainer.worker import Problem,request
from emg_recorder.session import save,synth


class Trainer(unittest.TestCase):
    def setUp(self):
        temp=tempfile.TemporaryDirectory()
        self.addCleanup(temp.cleanup)
        self.root=Path(temp.name)/"profiles"
        self.events=[]
        self.profile=self.call("library")["profile"]

    def call(self,action,**fields):
        return request(self.root,dict(action=action,**fields),lambda **e:self.events.append(e))

    def test_guide(self):
        with patch('trainer.worker.time.sleep'):
            result=self.call("collect",source="mock",name="연습",labels="ㅎㅏ",repeat=2)
        self.assertEqual([e["stage"] for e in self.events],["prepare","write","saved"]*4)
        sid=result["selected"]
        self.assertEqual(result["sessions"][0]["labels"],"ㅎㅏㅎㅏ")
        sample=self.call("sample",id=sid,index=3)
        self.assertEqual(sample["label"],"ㅏ")
        self.assertEqual(list(map(len,sample["wave"])),[256]*8)
        path=self.root/self.profile/"sessions"/sid/"samples.jsonl"
        self.assertEqual(path.stat().st_mode&0o777,0o600)
        another=self.call("create",name="두 번째 사용자")
        self.assertEqual(another["sessions"],[])
        with self.assertRaises(Problem):
            self.call("sample",profile=another["profile"],id=sid,index=0)
        with self.assertRaises(Problem):
            self.call("library",profile="../")
        self.assertEqual(self.call("library",profile=self.profile)["sessions"][0]["id"],sid)

    def test_invalid_import_not_published(self):
        path=self.root.parent/"fixture.jsonl"
        save(path,"abc","mock",[("ㄱ",list(synth("ㄱ",random.Random(2),0)))])
        orig=path.read_text()
        altered=json.loads(orig)
        altered["session"]="another"
        path.write_text(orig+json.dumps(altered))
        with self.assertRaises(Problem):
            self.call("import",name="invalid",path=str(path))
        self.assertEqual(self.call("library")["sessions"],[])
        path.write_text(orig)
        s=self.call("import",name="예시",path=str(path))["sessions"][0]
        self.assertEqual(s["source"],"mock")
        self.assertEqual(s["count"],1)
        with self.assertRaises(Problem):
            self.call("train",name="m",train=[s["id"]],test=[s["id"]],epochs=5)

    def test_cancel_and_mix(self):
        with patch("trainer.worker.time.sleep",side_effect=KeyboardInterrupt):
            with self.assertRaises(KeyboardInterrupt):
                self.call("collect",source="mock",labels="ㅎㅏ",repeat=1,name="취소")
        self.assertEqual(self.call("library")["sessions"],[])
        ids=[]
        for i,kind in enumerate(["mock","recorded"]):
            path=self.root.parent/f"{i}.jsonl"
            save(path,str(i),kind,[("ㄱ",list(synth("ㄱ",random.Random(i),0)))])
            ids.append(self.call("import",name=kind,path=str(path))["selected"])
        with self.assertRaisesRegex(Problem,"합성과 실측"):
            self.call("train",name="m",train=ids[:1],test=ids[1:],epochs=10)
        self.assertEqual(self.call("library")["models"],[])
