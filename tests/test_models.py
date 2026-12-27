"""Cross-check integer inference, including uncertain examples absent from the demo."""
import importlib.util
import os
from pathlib import Path
import subprocess
import sys
import tempfile
import unittest

ROOT=Path(__file__).resolve().parents[1]
sys.path.insert(0,str(ROOT/'tools'))


@unittest.skipUnless(importlib.util.find_spec('numpy'),"optional NumPy model tools")
class Models(unittest.TestCase):
    def test_open_set(self):
        import numpy as np
        from model_training.train import choose_gap
        from model_training.rejection import choose_radius
        labels=np.array([0,1,-1,-1])
        scores=np.array([[100,10],[40,100],[100,99],[99,100]])
        self.assertEqual(choose_gap(scores,labels,0),2)
        with self.assertRaises(ValueError):
            choose_gap(scores[:2],labels[:2],0)
        x=np.zeros((2,8,8),dtype=int)
        x[0,0,0]=127
        x[1,0,1]=127
        v=np.concatenate([x,np.roll(x,3,axis=2)])
        radius,centers=choose_radius(x,labels[:2],2,v,labels,np.array([0,1,0,1]),np.ones(4,dtype=bool))
        self.assertTrue(0<radius<254)
        self.assertTrue(np.array_equal(x,centers))
        self.assertIsNone(choose_radius(x,labels[:2],2,v,labels,np.array([0,1,0,1]),labels>=0))

    def test_gap(self):
        import numpy as np
        from model_converter.export import decision
        scores=np.array([[0,0],[100,91],[100,90],[-90,-100],[20,-1],[1000,999]])
        _,accept,ties,gap=decision(scores,10)
        self.assertEqual(gap.tolist(),[0,9,10,10,100,0])
        self.assertEqual(accept.tolist(),[False,False,True,True,True,False])
        self.assertEqual(ties.tolist(),[True,False,False,False,False,False])
        self.assertEqual(decision(scores,0)[1].tolist(),[False]+[True]*5)

    @unittest.skipUnless(importlib.util.find_spec('torch'),"optional PyTorch model tools")
    def test_augmentation(self):
        import numpy as np
        from model_training.network import perturb
        x=np.random.default_rng(3).integers(0,128,(10,8,8),dtype=np.int32)
        original=x.copy()
        a=perturb(x,31)
        self.assertTrue(np.array_equal(x,original))
        self.assertTrue(np.array_equal(a,perturb(x,31)))
        self.assertFalse(np.array_equal(a,perturb(x,32)))
        self.assertTrue(a.min()>=0 and (a.max(axis=(1,2))==127).all())

    def test_cpp_with_random_features(self):
        import numpy as np
        from model_converter.export import decision,export,score
        rng=np.random.default_rng(19)
        x=rng.integers(0,128,(128,8,8),dtype=np.int32)
        x[0]=0
        ids=[1,7,23]
        for filters in (12,8):
            with self.subTest(filters=filters), tempfile.TemporaryDirectory() as directory:
                root=Path(directory)
                def weights(*shape):
                    return rng.integers(-127,128,shape,dtype=np.int8)
                conv=weights(filters,8,3)
                dense=weights(3,filters*8)
                depth=weights(8,1,3) if filters==8 else None
                export(root/'weights.hpp',ids,conv,dense,False,30,depth)
                order,keep,ties,gap=decision(score(x,conv,dense,depth),30)
                self.assertTrue(keep.any() and (~keep & ~ties).any())
                expected=np.where(keep,np.array(ids)[order[:,0]],-1)
                program=root/'check'
                subprocess.run([os.environ.get('CXX','c++'),'-std=c++17','-Wall','-Werror',
                                '-I',ROOT/'firmware/components','-I',root,
                                ROOT/'firmware/tests/inference.cpp','-o',program],check=True)
                lines=[' '.join(map(str,row.flatten())) for row in x]
                result=subprocess.run([program,root/'model.g5m'],check=True,text=True,
                                      input='\n'.join(lines),stdout=subprocess.PIPE)
                self.assertEqual(result.stdout.splitlines(),
                                 [f'{pred} {value}' for pred,value in zip(expected,gap)])
