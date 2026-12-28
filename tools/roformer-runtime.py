"""Build the variable-context CPU graph and mixed FP16 GPU companion.

Input is the 16-group output of prepare-roformer.py. Requires onnx and numpy.
Float operators are kept for L2 normalization and rotary angles. The GPU
weights are dequantized from the distributed uint8 graph. Activations no
longer pass through CPU-only DynamicQuantizeLinear / MatMulInteger pairs.
This changes rounding and predictions. It does not restore original weights.
"""
import argparse
from pathlib import Path
import numpy as np
import onnx as ox
from onnx import TensorProto as T, helper as h, numpy_helper as nh

def half_graph(g):
    weights={w.name:w for w in g.initializer}
    producers={k:n for n in g.node for k in n.output}
    nodes=[]
    converted=0
    def producer(name):
        return producers[name].op_type if name in producers else ''
    def data(name):
        return nh.to_array(weights[name]).astype('float32')
    def cast(v,dtype):
        output=v+('_f32' if dtype==T.FLOAT else '_f16')
        if output not in casts:
            nodes.append(h.make_node('Cast',[v],[output],name='cast_'+output,to=dtype))
            casts.add(output)
        return output
    casts=set()
    for n in g.node:
        if n.op_type in ('DynamicQuantizeLinear','MatMulInteger','Cast'):continue
        if n.op_type=='Mul' and producer(n.input[0])=='DynamicQuantizeLinear':continue
        if n.op_type=='Mul' and producer(n.input[0])=='Cast':
            mat=producers[producers[n.input[0]].input[0]]
            scale=producers[n.input[1]]
            if mat.op_type!='MatMulInteger' or scale.op_type!='Mul':raise ValueError(n.name)
            act=producers[mat.input[0]]
            if act.op_type!='DynamicQuantizeLinear' or scale.input[0]!=act.output[1] or mat.input[2]!=act.output[2]:
                raise ValueError('Unrecognized quantization block')
            w=(data(mat.input[1])-data(mat.input[3]))*data(scale.input[1])
            name=mat.input[1]+'_half'
            if name not in weights:
                weights[name]=nh.from_array(w.astype(np.float16),name)
            nodes.append(h.make_node('MatMul',[act.input[0],name],list(n.output),name=n.name+'_fp16'))
            converted+=1
            continue
        if n.op_type=='ReduceL2' or (n.op_type=='Div' and producer(n.input[1])=='Expand'):
            n.input[0]=cast(n.input[0],T.FLOAT)
        if n.op_type in ('Cos','Sin') or (n.op_type=='Div' and producer(n.input[1])=='Expand'):
            original=n.output[0]
            n.output[0]=original+'_wide'
            nodes.extend([n,h.make_node('Cast',[n.output[0]],[original],to=T.FLOAT16,name='half_'+original)])
        else:nodes.append(n)
    if converted!=306:raise ValueError('Expected 306 quantized multiplications')
    used={v for n in nodes for v in n.input}
    del g.node[:]
    g.node.extend(nodes)
    selected=[]
    for name,w in weights.items():
        if name not in used:continue
        # The epsilon must not underflow to zero on silence.
        if w.data_type==T.FLOAT and name not in ('val_67','einsum'):
            w=nh.from_array(nh.to_array(w).astype(np.float16),name)
        selected.append(w)
    del g.initializer[:]
    g.initializer.extend(selected)
    for t in (g.input[0],g.output[0]):t.type.tensor_type.elem_type=T.FLOAT16

def context(g):
    # Setting an ORT free dimension override at session construction allows
    # shape folding while keeping a single set of weights for 2, 4 and 8 s.
    head=[h.make_node('Shape',[g.input[0].name],['context'],start=1,end=2,name='time_steps')]
    extra=[nh.from_array(np.array([0],np.int64),'ctx_zero')]
    dims=0
    for t in g.initializer:
        key=t.name
        if t.data_type==T.INT64:
            a=nh.to_array(t)
            if not np.any(a==801):continue
            t.name=key+'_fixed'
            extra.append(nh.from_array(a==801,key+'_mask'))
            head.append(h.make_node('Where',[key+'_mask','context',t.name],[key],name=key+'_select'))
            dims+=1
        elif key=='einsum':
            if list(t.dims)!=[801,32]:raise ValueError('Rotary shape')
            t.name=key+'_full'
            head.append(h.make_node('Slice',[t.name,'ctx_zero','context','ctx_zero'],[key],name='rotary_window'))
    if dims!=24:raise ValueError(f'Unexpected shape constants {dims}')
    g.initializer.extend(extra)
    del g.value_info[:]
    orig=list(g.node)
    del g.node[:]
    g.node.extend(head+orig)
    for t in (g.input[0],g.output[0]):
        for d in t.type.tensor_type.shape.dim:
            if d.dim_value==801:d.dim_param='frames'

def prepare(source,dest,half):
    m=ox.load(source)
    if half:half_graph(m.graph)
    context(m.graph)
    m.producer_name='Auralis'
    m.producer_version='1.2'
    h.set_model_props(m,{'auralis.context':'201,401,801','auralis.precision':'fp16-mixed' if half else 'uint8-dynamic'})
    ox.checker.check_model(m)
    dest.parent.mkdir(parents=True,exist_ok=True)
    with dest.open('xb') as f:f.write(m.SerializeToString())
    print(dest,len(m.graph.node),dest.stat().st_size)
if __name__=='__main__':
    parser=argparse.ArgumentParser(description=__doc__)
    parser.add_argument('source',type=Path)
    parser.add_argument('directory',type=Path)
    parser.add_argument('--variant',choices=['all','cpu','gpu'],default='all')
    args=parser.parse_args()
    for gpu in (False,True):
        if args.variant in ('all','gpu' if gpu else 'cpu'):
            prepare(args.source,args.directory/('bs-roformer.fp16.onnx' if gpu else 'bs-roformer.onnx'),gpu)
