"""Small, fixed-window models and repeatable feature perturbations."""
import numpy as np
from torch import nn
import torch


def network(arch,classes):
    if arch=='cnn':
        return nn.Sequential(nn.Conv1d(8,12,3,padding=1,bias=False),nn.ReLU(),
                             nn.Flatten(),nn.Linear(96,classes,bias=False))
    if arch!='tcn':
        raise ValueError("unsupported architecture")
    depth=nn.Conv1d(8,8,3,groups=8,dilation=2,bias=False)
    # Begin as an identity so all eight filters receive gradients from short trials.
    with torch.no_grad():
        depth.weight.zero_()
        depth.weight[:,0,2]=1
    return nn.Sequential(nn.ConstantPad1d((2,0),0),nn.Conv1d(8,8,3,bias=False),nn.ReLU(),
                         nn.ConstantPad1d((4,0),0),depth,nn.ReLU(),
                         nn.Flatten(),nn.Linear(64,classes,bias=False))


def perturb(x,seed,strength=1.0):
    """Approximate channel drift on 8 time bins x 8 channels, without relabelling."""
    rng=np.random.default_rng(seed)
    shape=(len(x),1,1)
    mix=rng.uniform(.05,.2,shape)*strength
    neighbor=np.where(rng.random(shape)<.5,np.roll(x,1,axis=2),np.roll(x,-1,axis=2))
    changed=x*(1-mix)+mix*neighbor
    changed*=1+rng.uniform(-.18,.18,(len(x),1,8))*strength
    changed=(changed+rng.normal(0,2.0*strength,x.shape)).clip(min=0)
    peak=changed.max(axis=(1,2),keepdims=True).clip(min=1)
    return np.rint(127*changed/peak).astype(np.int32)
