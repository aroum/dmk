"""Train a makes-sense S1 or S2 model on Russian lines and export INT8 weights."""

import argparse
import hashlib
from pathlib import Path
import re
import struct
import time
import zipfile

import random
import mlx.core as mx
import mlx.nn as nn
import mlx.optimizers as optim

# makes-sense shapes: width, layers, attention heads, feed-forward width.
SIZES = {"s1": (48, 6, 4, 128), "s2": (96, 6, 6, 256)}
CONTEXT = 64
SYMBOLS = "\0" + "".join(chr(ord("а") + i) for i in range(32)) + " " + "\1\2\3'.,?!-"
BOS, EOS, UNKNOWN = 34, 35, 36
VOCAB = len(SYMBOLS)


class Block(nn.Module):
    def __init__(self, width, heads, hidden):
        super().__init__()
        self.width = width
        self.heads = heads
        self.attention_norm = nn.RMSNorm(width, eps=1e-6)
        self.qkv = nn.Linear(width, 3 * width, bias=False)
        self.out = nn.Linear(width, width, bias=False)
        self.ffn_norm = nn.RMSNorm(width, eps=1e-6)
        self.gate_up = nn.Linear(width, 2 * hidden, bias=False)
        self.down = nn.Linear(hidden, width, bias=False)

    def __call__(self, x):
        batch, steps, _ = x.shape
        q, k, v = mx.split(self.qkv(self.attention_norm(x)), 3, axis=-1)

        def heads(projected):
            return projected.reshape(batch, steps, self.heads, self.width // self.heads).transpose(0, 2, 1, 3)

        q = mx.fast.rope(heads(q), self.width // self.heads, traditional=False, base=100.0, scale=1, offset=0)
        k = mx.fast.rope(heads(k), self.width // self.heads, traditional=False, base=100.0, scale=1, offset=0)
        mixed = mx.fast.scaled_dot_product_attention(q, k, heads(v), scale=(self.width // self.heads) ** -0.5,
                                                     mask="causal")
        x = x + self.out(mixed.transpose(0, 2, 1, 3).reshape(batch, steps, self.width))
        gate, up = mx.split(self.gate_up(self.ffn_norm(x)), 2, axis=-1)
        return x + self.down(nn.silu(gate) * up)


class Student(nn.Module):
    def __init__(self, size):
        super().__init__()
        self.size = size
        width, layers, heads, hidden = SIZES[size]
        self.embed = nn.Embedding(VOCAB, width)
        self.layers = [Block(width, heads, hidden) for _ in range(layers)]
        self.norm = nn.RMSNorm(width, eps=1e-6)
        self.embed.weight = mx.random.normal(self.embed.weight.shape) * 0.02
        for layer in self.layers:
            for linear in (layer.qkv, layer.out, layer.gate_up, layer.down):
                linear.weight = mx.random.normal(linear.weight.shape) * 0.02

    def __call__(self, tokens):
        x = self.embed(tokens)
        for layer in self.layers:
            x = layer(x)
        return self.embed.as_linear(self.norm(x))

    def packed(self):
        tables = [self.embed.weight]
        for layer in self.layers:
            tables.extend((layer.attention_norm.weight, *mx.split(layer.qkv.weight, 3), layer.out.weight,
                           layer.ffn_norm.weight, *mx.split(layer.gate_up.weight, 2), layer.down.weight))
        tables.append(self.norm.weight)
        width, layers, heads, hidden = SIZES[self.size]
        if self.size == "s1":
            header = struct.pack("<4s8Bf", b"MKS1", VOCAB, width, layers, heads, hidden, CONTEXT, 0, 0, 100)
        else:
            header = struct.pack("<4s4BHHf", b"MKS2", VOCAB, width, layers, heads, hidden, CONTEXT, 100)
        blob = bytearray(header)
        for table in tables:
            table = table.astype(mx.float32)
            peak = max(mx.max(mx.abs(table)).item(), 1e-12)
            candidates = [(peak * fraction / 2540, mx.clip(mx.round(table / (peak * fraction / 2540)), -127, 127))
                          for fraction in range(10, 21)]
            scale, weights = min(candidates, key=lambda x: mx.sum((table - x[0] * x[1]) ** 2).item())
            blob.extend(struct.pack("<f", scale))
            blob.extend(bytes(value & 255 for value in weights.flatten().astype(mx.int8).tolist()))
        return blob


def corpus(path, output, char_limit):
    alphabet = {char: i for i, char in enumerate(SYMBOLS)}
    train, heldout = bytearray(), bytearray()
    count = 0
    with zipfile.ZipFile(path) as archive:
        with archive.open(next(name for name in archive.namelist() if name.endswith(".txt"))) as source, (
            output / "heldout.txt"
        ).open("w", encoding="utf-8") as validation:
            for raw in source:
                line = re.sub(r"\s+", " ", raw.decode("utf-8", errors="ignore").lower().replace("ё", "е")).strip()
                letters = sum("а" <= c <= "я" for c in line)
                if letters < 8 or 2 * letters < len(line):
                    continue
                count += 1
                tokens = bytes([BOS, *(alphabet.get(c, UNKNOWN) for c in line), EOS])
                if int.from_bytes(hashlib.blake2s(line.encode(), digest_size=2).digest(), "little") % 50 == 0:
                    heldout.extend(tokens)
                    validation.write(line + "\n")
                else:
                    train.extend(tokens)
                if len(train) >= char_limit:
                    break
    print(f"corpus lines={count} train_tokens={len(train)} heldout_tokens={len(heldout)}", flush=True)
    return train, heldout


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("corpus", type=Path)
    parser.add_argument("output", type=Path)
    parser.add_argument("--size", choices=SIZES, default="s1")
    parser.add_argument("--steps", type=int, default=600)
    parser.add_argument("--chars", type=int, default=12000000)
    parser.add_argument("--batch", type=int, default=32)
    args = parser.parse_args()
    args.output.mkdir(parents=True, exist_ok=True)
    mx.random.seed(2040)
    rng = random.Random(2040)
    train, heldout = corpus(args.corpus, args.output, args.chars)
    model = Student(args.size)
    from mlx.utils import tree_flatten
    print(f"device={mx.default_device()} parameters={sum(p.size for _, p in tree_flatten(model.parameters()))}", flush=True)
    optimizer = optim.AdamW(learning_rate=0.002)
    optimizer.init(model.trainable_parameters())

    def loss(model, x):
        return nn.losses.cross_entropy(model(x[:, :-1]), x[:, 1:]).mean()

    loss_and_grad = nn.value_and_grad(model, loss)
    state = [model.state, optimizer.state]

    def train_step(x):
        value, gradients = loss_and_grad(model, x)
        gradients, _ = optim.clip_grad_norm(gradients, max_norm=1.0)
        optimizer.update(model, gradients)
        return value

    compiled_step = mx.compile(train_step, inputs=state, outputs=state)

    def batch(tokens, random_source):
        starts = [random_source.randrange(len(tokens) - CONTEXT) for _ in range(args.batch)]
        return mx.array([list(tokens[start:start + CONTEXT + 1]) for start in starts], dtype=mx.uint32)

    validation = [batch(heldout, random.Random(i)) for i in range(8)]
    started = time.monotonic()
    for step in range(1, args.steps + 1):
        value = compiled_step(batch(train, rng))
        mx.eval(state, value)
        if step == 1 or step % 100 == 0 or step == args.steps:
            eval_loss = mx.mean(mx.stack([loss(model, inputs) for inputs in validation])).item()
            seconds = time.monotonic() - started
            print(f"step={step} train={value.item():.4f} validation={eval_loss:.4f} seconds={seconds:.1f}", flush=True)
            blob = model.packed()
            (args.output / f"{args.size}-russian.mk{args.size}").write_bytes(blob)
            model.save_weights(str(args.output / f"{args.size}-russian.safetensors"))


if __name__ == "__main__":
    main()
