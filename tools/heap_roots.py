#!/usr/bin/env python3
"""heap_roots.py FILE [CLASS..]: the shortest way from a root to each cell of a class, from the dump that YOZORA_HEAP_DUMP asks for. shows what keeps a closed page"""
import collections
import json
import sys


def main():
    dump = json.load(open(sys.argv[1], errors="replace"))
    wanted = sys.argv[2:] or ["Window", "HTMLDocument"]
    nodes, classes, labels = dump["nodes"], dump["nodeClassNames"], dump["labels"]
    name = lambda index: labels[index] if index < len(labels) else ""
    cells = {nodes[i]: (classes[nodes[i + 2]], name(nodes[i + 4])) for i in range(0, len(nodes), 7)}
    roots = collections.defaultdict(set)
    for i in range(0, len(dump["roots"]), 3):
        cell, kind, reason = dump["roots"][i:i + 3]
        roots[cell].add((name(kind), name(reason)))
    ways = collections.defaultdict(list)
    for i in range(0, len(dump["edges"]), 4):
        start, end, kind, data = dump["edges"][i:i + 4]
        ways[start].append((end, dump["edgeTypes"][kind], data))
    before = dict.fromkeys(roots)
    queue = collections.deque(roots)
    while queue:
        cell = queue.popleft()
        for end, kind, data in ways[cell]:
            if end not in before:
                before[end] = (cell, kind, data)
                queue.append(end)
    print(len(cells), "cells,", collections.Counter(c for c, _ in cells.values()).most_common(12))
    for cell, (kind, label) in cells.items():
        if kind not in wanted:
            continue
        print(f"\n{kind} {cell} {label[:120]}")
        step = cell
        for _ in range(30):
            came = before.get(step)
            if not came:
                print("   root", sorted(roots.get(step, [])))
                break
            start, how, data = came
            text = dump["edgeNames"][data] if how in ("Property", "Variable") and data < len(dump["edgeNames"]) else data
            print(f"   {how} {text} of {cells[start][0]} {start} {cells[start][1][:80]}")
            step = start


main()
