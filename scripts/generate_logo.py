#!/usr/bin/env python3
"""Bake the checked-in SVG paths into ImDrawList meshes; no runtime SVG dependency."""
import argparse
import hashlib
import math
from pathlib import Path
import re
import xml.etree.ElementTree as ET

ROOT = Path(__file__).resolve().parents[1]
ASSETS = ROOT / "assets/logo"
HEADER = ROOT / "app/src/main/cpp/ui/ui_logo_data.h"
TOLERANCE = 0.025


def flatten(data):
    tokens = re.findall(r"[A-Za-z]|[-+]?(?:\d*\.\d+|\d+\.?\d*)(?:[eE][-+]?\d+)?", data)
    contours, points, current = [], [], (0.0, 0.0)
    i = 0

    def number():
        nonlocal i
        value = float(tokens[i])
        i += 1
        return value

    def curve(a, b, c, d, depth=0):
        dx, dy = d[0] - a[0], d[1] - a[1]
        length = math.hypot(dx, dy)
        error = max(abs(dx * (p[1] - a[1]) - dy * (p[0] - a[0]))
                    for p in (b, c)) / max(length, 1e-12)
        if depth >= 12 or (length > 0 and error <= TOLERANCE):
            points.append(d)
            return
        def mid(p, q):
            return ((p[0] + q[0]) / 2, (p[1] + q[1]) / 2)
        ab, bc, cd = mid(a, b), mid(b, c), mid(c, d)
        abc, bcd = mid(ab, bc), mid(bc, cd)
        m = mid(abc, bcd)
        curve(a, ab, abc, m, depth + 1)
        curve(m, bcd, cd, d, depth + 1)

    while i < len(tokens):
        if tokens[i].isalpha():
            command = tokens[i]
            i += 1
        if command == "M":
            if points:
                raise ValueError("Expected a closed SVG contour")
            current = (number(), number())
            points = [current]
            command = "L"
        elif command == "L":
            current = (number(), number())
            points.append(current)
        elif command == "H":
            current = (number(), current[1])
            points.append(current)
        elif command == "V":
            current = (current[0], number())
            points.append(current)
        elif command == "C":
            b, c, d = (number(), number()), (number(), number()), (number(), number())
            curve(current, b, c, d)
            current = d
        elif command == "Z":
            if math.dist(points[0], points[-1]) < 1e-8:
                points.pop()
            contours.append(points)
            current, points = points[0], []
            command = None
        else:
            raise ValueError(f"Unsupported SVG command: {command}")
    if points:
        raise ValueError("Unclosed SVG path")
    return contours


def area(points):
    return sum(a[0] * b[1] - b[0] * a[1] for a, b in zip(points, points[1:] + points[:1])) / 2


def contains(points, p):
    inside = False
    for a, b in zip(points, points[1:] + points[:1]):
        if (a[1] > p[1]) != (b[1] > p[1]):
            x = a[0] + (p[1] - a[1]) * (b[0] - a[0]) / (b[1] - a[1])
            if p[0] < x:
                inside = not inside
    return inside


def triangulate(contours):
    # Horizontal trapezoids handle holes without filling the counter of the letter о.
    levels = sorted({p[1] for contour in contours for p in contour})
    edges = [(a, b) for contour in contours
             for a, b in zip(contour, contour[1:] + contour[:1]) if abs(a[1] - b[1]) > 1e-9]
    vertices, indices, lookup = [], [], {}

    def vertex(p):
        key = tuple(round(v, 7) for v in p)
        if key not in lookup:
            lookup[key] = len(vertices)
            vertices.append(p)
        return lookup[key]

    def at(edge, y):
        a, b = edge
        return (a[0] + (y - a[1]) * (b[0] - a[0]) / (b[1] - a[1]), y)

    for lo, hi in zip(levels, levels[1:]):
        if hi - lo < 1e-8:
            continue
        mid = (lo + hi) / 2
        active = sorted((edge for edge in edges if min(edge[0][1], edge[1][1]) < mid < max(edge[0][1], edge[1][1])),
                        key=lambda edge: at(edge, mid)[0])
        if len(active) % 2:
            raise ValueError("Odd SVG scanline intersection count")
        for left, right in zip(active[::2], active[1::2]):
            quad = [at(left, lo), at(right, lo), at(right, hi), at(left, hi)]
            for tri in ((quad[0], quad[1], quad[2]), (quad[0], quad[2], quad[3])):
                if abs(area(list(tri))) > 1e-10:
                    indices.extend(vertex(p) for p in tri)
    expected = 0
    for contour in contours:
        depth = sum(contains(other, contour[0]) for other in contours if other is not contour)
        expected += abs(area(contour)) * (-1 if depth % 2 else 1)
    actual = sum(abs(area([vertices[i] for i in indices[n:n + 3]])) for n in range(0, len(indices), 3))
    # The official favicon retraces the blue/white seam with slightly different
    # cubic coordinates; allow that tiny overlap while still checking holes.
    if not math.isclose(actual, expected, rel_tol=3e-4, abs_tol=1e-5):
        raise ValueError(f"SVG mesh area mismatch: {actual} != {expected}")
    return vertices, indices


def number(n):
    text = f"{n:.6f}".rstrip("0").rstrip(".")
    return (text if "." in text else text + ".0") + "f"


def generate():
    lines = ["// Generated by scripts/generate_logo.py from assets/logo/*.svg. Do not edit.",
             "#pragma once", "namespace ui { namespace logo_data {",
             "struct Point { float x, y; };",
             "struct Path { const Point* vertices; const unsigned short* indices; int vertexCount, indexCount; ImU32 color; };",
             "struct Edge { Point a, b, outward; ImU32 color; };",
             "struct Mesh { const Path* paths; int pathCount; const Edge* edges; int edgeCount; float width, height; };"]
    for name in ("symbol", "wordmark"):
        data = (ASSETS / f"{name}.svg").read_bytes()
        svg = ET.fromstring(data)
        _, _, width, height = map(float, svg.attrib["viewBox"].split())
        lines.append(f"// {name}.svg SHA-256: {hashlib.sha256(data).hexdigest()}")
        paths, edges = [], []
        for index, element in enumerate(svg.findall("{http://www.w3.org/2000/svg}path")):
            contours = flatten(element.attrib["d"])
            vertices, indices = triangulate(contours)
            if len(vertices) >= 65536:
                raise ValueError("Logo path exceeds 16-bit mesh index range")
            color = element.attrib["fill"]
            r, g, b = (255, 255, 255) if color == "white" else tuple(int(color[i:i + 2], 16) for i in (1, 3, 5))
            alpha = round(255 * float(element.attrib.get("opacity", 1)))
            rgba = f"IM_COL32({r}, {g}, {b}, {alpha})"
            prefix = f"{name}{index}"
            lines.append(f"static const Point {prefix}Vertices[] = {{")
            lines += ["    " + ", ".join("{" + number(x) + ", " + number(y) + "}" for x, y in vertices[n:n + 4]) + ","
                      for n in range(0, len(vertices), 4)]
            lines.append("};")
            lines.append(f"static const unsigned short {prefix}Indices[] = {{")
            lines += ["    " + ", ".join(map(str, indices[n:n + 24])) + "," for n in range(0, len(indices), 24)]
            lines.append("};")
            paths.append(f"    {{{prefix}Vertices, {prefix}Indices, {len(vertices)}, {len(indices)}, {rgba}}},")
            # Fade only along actual SVG boundaries, never along internal triangle edges.
            for contour in contours:
                depth = sum(contains(other, contour[0]) for other in contours if other is not contour)
                sign = (1 if area(contour) > 0 else -1) * (-1 if depth % 2 else 1)
                for a, b in zip(contour, contour[1:] + contour[:1]):
                    dx, dy = b[0] - a[0], b[1] - a[1]
                    length = math.hypot(dx, dy)
                    if length > 1e-7:
                        edges.append((a, b, (sign * dy / length, -sign * dx / length), rgba))
        lines += [f"static const Path {name}Paths[] = {{", *paths, "};", f"static const Edge {name}Edges[] = {{"]
        for a, b, normal, color in edges:
            points = ", ".join("{" + number(x) + ", " + number(y) + "}" for x, y in (a, b, normal))
            lines.append(f"    {{{points}, {color}}},")
        lines += ["};", f"static const Mesh {name} = {{{name}Paths, {len(paths)}, {name}Edges, {len(edges)}, {number(width)}, {number(height)}}};"]
    return "\n".join(lines + ["} }", ""])


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--check", action="store_true")
    args = parser.parse_args()
    output = generate()
    if args.check:
        if not HEADER.exists() or HEADER.read_text() != output:
            raise SystemExit("SVG logo header is stale: run python3 scripts/generate_logo.py")
        print("SVG logo meshes match source paths; contour areas verified")
    else:
        HEADER.write_text(output)
        print(f"Generated {HEADER.relative_to(ROOT)} ({len(output)} bytes)")
