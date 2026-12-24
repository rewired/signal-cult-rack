"""Translate the panel subset of NanoVG to self-contained SVG geometry."""

from math import cos, sin, pi
from html import escape


def n(x):
    return str(round(x, 4)).removesuffix(".0")


def color(values):
    return "#" + "".join(f"{round(v * 255):02x}" for v in values[: 3 if values[3] == 1 else 4])


def drawing(lines, prefix, artwork, fonts, replace_text=lambda text: text):
    out, stack, shapes = [], [], []
    state = dict(
        Fill="#fff", Stroke="#000", StrokeWidth=1, FontSize=12, TextAlign=65, LineCap=0, clip=""
    )
    gradients = {}
    for index, line in enumerate(lines):
        op, *args = line.split()
        matrix = list(map(float, args[:6]))
        a, b, c, d, x, y = matrix
        values = list(map(float, args[6:9] if op == "Text" else args[6:]))
        m = " ".join(map(n, matrix))
        tr = "" if m == "1 0 0 1 0 0" else f' transform="matrix({m})"'
        if op == "Save":
            stack.append(state.copy())
        elif op == "PanelIcon":
            # Keep all contours of a symbol together so counters remain open.
            state["panel_icon"] = True
            ink = color([v / 255 for v in values[:4]])
            points = iter(values[4:])
            curves = []
            for count in points:
                if count < 1 or (count - 1) % 3:
                    raise ValueError("Invalid NanoSVG cubic path")
                curves.append(f"M{n(next(points))} {n(next(points))}")
                for _ in range((int(count) - 1) // 3):
                    curves.append("C" + " ".join(n(next(points)) for _ in range(6)))
                curves.append("Z")
            out.append(f'<path class="panel-icon" d="{"".join(curves)}"{tr} fill="{ink}" fill-rule="evenodd"/>')
        elif op == "Restore":
            symbol = state.get("panel_icon")
            state = stack.pop()
            # Rack's SVG draw is outside NanoVG. Its final transform identifies the brand asset.
            if not symbol and b == c == 0 and 0 < a < 0.3 and a == d:
                key = (
                    "logo"
                    if abs(a - 30 / 432) < 0.0001
                    else "custom"
                    if abs(a - 30 / 108) < 0.0001
                    else "mark"
                )
                out.append(artwork(key, x, y, a))
        elif op in (
            "LineCap",
            "StrokeWidth",
            "FontSize",
            "TextAlign",
            "FontFaceId",
            "TextLetterSpacing",
        ):
            state[op] = values[0]
        elif op.endswith("Color"):
            state[op[:-5]] = color(values)
        elif op == "FillPaint":
            if tuple(args[6:]) not in gradients:
                name = f"{prefix}g{index}"
                gradients[tuple(args[6:])] = f"url(#{name})"
                u, v, h, k, r, length = values[10:]
                if r:
                    tag = "radialGradient"
                    attrs = f'cx="{n(h)}" cy="{n(k)}" r="{n(r + length / 2)}"'
                else:
                    tag = "linearGradient"
                    h += u * 100000
                    k += v * 100000
                    attrs = (
                        f'x1="{n(h)}" y1="{n(k)}" x2="{n(h + u * length)}" y2="{n(k + v * length)}"'
                    )
                out.append(
                    f'<{tag} id="{name}" gradientUnits="userSpaceOnUse" {attrs}>'
                    f'<stop stop-color="{color(values)}"/><stop offset="1" stop-color="{color(values[4:])}"/></{tag}>'
                )
            state["Fill"] = gradients[tuple(args[6:])]
        elif op == "BeginPath":
            shapes, path = [], []
        elif op in ("Rect", "RoundedRect", "Scissor", "IntersectScissor"):
            left, top, w, h, *rad = values
            rect = f'<rect x="{n(min(left, left + w))}" y="{n(min(top, top + h))}" width="{n(abs(w))}" height="{n(abs(h))}" rx="{n(rad[0] if rad else 0)}"'
            if op in ("Scissor", "IntersectScissor"):
                key = f"{prefix}c{index}"
                out.append(f'<clipPath id="{key}">{rect}{tr}/></clipPath>')
                state["clip"] = key
            else:
                shapes.append(rect)
        elif op == "ResetScissor":
            state["clip"] = ""
        elif op == "Circle":
            shapes.append('<circle cx="{}" cy="{}" r="{}"'.format(*map(n, values)))
        elif op in ("MoveTo", "LineTo", "ClosePath"):
            path.append(("Z" if op == "ClosePath" else op[0]) + " ".join(map(n, values)))
        elif op == "Arc":
            cx, cy, r, start, end, direction = values
            cw = direction == 2
            span = (end - start if cw else start - end) % (2 * pi)
            path.append(
                f"M{n(cx + r * cos(start))} {n(cy + r * sin(start))}A{n(r)} {n(r)} 0 {int(span > pi)} {int(cw)} {n(cx + r * cos(end))} {n(cy + r * sin(end))}"
            )
        elif op in ("Fill", "Stroke", "Text"):
            elements = []
            if op == "Text":
                if len(args) < 10:
                    continue
                text = bytes.fromhex(args[9]).decode("utf8", errors="replace")
                label = replace_text(text)
                if not label.strip():
                    continue
                tx, ty, width = values
                align = int(state["TextAlign"])
                anchor = "middle" if align & 2 else "end" if align & 4 else "start"
                family, size, offset = fonts.metrics(
                    state["FontFaceId"], label, state["FontSize"], align
                )
                ty += offset
                length = (
                    f'textLength="{n(width)}" lengthAdjust="spacingAndGlyphs"'
                    if label == text and width > 0
                    else ""
                )
                spacing = state.get("TextLetterSpacing", 0)
                elements.append(
                    f'<text{tr} x="{n(tx)}" y="{n(ty)}" font-size="{n(size)}" text-anchor="{anchor}" font-family="{family}" fill="{state["Fill"]}" letter-spacing="{n(spacing)}" {length} xml:space="preserve">{escape(label)}</text>'
                )
            else:
                attrs = f'fill="{state[op]}"'
                if op == "Stroke":
                    cap = ("butt", "round", "square")[int(state["LineCap"])]
                    attrs = f'fill="none" stroke="{state[op]}" stroke-width="{n(state["StrokeWidth"])}" stroke-linecap="{cap}"'
                for shape in shapes + (['<path d="' + "".join(path) + '"'] if path else []):
                    elements.append(f"{shape}{tr} {attrs}/>")
            content = "".join(elements)
            if state["clip"]:
                content = f'<g clip-path="url(#{state["clip"]})">{content}</g>'
            out.append(content)
        else:
            raise ValueError(op)
    assert not stack
    return "\n".join(out)
