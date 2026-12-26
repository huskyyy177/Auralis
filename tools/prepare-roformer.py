"""Tile BS-RoFormer ep317 attention by independent band groups.

Usage: python prepare-roformer.py bs_roformer_ep317_sdr12.9755_quantized_uint8.onnx bs-roformer.onnx
The exported weights, complete 801-frame context, logits and normalization
axis stay unchanged. Splitting by band avoids a 1.27 GB tensor per layer.
"""
import argparse
from pathlib import Path
from runpy import run_path

proto = run_path(str(Path(__file__).with_name("prepare-demucs.py")))
get, tag, fields = (proto[k] for k in ("get", "tag", "fields"))


def op(kind, inputs, outputs, **attrs):
    data = b"".join(tag(1, x) for x in inputs) + b"".join(tag(2, x) for x in outputs)
    data += tag(3, b"auralis_" + outputs[0]) + tag(4, kind)
    for name, value in attrs.items():
        data += tag(5, tag(1, name.encode()) + tag(3, value) + tag(20, 2))
    return tag(1, data)


def tile(before, softmax, after, identifier):
    q, k = get(before, 1)
    v = get(after, 1)[1]
    num = 16
    prefix = f"band_{identifier}_".encode()
    out = []
    def splits(code, tensor):
        parts = [prefix + code + str(i).encode() for i in range(num)]
        out.append(op(b"Split", [tensor], parts, axis=0, num_outputs=num))
        return parts
    query = splits(b"q", q)
    key = splits(b"k", k)
    value = splits(b"v", v)
    groups = []
    for i in range(num):
        token = prefix + str(i).encode()
        out.append(op(b"MatMul", [query[i], key[i]], [token+b"logits"]))
        out.append(op(b"Softmax", [token+b"logits"], [token+b"p"], axis=3))
        out.append(op(b"MatMul", [token+b"p", value[i]], [token+b"out"]))
        groups.append(token+b"out")
    out.append(op(b"Concat", groups, [bytes(get(after, 2)[0])], axis=0))
    return b"".join(out)


def adapt(source, dest):
    data = memoryview(source.read_bytes())
    graph, = get(data, 7)
    nodes = get(graph, 1)
    kinds = [bytes(get(n, 4)[0]) for n in nodes]
    by_name = {bytes(get(x, 1)[0]): x for x in get(graph, 13)}
    replace, removed = {}, set()
    for i, kind in enumerate(kinds):
        if kind != b"Softmax":
            continue
        before, exp, after = nodes[i-1:i+2]
        logit = bytes(get(before, 2)[0])
        shape = get(get(get(by_name[logit], 2)[0], 1)[0], 2)[0]
        sizes = [get(d, 1)[0] for d in get(shape, 1)]
        if sizes != [62, 8, 801, 801]:
            continue
        if (kinds[i-1] != b'MatMul' or kinds[i+1] != b'MatMul' or
                get(before, 2) != get(exp, 1) or get(exp, 2)[0] != get(after, 1)[0]):
            raise ValueError("unsupported attention topology")
        removed.update((logit, bytes(get(exp, 2)[0])))
        replace[i-1] = tile(before, exp, after, i)
        replace[i] = replace[i+1] = b''
    if len(replace) != 36:
        raise ValueError("expected 12 temporal attention layers")
    out = bytearray()
    for i, node in enumerate(nodes):
        if i in replace:
            out += replace[i]
        else:
            out += tag(1, b''.join(bytes(raw) for k, _, raw in fields(node) if k != 9))
    for k, value, raw in fields(graph):
        if k == 1 or (k == 13 and bytes(get(value, 1)[0]) in removed):
            continue
        out += raw
    with dest.open('xb') as output:
        for k, _, raw in fields(data):
            output.write(tag(7, out) if k == 7 else raw)
    print("ep317, 12 temporal layers, 16 groups per layer")


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("original", type=Path)
    parser.add_argument("destination", type=Path)
    args = parser.parse_args()
    adapt(args.original, args.destination)
