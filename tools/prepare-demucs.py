"""Adapt the CC BY-NC 4.0 MrCitron/htdemucs export for Auralis.

Keep the network weights, preprocessing statistics and two decoders. The
native FFTW frontend consumes and reconstructs complex spectra. No training
or Python packages are required. Accepts only the documented ONNX layout.
"""
import argparse
from pathlib import Path


def varint(b, i):
    n = shift = 0
    while i < len(b) and shift <= 63:
        v = b[i]
        i += 1
        n |= (v & 127) << shift
        if v < 128:
            return n, i
        shift += 7
    raise ValueError("invalid protobuf integer")


def fields(b):
    i = 0
    while i < len(b):
        start = i
        k, i = varint(b, i)
        kind = k & 7
        if kind == 0:
            value, i = varint(b, i)
        else:
            if kind == 2:
                size, i = varint(b, i)
            elif kind in (1, 5):
                size = 8 if kind == 1 else 4
            else:
                raise ValueError("unexpected protobuf field")
            value = b[i:i+size]
            i += size
        if i > len(b):
            raise ValueError("invalid ONNX message length")
        yield k >> 3, value, b[start:i]


def get(message, field):
    return [v for k, v, _ in fields(message) if k == field]


def enc(value):
    if value < 128:
        return bytes([value])
    return bytes([128 | (value & 127)]) + enc(value >> 7)


def tag(key, value):
    if isinstance(value, int):
        return enc(key << 3) + enc(value)
    return enc(key * 8 + 2) + enc(len(value)) + bytes(value)


def tensor(field, name, dims):
    shape = b''.join(tag(1, tag(1, n)) for n in dims)
    return tag(field, tag(1, name) + tag(2, tag(1, tag(1, 1) + tag(2, shape))))


def adapt(source, destination):
    original = memoryview(source.read_bytes())
    graph, = get(original, 7)
    inputs = {b'input': [1, 2, 343980], b'/model/Cast_3_output_0': [1, 4, 2048, 336]}
    outputs = {b'/model/Add_3_output_0': [1, 4, 4, 2048, 336],
               b'/model/Add_5_output_0': [1, 4, 2, 343980]}
    required = set(outputs)
    nodes = []
    for node in reversed(get(graph, 1)):
        targets = set(map(bytes, get(node, 2)))
        if not targets.intersection(required) or targets.intersection(inputs):
            continue
        nodes.append(node)
        required -= targets
        required.update(x for x in map(bytes, get(node, 1)) if x)
    weights = []
    for param in get(graph, 5):
        name = bytes(get(param, 8)[0])
        if name in required:
            required.remove(name)
            weights.append(param)
    if required != set(inputs) or not weights or len(nodes) < 3500:
        raise ValueError("expected MrCitron standard HTDemucs ONNX export")
    root = bytearray()
    for v in reversed(nodes):
        root.extend(tag(1, v))
    root.extend(tag(2, b'Auralis HTDemucs - native STFT'))
    for p in weights:
        root.extend(tag(5, p))
    for n, dims in inputs.items():
        root.extend(tensor(11, n, dims))
    for n, dims in outputs.items():
        root.extend(tensor(12, n, dims))
    with destination.open('xb') as out:
        for k, _, raw in fields(original):
            if k == 7:
                out.write(tag(7, root))
            elif k == 6:
                out.write(tag(6, b'HTDemucs, MrCitron ONNX export, CC BY-NC 4.0. Auralis adaptation uses FFTW.'))
            else:
                out.write(raw)
    print(len(nodes), 'nodes,', len(weights), 'initializers')


if __name__ == '__main__':
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('source', type=Path)
    parser.add_argument('destination', type=Path)
    args = parser.parse_args()
    adapt(args.source, args.destination)
