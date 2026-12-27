"""Symmetric INT8 export and bit-exact reference inference."""
import numpy as np


def quantize(tensor):
    weights=tensor.detach().cpu().numpy()
    if not np.isfinite(weights).all() or not np.max(np.abs(weights)):
        raise ValueError("empty or nonfinite weights")
    return np.rint(weights*(127/np.max(np.abs(weights)))).clip(-127,127).astype(np.int8)


def normalize(h):
    h=h.clip(min=0)
    peak=h.max(axis=(1,2),keepdims=True).clip(min=1)
    return (127*h+peak//2)//peak


def score(x,conv,dense,depth=None):
    padding=(1,1) if depth is None else (2,0)
    padded=np.pad(x.astype(np.int32),((0,0),padding,(0,0)))
    h=normalize(sum(padded[:,k:k+8,:]@conv[:,:,k].T for k in range(3)))
    if depth is not None:
        padded=np.pad(h,((0,0),(4,0),(0,0)))
        h=normalize(sum(padded[:,2*k:2*k+8,:]*depth[:,0,k] for k in range(3)))
    return h.transpose(0,2,1).reshape(len(x),-1)@dense.T


def decision(scores,min_gap):
    order=np.argsort(-scores,axis=1,kind='stable')
    top,second=np.take_along_axis(scores,order[:,:2],axis=1).T
    gap=np.minimum(100,(top-second)*100//np.maximum(1,np.maximum(top,-second)))
    ties=top==second
    return order,~ties & (gap>=min_gap),ties,gap


def export(path,ids,conv,dense,mock,min_gap=0,depth=None,strokes=False,guard=None):
    def array(values):
        return '{'+','.join(map(str,values))+'}'
    kind='TemporalWeights' if depth is not None else 'Weights'
    fields=[len(ids),array(ids),array(conv.flatten()),array(dense.flatten()),str(mock).lower(),min_gap]
    if depth is not None:
        fields.append(array(depth.flatten()))
    if guard is not None:
        radius,centers=guard
        kind=f'Calibrated<bridge::{kind},{len(ids)}>'
        fields=[array(fields),array([radius,array(centers.flatten())])]
    with path.open('x') as f:
        f.write('#pragma once\n#include "inference_engine/cnn.hpp"\n')
        if strokes:
            f.write('inline constexpr bool stroke_features = true;\n')
        f.write('inline constexpr bridge::'+kind+' trained = {\n')
        for field in fields:
            f.write(str(field)+',\n')
        f.write('};\n')
    # Portable data only. No executable header, session names, or ADC samples.
    with path.with_name('model.g5s' if strokes else 'model.g5m').open('xb') as f:
        magic=(b'G5S' if strokes else b'G5M')+(b'2' if guard is not None else b'1')
        f.write(magic+bytes([int(depth is not None),int(mock),min_gap,len(ids)])+bytes(ids))
        f.write(conv.tobytes())
        f.write(dense.tobytes())
        if depth is not None:
            f.write(depth.tobytes())
        if guard is not None:
            f.write(int(radius).to_bytes(2,'little'))
            f.write(centers.astype(np.uint8).tobytes())
