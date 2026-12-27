"""Fit a distance cutoff on validation only. No access to test data."""
import numpy as np


def distances(x,predictions,centers):
    return np.abs(x.astype(np.int32)-centers[predictions]).sum(axis=(1,2))


def choose_radius(x,y,classes,validation,truth,predictions,accept):
    # Each class gets an integer median of original (unaugmented) training data.
    centers=np.stack([np.median(x[y==i],axis=0) for i in range(classes)]).astype(np.int32)
    dist=distances(validation,predictions,centers)
    known=truth>=0
    n=int(known.sum())
    unknown=len(truth)-n
    if not n or not unknown:
        raise ValueError('expected known and unknown validation examples')
    correct=(predictions==truth)&accept
    false=~known&accept
    # Optimize balanced known recall + unknown rejection in one histogram pass.
    def cumulative(mask):
        return np.bincount(dist[mask],minlength=64*127+1).cumsum()
    quality=cumulative(correct)*unknown-cumulative(false)*n
    if quality.max()<=quality[-1]:
        return None
    lo=int(quality.argmax())
    end=lo+int(np.argmax(quality[lo:]<quality[lo]))
    return (lo+end-1)//2,centers
