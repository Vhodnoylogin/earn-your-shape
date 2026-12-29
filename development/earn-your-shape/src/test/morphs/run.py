"""Entry point for offline measurements, using MorphBench 0.11.0 on Windows."""
from __future__ import annotations

import argparse
import json
import sys
import tempfile
from pathlib import Path

# The embedded Python's ._pth does not add the script directory.
HERE = Path(__file__).resolve().parent
sys.path.insert(0, str(HERE))


def main():
    ap = argparse.ArgumentParser(description=__doc__)
    ap.add_argument("--host", type=Path, required=True, help="extracted Morphbench directory")
    ap.add_argument("--editor", type=Path, required=True, help="extracted 0.3.0 LP editor")
    ap.add_argument("--scratch", type=Path, required=True, help="existing temporary directory")
    sub = ap.add_subparsers(dest="operation", required=True)
    sub.add_parser("demo", help="use only synthetic data, including a temporary TRIP")
    scan = sub.add_parser("audit", help="read the indicated NIF/TRI inputs in place")
    scan.add_argument("family", choices=("himbo", "cbbe", "3ba"))
    scan.add_argument("generated", type=Path, help="BodySlide output character assets directory")
    scan.add_argument("stock", type=Path, help="installed body mod character assets directory")
    args = ap.parse_args()
    home = args.host.resolve(strict=True)
    if not (home / "app/morphbench").is_dir():
        ap.error("Expected the directory containing app and launcher")
    sys.path.insert(0, str(home / "app"))
    from morphbench.config import Config

    with tempfile.TemporaryDirectory(prefix="lp-morph-", dir=args.scratch) as tmp:
        folder = Path(tmp)
        cfg = Config(folder / "morphbench.json")
        if cfg.pynifly_root().resolve() != home / "launcher/vendor/io_scene_nifly":
            ap.error("Expected MorphBench's bundled PyNifly")
        if args.operation == "demo":
            from cases import cap_test
            from split_demo import round_trip
            result = dict(split=round_trip(args.editor, cfg, folder),
                          bounds=cap_test(args.editor))
        else:
            from audit import audit
            result = audit(args.family, args.generated, args.stock, args.editor, cfg)
    print(json.dumps(result, indent=2, allow_nan=False))


if __name__ == "__main__":
    main()
