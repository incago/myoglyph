import hashlib
import json
from emg_recorder.session import ALPHABET,read

def partition(train,test,reader=read,calibration=None):
    def load(paths):
        return [row for path in paths for row in reader(path)]
    a,b=load(train),load(test)
    c=load(calibration) if calibration else []
    if not a or not b or (calibration and not c):
        raise ValueError("empty split")
    if len({r['source'] for r,_ in a+b+c})!=1:
        raise ValueError("never mix mock and recorded data")
    if len({r.get('writer') for r,_ in a+b+c})!=1:
        raise ValueError('never mix writers or tagged and untagged data')
    sessions=set()
    samples=set()
    for rows in (a,b,c):
        names={r['session'] for r,_ in rows}
        if sessions & names:
            raise ValueError("session overlap")
        sessions.update(names)
        if reader is read:
            prints={hashlib.sha256(str([p[2] for p in r['packets']]).encode()).digest() for r,_ in rows}
        else:
            prints={bytes(features) for _,features in rows}
        if samples & prints:
            raise ValueError("duplicate raw window across splits")
        samples.update(prints)
    labels={r['label'] for r,_ in a}
    evaluation={r['label'] for r,_ in b}
    if calibration:
        validation={r['label'] for r,_ in c}
        if len(labels)<2 or not labels<validation or not labels<evaluation:
            raise ValueError("calibration and test each require all known labels and additional unknown labels")
    elif len(labels)<2 or labels!=evaluation:
        raise ValueError("both splits need the same two or more labels")
    return a,b,[ch for ch in ALPHABET if ch in labels],a[0][0]['source'],c


def split(train,test,reader=read):
    return partition(train,test,reader)[:4]


def choose_gap(scores,labels,minimum):
    """Optimize known-label recall and unknown rejection equally on calibration only."""
    from model_converter.export import decision
    order,_,ties,gap=decision(scores,0)
    known=labels>=0
    unknown=~known
    if not known.any() or not unknown.any():
        raise ValueError('both known and unknown examples are required')
    best=None
    for cutoff in range(minimum,101):
        accept=(~ties)&(gap>=cutoff)
        hits=int(((order[:,0]==labels)&accept).sum())
        refused=int((unknown&~accept).sum())
        # Exact, deterministic ties: prefer fewer false accepts, then the lower cutoff.
        rank=(hits*int(unknown.sum())+refused*int(known.sum()),refused,-cutoff)
        if best is None or rank>best[0]:
            best=(rank,cutoff)
    return best[1]


def train(args,progress=None):
    import numpy as np
    import torch
    from torch import nn
    from model_converter.export import export,quantize,score,decision
    from model_training.network import network,perturb
    arch=getattr(args,'arch','cnn')
    min_gap=getattr(args,'min_gap',0)
    augment=getattr(args,'augment',False)
    if type(min_gap) is not int or not 0<=min_gap<=100 or type(augment) is not bool:
        raise ValueError("invalid training settings")
    torch.manual_seed(17)
    torch.set_num_threads(1)
    strokes=getattr(args,'strokes',False)
    if strokes:
        from emg_recorder.strokes import read_strokes
    a,b,labels,source,calibration=partition(args.train,args.test,read_strokes if strokes else read,
                                            getattr(args,'calibrate',None))
    def xy(rows):
        x=np.array([f for _,f in rows],dtype=np.int32).reshape(-1,8,8)
        y=np.array([labels.index(d['label']) if d['label'] in labels else -1 for d,_ in rows])
        return x,y
    x,y=xy(a)
    original=x,y
    v,t=xy(b)
    if augment:
        x=np.concatenate([x,perturb(x,31),perturb(x,32)])
        y=np.tile(y,3)
    model=network(arch,len(labels))
    optimizer=torch.optim.Adam(model.parameters(),lr=0.02)
    def data(arr):
        return torch.tensor(arr,dtype=torch.float32).transpose(1,2)/127
    inputs,targets=data(x),torch.from_numpy(y)
    for epoch in range(1,args.epochs+1):
        optimizer.zero_grad()
        loss=nn.functional.cross_entropy(model(inputs),targets)
        loss.backward()
        optimizer.step()
        if progress and (epoch==1 or epoch==args.epochs or epoch%5==0):
            progress(epoch,float(loss.detach()))
    conv=quantize(model[0 if arch=='cnn' else 1].weight)
    dense=quantize(model[-1].weight)
    depth=quantize(model[4].weight) if arch=='tcn' else None
    guard=None
    if calibration:
        from model_training.rejection import choose_radius,distances
        u,truth=xy(calibration)
        if augment:
            # Include perturbed validation clips, using independent random streams.
            u=np.concatenate([u,perturb(u,151,1.5),perturb(u,152,1.5)])
            truth=np.tile(truth,3)
        scores=score(u,conv,dense,depth)
        min_gap=choose_gap(scores,truth,min_gap)
        ranking,selected,_,_=decision(scores,min_gap)
        guard=choose_radius(*original,len(labels),u,truth,ranking[:,0],selected)
    known=t>=0
    order,accept,ties,_=decision(score(v,conv,dense,depth),min_gap)
    changed=perturb(v,81,1.5)
    stress,keep,_,_=decision(score(changed,conv,dense,depth),min_gap)
    gap_only=accept.copy()
    if guard is not None:
        radius,centers=guard
        accept &= distances(v,order[:,0],centers)<=radius
        keep &= distances(changed,stress[:,0],centers)<=radius
    ids=[ALPHABET.index(ch) for ch in labels]
    expected=np.where(accept,np.array(ids)[order[:,0]],-1)
    correct=(order[:,0]==t)&accept
    report=dict(features='stroke-v1' if strokes else 'window-v1',source=source,train_windows=len(a),eval_windows=len(b),labels=labels,
        arch=arch,min_gap=min_gap,augment=augment,training_examples=len(x),
        parameters=conv.size+dense.size+(depth.size if depth is not None else 0),
        macs=(2112 if arch=='cnn' else 1488)+dense.size,
        scratch_bytes=4*dense.shape[1],
        stress_top1=float(np.mean(((stress[:,0]==t)&keep)[known])),
        rejected_low=int((~gap_only & ~ties).sum()),coverage=float(accept.mean()),
        accepted_top1=float(correct.sum()/accept.sum()) if accept.any() else None,
        train_sessions=sorted({r['session'] for r,_ in a}),test_sessions=sorted({r['session'] for r,_ in b}),
        epochs=args.epochs,seed=17,torch=torch.__version__,numpy=np.__version__,
        fp32_top1=float(np.mean((model(data(v)).argmax(dim=1).numpy()==t)[known])),
        int8_top1=float(np.mean(correct[known])),
        int8_top3=float(np.mean(((order[:,:3]==t[:,None]).any(axis=1)&accept)[known])),
        rejected_ties=int(ties.sum()))
    if calibration:
        report['prototype_radius']=guard[0] if guard else None
        report['prototype_bytes']=2+len(labels)*64 if guard else 0
        report['rejected_distance']=int((gap_only & ~accept).sum())
        report['gap_only_unknown_accepted']=int((gap_only&~known).sum())
        report['gap_only_known_correct']=int(((order[:,0]==t)&gap_only).sum())
        report['calibration_sessions']=sorted({r['session'] for r,_ in calibration})
        report['calibration_examples']=len(calibration)
        report['calibration_with_augmentation']=len(u)
        report['stress_unknown_accepted']=int((keep&~known).sum())
        report['unknown_test']=dict(total=int((~known).sum()),accepted=int((accept&~known).sum()),
                                    false_accept_rate=float(accept[~known].mean()))
    report['per_label']=[]
    for index,label in enumerate(labels):
        mask=t==index
        report['per_label'].append(dict(label=label,total=int(mask.sum()),
            correct=int(((expected==ids[index])&mask).sum())))
    args.out.mkdir(parents=True,exist_ok=False)
    export(args.out/'weights.hpp',ids,conv,dense,source=='mock',min_gap,depth,strokes,guard)
    with (args.out/'evaluation.json').open('x') as f:
        json.dump(report,f,ensure_ascii=False,indent=2)
    with (args.out/'vectors.txt').open('x') as f:
        for (d,feat),pred in zip(b,expected):
            print(int(pred),*feat,file=f)
            for seq,us,adc in d.get('packets',()):
                print(seq,us,*adc,file=f)
    if progress is None:
        print(json.dumps(report,ensure_ascii=False))
    return report
