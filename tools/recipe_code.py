#!/usr/bin/env python3
"""The code of a recipe, computed without the viewer: a second, independent reading of spec/SPECIFICATION.md, section 7.

    python3 tools/recipe_code.py recipe.json ...      # prints each code, and fails if a file states another one
    python3 tools/recipe_code.py --vectors spec/test-vectors.json

Needs only the Python standard library. It reads the shared spelling, fractal-recipe/2, and does not check ranges: the schema and
the viewer do that."""
import hashlib
import json
import re
import sys

LETTERS = "0123456789abcdefghjkmnpqrstvwxyz"


def q(v):
    """A number as whole millionths; ties go to even."""
    return round(float(v) * 1e6)


def formula(model):
    """`model` -> the formula in its internal spelling, or None for plain z^2 + c."""
    x = re.sub(r"\s+", "", model["formula"])
    power = re.fullmatch(r"z\^([2-8])\+c", x)
    if power:
        n = int(power[1])
        f = {"tipo": "mandelbrot"} if n == 2 else {"tipo": "multibrot", "potencia": n}
    elif x in ("conj(z)^2+c", "conj(z^2)+c"):
        f = {"tipo": "tricorn"}
    elif x == "absre(z^2)+c":
        f = {"tipo": "celta"}
    else:
        raise ValueError(f"version 2 does not draw {model['formula']}")
    if q(model.get("julia", 0)):                                       # with julia 0, c changes nothing
        f["julia"] = model["julia"]
        if q(model.get("c", 0)):
            f["c"] = model["c"]
    return None if f == {"tipo": "mandelbrot"} else f


def canonical(recipe):
    """The one text that every spelling of the same recipe gives."""
    render = recipe.get("render", "buddhabrot")
    regions = render["regions"] if isinstance(render, dict) and render["name"] == "orbit-regions" else None      # these keep their order
    layers = [] if regions else sorted([*map(int, c["iterations"]), q(c["black"]), q(c["span"]), q(c["gamma"]), *map(q, c["color"])] for c in recipe["layers"])
    out = [[q(v) for v in recipe["view"]], q(recipe.get("aspect", 1)), [q(v) for v in recipe["frame"]], layers, [q(v) for v in recipe["background"]]]
    if recipe.get("sampling", "metropolis") == "exact":
        out.append("exacto")
    others = {}
    f = formula(recipe.get("model", {"formula": "z^2 + c"}))
    if f:
        others["formula"] = {k: v if isinstance(v, str) else q(v) for k, v in f.items()}
    if regions:
        others["render"] = {"name": "orbit-regions", "regions": [{k: [q(x) for x in v] if k == "color" else q(v) for k, v in g.items()} for g in regions]}
    if others:
        out.append(others)
    return json.dumps(out, separators=(",", ":"), sort_keys=True)


def code(recipe):
    n = int(hashlib.sha256(canonical(recipe).encode()).hexdigest(), 16) >> 206                     # the first 50 bits
    return "eb-" + "".join(LETTERS[n >> s & 31] for s in range(45, -1, -5))


def main(args):
    bad = 0
    if args[0] == "--vectors":
        with open(args[1], encoding="utf8") as f:
            cases = json.load(f)["recipes"]
        for c in cases:
            if (canonical(c["recipe"]), code(c["recipe"])) != (c["canonical"], c["code"]):
                bad += 1
                print(f"FAILED: {c['case']}: {code(c['recipe'])}, not {c['code']}")
        print(f"{len(cases) - bad} of {len(cases)} test vectors match")
        return bad
    for path in args:
        with open(path, encoding="utf8") as f:
            j = json.load(f)
        mine, stated = code(j["recipe"]), j.get("metadata", {}).get("code")
        wrong = stated not in (None, mine)
        bad += wrong
        print(mine, path, f"  the file says {stated}" if wrong else "")
    return bad


if __name__ == "__main__":
    if len(sys.argv) < 2 or sys.argv[1:] == ["--vectors"] or sys.argv[1] in ("-h", "--help"):
        sys.exit(__doc__)
    sys.exit(1 if main(sys.argv[1:]) else 0)
